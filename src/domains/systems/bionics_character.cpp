#include "domains/character/bionics.h"
#include "domains/systems/systems_internal.h"

#include "domains/vehicles/radio_car_control.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/items/item_disposition.h"
#include "domains/character/bionic_world_effects.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/combat/dispersion.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/items/flag.h"
#include "domains/game/world_ops.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/inventory.h"
#include "domains/character/character.h"

static const json_character_flag json_flag_BIONIC_GUN( "BIONIC_GUN" );
static const json_character_flag json_flag_BIONIC_POWER_SOURCE( "BIONIC_POWER_SOURCE" );
static const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );
static const json_character_flag json_flag_BIONIC_WEAPON( "BIONIC_WEAPON" );
static const json_character_flag json_flag_ENHANCED_VISION( "ENHANCED_VISION" );
static const trait_id trait_NONE( "NONE" );

void bionic::initialize_pseudo_items( bool create_weapon )
{
    bionic_data bid( info() );

    bool inherit_use_bionic_power = bid.has_flag( flag_USES_BIONIC_POWER );
    toggled_pseudo_items.clear();
    passive_pseudo_items.clear();

    if( bid.has_flag( json_flag_BIONIC_GUN ) || bid.has_flag( json_flag_BIONIC_WEAPON ) ) {
        if( create_weapon && !id->fake_weapon.is_empty() && id->fake_weapon.is_valid() ) {
            item new_weapon( id->fake_weapon, calendar::now( world_ ), -1, world_ );
            install_weapon( new_weapon, true );
        } else {
            update_weapon_flags();
        }
    } else if( bid.has_flag( json_flag_BIONIC_TOGGLED ) ) {
        for( const itype_id &id : bid.toggled_pseudo_items ) {
            if( !id.is_empty() && id.is_valid() ) {
                toggled_pseudo_items.emplace_back( id, calendar::now( world_ ), -1, world_ );
            }
        }
    }
    //integrated armor uses pseudo item structure to be convenient but these should be visible in inventory
    for( const itype_id &id : bid.passive_pseudo_items ) {
        if( !id.is_empty() && id.is_valid() ) {
            item pseudo( id, calendar::now( world_ ), -1, world_ );
            if( !pseudo.has_flag( flag_INTEGRATED ) ) {
                pseudo.set_flag( flag_PSEUDO );
            }
            passive_pseudo_items.emplace_back( pseudo );
        }
    }

    if( inherit_use_bionic_power ) {
        for( item &pseudo : passive_pseudo_items ) {
            pseudo.set_flag( flag_USES_BIONIC_POWER );
        }

        for( item &pseudo : toggled_pseudo_items ) {
            pseudo.set_flag( flag_USES_BIONIC_POWER );
        }
    }
}

void bionic::update_weapon_flags()
{
    if( has_weapon() ) {
        if( id->has_flag( flag_USES_BIONIC_POWER ) ) {
            weapon.set_flag( flag_USES_BIONIC_POWER );
        }
        weapon.set_flag( flag_NO_UNWIELD );
    }
}

std::string list_occupied_bps( const bionic_id &bio_id, const std::string &intro,
                               const bool each_bp_on_new_line )
{
    if( bio_id->occupied_bodyparts.empty() ) {
        return "";
    }
    std::string desc = intro;
    for( const std::pair<const bodypart_str_id, size_t> &elem : bio_id->occupied_bodyparts ) {
        desc += ( each_bp_on_new_line ? "\n" : " " );
        //~ <Bodypart name> (<number of occupied slots> slots);
        desc += string_format( _( "%s (%i slots);" ),
                               body_part_name_as_heading( elem.first.id(), 1 ),
                               elem.second );
    }
    return desc;
}

std::vector<bionic_id> ccb::domains::character::get_bionics( const Character &char_self )
{
    std::vector<bionic_id> result;
    for( const bionic &b : *char_self.body_state().my_bionics ) {
        result.push_back( b.id );
    }
    return result;
}

bool Character::has_bionic( const bionic_id &b ) const
{
    for( const bionic_id &bid : ccb::domains::character::get_bionics( *this ) ) {
        if( bid == b ) {
            return true;
        }
    }
    return false;
}

bool ccb::domains::character::has_active_bionic( const Character &char_self,  const bionic_id &b )
{
    for( const bionic &i : *char_self.body_state().my_bionics ) {
        if( i.id == b ) {
            if( i.is_safe_fuel_on() &&
                char_self.get_power_level() + 1_kJ > char_self.get_max_power_level() * std::min( 1.0f,
                        i.get_safe_fuel_thresh() ) ) {
                // Inactive due to fuel treshold
                return false;
            }

            return ( i.powered && i.incapacitated_time == 0_turns );
        }
    }
    return false;
}

bool ccb::domains::character::has_any_bionic( const Character &char_self )
{
    return !ccb::domains::character::get_bionics( char_self ).empty();
}

int ccb::domains::character::get_used_bionics_slots( const Character &char_self,
        const bodypart_id &bp )
{
    int used_slots = 0;
    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        auto search = bid->occupied_bodyparts.find( bp.id() );
        if( search != bid->occupied_bodyparts.end() ) {
            used_slots += search->second;
        }
    }

    return used_slots;
}

std::map<bodypart_id, int> ccb::domains::character::bionic_installation_issues(
    const Character &char_self,  const bionic_id &bioid )
{
    std::map<bodypart_id, int> issues;
    if( !options_manager::get_option<bool>(
            char_self.world() != nullptr ? char_self.world()->options() : nullptr,
            "CBM_SLOTS_ENABLED" ) ) {
        return issues;
    }
    int available = ccb::domains::character::get_free_universal_bionic_slots( char_self );
    for( const std::pair<const string_id<body_part_type>, size_t> &elem : bioid->occupied_bodyparts ) {
        int lacked_slots = static_cast<int>( elem.second ) -
                           ccb::domains::character::get_free_bionics_slots( char_self, elem.first );
        if( lacked_slots <= 0 ) {
            continue;
        }
        // Universal slots answer the shortfall before any body part is reported.
        const int covered = std::min( available, lacked_slots );
        available -= covered;
        lacked_slots -= covered;
        if( lacked_slots > 0 ) {
            issues.emplace( elem.first, lacked_slots );
        }
    }
    return issues;
}

int ccb::domains::character::get_universal_bionic_slots( const Character &char_self )
{
    int slots = 0;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        slots += mut->universal_bionic_slot_bonus();
    }
    return slots;
}

int ccb::domains::character::get_used_universal_bionic_slots( const Character &char_self )
{
    int used = 0;
    // A body part only dips into the universal pool once its own capacity is exceeded.
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        const int overflow = ccb::domains::character::get_used_bionics_slots( char_self, bp ) -
                             ccb::domains::character::get_total_bionics_slots( char_self, bp );
        if( overflow > 0 ) {
            used += overflow;
        }
    }
    return used;
}

int ccb::domains::character::get_free_universal_bionic_slots( const Character &char_self )
{
    const int free_slots = ccb::domains::character::get_universal_bionic_slots( char_self ) -
                           ccb::domains::character::get_used_universal_bionic_slots( char_self );
    return std::max( 0, free_slots );
}

int ccb::domains::character::get_total_bionics_slots( const Character &char_self,
        const bodypart_id &bp )
{
    const bodypart_str_id &id = bp.id();
    int mut_bio_slots = 0;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        mut_bio_slots += mut->bionic_slot_bonus( id );
    }
    return bp->bionic_slots() + mut_bio_slots;
}

int ccb::domains::character::get_free_bionics_slots( const Character &char_self,
        const bodypart_id &bp )
{
    return ccb::domains::character::get_total_bionics_slots( char_self,
            bp ) - ccb::domains::character::get_used_bionics_slots( char_self,  bp );
}

bionic_uid Character::add_bionic( const bionic_id &b, bionic_uid parent_uid,
                                  bool suppress_debug,
                                  const std::optional<item> &source_item )
{
    const safe_reference<Creature> character_reference = get_safe_reference();
    const bionic_id bionic_type = b;
    if( has_bionic( bionic_type ) && !bionic_type->dupes_allowed ) {
        if( !suppress_debug ) {
            debugmsg( "Tried to install bionic %s that is already installed!", bionic_type.c_str() );
        }
        return 0;
    }

    const units::energy pow_up = bionic_type->capacity;
    if( pow_up > 0_J ) {
        add_msg_if_player( m_good, _( "Increased storage capacity by %i." ),
                           units::to_kilojoule( pow_up ) );
    }

    bionic_uid bio_uid = ccb::domains::character::generate_bionic_uid( *this );
    const auto still_installed = [&]() {
        return character_reference && find_bionic_by_uid( bio_uid ).has_value();
    };

    const char invlet = bionic_type->activated ? get_free_invlet( *this ) : ' ';
    body_state_.my_bionics->emplace_back( bionic_type, invlet, bio_uid, parent_uid, source_item );
    bionic &bio = body_state_.my_bionics->back();
    bio.bind_world( world() );
    if( bio.id->activated_on_install ) {
        activate_bionic( bio );
        if( !still_installed() ) {
            return 0;
        }
    }

    for( const bionic_id &inc_bid : bionic_type->included_bionics ) {
        add_bionic( inc_bid, bio_uid, suppress_debug, std::nullopt );
        if( !still_installed() ) {
            return 0;
        }
    }

    for( const std::pair<const spell_id, int> &spell_pair : bionic_type->learned_spells ) {
        const spell_id learned_spell = spell_pair.first;
        if( learned_spell->spell_class != trait_NONE ) {
            const trait_id spell_class = learned_spell->spell_class;
            // spells you learn from a bionic overwrite the opposite spell class.
            // for best UX, include those spell classes in "canceled_mutations"
            if( !has_trait( spell_class ) ) {
                set_mutation( spell_class );
                if( !still_installed() ) {
                    return 0;
                }
                ccb::domains::character::on_mutation_gain( *this,  spell_class );
                if( !still_installed() ) {
                    return 0;
                }
                add_msg_if_player( mutation_desc( spell_class ) );
            }
        }
        if( !progression_.magic->knows_spell( learned_spell ) ) {
            progression_.magic->learn_spell( learned_spell, *this, true );
            if( !still_installed() ) {
                return 0;
            }
        }
        spell &known_spell = progression_.magic->get_spell( learned_spell );
        // spells you learn from installing a bionic upgrade spells you know if they are the same
        if( known_spell.get_level( world() ) < spell_pair.second ) {
            known_spell.set_level( *this, spell_pair.second );
            if( !still_installed() ) {
                return 0;
            }
        }
    }

    for( const proficiency_id &learned : bionic_type->proficiencies ) {
        add_proficiency( learned );
        if( !still_installed() ) {
            return 0;
        }
    }

    for( const itype_id &pseudo : bionic_type->passive_pseudo_items ) {
        item tmparmor( pseudo );
        if( tmparmor.has_flag( flag_INTEGRATED ) ) {
            wear_item( tmparmor, false );
            if( !still_installed() ) {
                return 0;
            }
        }
    }
    body_state_.bio_flag_cache.clear();
    ccb::domains::character::invalidate_pseudo_items( *this );
    ccb::domains::character::update_bionic_power_capacity( *this );

    calc_encumbrance();
    ccb::domains::character::recalc_sight_limits( *this );
    if( world() != nullptr && this == world()->primary_character() &&
        has_flag( json_flag_ENHANCED_VISION ) ) {
        // enhanced vision counts as optics for overmap sight range.
        ccb::domains::game::update_overmap_seen( *world() );
    }
    if( !bionic_type->enchantments.empty() ) {
        recalculate_enchantment_cache();
    }
    ccb::domains::character::notify_conditions_changed( *this );
    if( !still_installed() ) {
        return 0;
    }

    return bio_uid;
}

std::optional<bionic *> Character::find_bionic_by_type( const bionic_id &b ) const
{
    for( bionic &bio : *body_state_.my_bionics ) {
        if( bio.id == b ) {
            return &bio;
        }
    }
    return std::nullopt;
}

std::optional<bionic *> Character::find_bionic_by_uid( bionic_uid bio_uid ) const
{
    if( !bio_uid ) {
        return std::nullopt;
    }

    for( bionic &bio : *body_state_.my_bionics ) {
        if( bio.get_uid() == bio_uid ) {
            return &bio;
        }
    }
    return std::nullopt;
}

void Character::remove_bionic( const bionic &bio )
{
    const safe_reference<Creature> character_reference = get_safe_reference();
    const bionic_uid bio_uid = bio.get_uid();
    std::optional<bionic *> bio_opt = find_bionic_by_uid( bio_uid );
    if( !bio_opt ) {
        debugmsg( "Tried to uninstall non-existent bionic with UID %d", bio_uid );
        return;
    }

    const bionic removed_bionic = **bio_opt;
    std::optional<ccb::domains::character::pain_reaction_scope> pain_reaction;
    bionic_collection remaining_bionics;
    // any spells you should not forget due to still having a bionic installed that has it.
    std::set<spell_id> cbm_spells;
    for( const bionic &i : *body_state_.my_bionics ) {
        // Linked bionics: if either is removed, the other is removed as well.
        if( i.get_uid() == bio_uid || i.get_parent_uid() == bio_uid ) {
            if( !pain_reaction && i.powered &&
                i.info().has_active_flag( json_character_flag( "POWERED_THERMAL_PAIN_RELIEF" ) ) ) {
                pain_reaction.emplace( *this );
            }
            continue;
        }

        for( const std::pair<const spell_id, int> &spell_pair : i.id->learned_spells ) {
            cbm_spells.emplace( spell_pair.first );
        }

        remaining_bionics.push_back( i );
    }
    *body_state_.my_bionics = std::move( remaining_bionics );

    // any spells you learn from installing a bionic you forget.
    for( const std::pair<const spell_id, int> &spell_pair : removed_bionic.id->learned_spells ) {
        if( cbm_spells.count( spell_pair.first ) == 0 ) {
            progression_.magic->forget_spell( spell_pair.first, world() );
            if( !character_reference ) {
                return;
            }
        }
    }

    for( const proficiency_id &lost : removed_bionic.id->proficiencies ) {
        ccb::domains::character::lose_proficiency( *this,  lost );
        if( !character_reference ) {
            return;
        }
    }

    for( const itype_id &popped_armor : removed_bionic.id->passive_pseudo_items ) {
        ccb::domains::character::remove_worn_items_with( *this,  [&]( item & armor ) {
            return armor.typeId() == popped_armor;
        } );
        if( !character_reference ) {
            return;
        }
    }

    const bool has_enchantments = !removed_bionic.id->enchantments.empty();
    body_state_.bio_flag_cache.clear();
    ccb::domains::character::update_last_bionic_uid( *this );
    ccb::domains::character::invalidate_pseudo_items( *this );
    ccb::domains::character::update_bionic_power_capacity( *this );
    calc_encumbrance();
    ccb::domains::character::recalc_sight_limits( *this );
    if( has_enchantments ) {
        recalculate_enchantment_cache();
    }
    // clean up any changes from bionic limbs
    recalculate_bodyparts();
    ccb::domains::character::notify_conditions_changed( *this );
    if( !character_reference ) {
        return;
    }
}

int Character::num_bionics() const
{
    return body_state_.my_bionics->size();
}

bionic &ccb::domains::character::bionic_at_index( Character &char_self,  int i )
{
    return ( *char_self.body_state().my_bionics )[i];
}

void ccb::domains::character::clear_bionics( Character &char_self )
{
    ccb::domains::character::set_max_power_level_modifier( char_self,  0_kJ );
    while( !char_self.body_state().my_bionics->empty() ) {
        char_self.remove_bionic( char_self.body_state().my_bionics->front() );
    }
}

void bionic::set_flag( const std::string &flag )
{
    bionic_tags.insert( flag );
}

void bionic::remove_flag( const std::string &flag )
{
    bionic_tags.erase( flag );
}

bool bionic::has_flag( const std::string &flag ) const
{
    return bionic_tags.find( flag ) != bionic_tags.end();
}

int bionic::get_quality( const quality_id &quality ) const
{
    if( weapon.typeId().is_empty() ) {
        return INT_MIN;
    }

    return ccb::domains::items::get_quality( weapon,  quality );
}

bool bionic::has_weapon() const
{
    return !weapon.typeId().is_empty() && !weapon.typeId().is_null();
}

bool bionic::can_install_weapon() const
{
    return !id->installable_weapon_flags.empty();
}

bool bionic::can_install_weapon( const item &new_weapon ) const
{
    return !id->installable_weapon_flags.empty() &&
           new_weapon.has_any_flag( id->installable_weapon_flags );
}

item bionic::get_weapon() const
{
    return weapon;
}

const item &bionic::weapon_view() const
{
    return weapon;
}

void bionic::set_weapon( const item &new_weapon )
{
    weapon = new_weapon;
    if( world_ != nullptr ) {
        if( !weapon.is_null() ) {
            ccb::domains::items::bind_item_world( weapon, world_ );
        } else {
            weapon.runtime_state().world = world_;
        }
    }
    update_weapon_flags();
}

void bionic::bind_world( const ccb::sim::WorldRuntime *const w ) noexcept
{
    world_ = w;
    if( w == nullptr ) {
        return;
    }
    if( !weapon.is_null() ) {
        ccb::domains::items::bind_item_world( weapon, w );
    } else {
        weapon.runtime_state().world = w;
    }
    for( item &pseudo : toggled_pseudo_items ) {
        ccb::domains::items::bind_item_world( pseudo, w );
    }
    for( item &pseudo : passive_pseudo_items ) {
        ccb::domains::items::bind_item_world( pseudo, w );
    }
    if( source_item.has_value() ) {
        ccb::domains::items::bind_item_world( *source_item, w );
    }
}

bool bionic::install_weapon( const item &new_weapon, bool skip_checks )
{
    if( powered ) {
        debugmsg( "Tried to install a weapon on powered bionic \"%s\" with UID %i.",
                  id.str(), uid );
        return false;
    }

    if( !skip_checks ) {
        if( !can_install_weapon( new_weapon ) ) {
            debugmsg( "Tried to install a weapon with incompatible flags on bionic \"%s\" with UID %i.",
                      id.str(), uid );
            return false;
        }

        if( has_weapon() ) {
            debugmsg( "Tried to install a weapon on bionic \"%s\" with UID %i that already has a weapon installed.",
                      id.str(), uid );
            return false;
        }
    }

    set_weapon( new_weapon );

    return true;
}

std::optional<item> bionic::uninstall_weapon()
{
    if( !has_weapon() ) {
        debugmsg( "Tried to uninstall a weapon on bionic \"%s\" with UID %i that doesn't have a weapon installed.",
                  id.str(), uid );
        return std::nullopt;
    }

    if( id->installable_weapon_flags.empty() ) {
        debugmsg( "Tried to uinstall a weapon from non-dynamic bionic \"%s\" with UID %i.", id.str(),
                  uid );
        return std::nullopt;
    }
    std::optional<item> old_item = get_weapon();
    weapon = item();

    if( old_item && !old_item->is_null() ) {
        old_item->unset_flag( flag_USES_BIONIC_POWER );
        old_item->unset_flag( flag_NO_UNWIELD );
    }

    return old_item;
}

std::vector<const item *> bionic::get_available_pseudo_items( bool include_weapon ) const
{
    std::vector<const item *> ret;
    ret.reserve( passive_pseudo_items.size() );
    for( const item &pseudo : passive_pseudo_items ) {
        ret.push_back( &pseudo );
    }

    if( powered && info().has_flag( flag_BIONIC_TOGGLED ) ) {
        for( const item &pseudo : toggled_pseudo_items ) {
            ret.push_back( &pseudo );
        }

        if( include_weapon && has_weapon() ) {
            ret.push_back( &weapon );
        }
    }

    return ret;
}

bool bionic::is_this_fuel_powered( const material_id &this_fuel ) const
{
    const std::vector<material_id> fuel_op = info().fuel_opts;
    return std::find( fuel_op.begin(), fuel_op.end(), this_fuel ) != fuel_op.end();
}

float bionic::get_safe_fuel_thresh() const
{
    return safe_fuel_threshold;
}

bool bionic::is_safe_fuel_on() const
{
    return info().has_flag( json_flag_BIONIC_POWER_SOURCE ) && get_safe_fuel_thresh() > -1.f;
}

void bionic::set_safe_fuel_thresh( float val )
{
    safe_fuel_threshold = val;
}

std::vector<bionic_id> bionics_cancelling_trait( const std::vector<bionic_id> &bios,
        const trait_id &tid )
{
    // Vector of bionics to return
    std::vector<bionic_id> bionics_cancelling;

    // Search through the vector of of bionics, and see if the trait is cancelled by one of them
    for( const bionic_id &bid : bios ) {
        for( const trait_id &trait : bid->canceled_mutations ) {
            if( trait == tid ) {
                bionics_cancelling.emplace_back( bid );
            }
        }
    }

    return bionics_cancelling;
}

bionic_uid bionic::get_uid() const
{
    return uid;
}

void bionic::set_uid( bionic_uid new_uid )
{
    uid = new_uid;
}

bool bionic::is_included() const
{
    return !!parent_uid;
}

bionic_uid bionic::get_parent_uid() const
{
    return parent_uid;
}

void bionic::set_parent_uid( bionic_uid new_uid )
{
    parent_uid = new_uid;
}

bionic_uid ccb::domains::character::generate_bionic_uid( const Character &char_self )
{
    if( !char_self.body_state().next_bionic_uid ) {
        ccb::domains::character::update_last_bionic_uid( char_self );
    }
    return char_self.body_state().next_bionic_uid++;
}

void ccb::domains::character::update_last_bionic_uid( const Character &char_self )
{
    // Activities and callbacks retain installed-instance identities. Removing
    // an implant must not let a later installation reuse its identity.
    char_self.body_state().next_bionic_uid = std::max( char_self.body_state().next_bionic_uid,
            bionic_uid( 1 ) );
    for( const bionic &bio : *char_self.body_state().my_bionics ) {
        char_self.body_state().next_bionic_uid = std::max( char_self.body_state().next_bionic_uid,
                bio.get_uid() + 1 );
    }
}

char get_free_invlet( Character &p )
{
    static const invlet_wrapper bionic_chars(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ\"#&()*+./:;@[\\]^_{|}" );
    for( const char inv_char : bionic_chars ) {
        // Reserve standard bionics-menu navigation keys ('j'/'k').
        if( inv_char == 'j' || inv_char == 'k' ) {
            continue;
        }
        if( ccb::domains::character::bionic_by_invlet( p, inv_char ) == nullptr ) {
            return inv_char;
        }
    }
    return ' ';
}

