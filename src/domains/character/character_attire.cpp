#include "domains/character/character_attire.h"

#include "domains/character/bodypart.h"
#include "domains/systems/color.h"
#include <item.h>
#include "domains/items/item_location.h"
#include "domains/systems/ret_val.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <memory>
#include <optional>

#include "domains/character/avatar_action.h"
#include "domains/character/bodygraph.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/items/item_source.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/combat/melee.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/relic.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/game/viewer.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/player_control.h"

#include "domains/character/character_attire_internal.h"
#include "domains/character/character.h"

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const flag_id json_flag_MUTATED_ANATOMY_ONLY( "MUTATED_ANATOMY_ONLY" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const material_id material_acidchitin( "acidchitin" );
static const material_id material_bone( "bone" );
static const material_id material_chitin( "chitin" );
static const material_id material_fur( "fur" );
static const material_id material_gutskin( "gutskin" );
static const material_id material_leather( "leather" );
static const material_id material_wool( "wool" );
static const trait_id trait_ANTENNAE( "ANTENNAE" );
static const trait_id trait_ANTLERS( "ANTLERS" );
static const trait_id trait_HORNS_POINTED( "HORNS_POINTED" );
static const trait_id trait_SQUEAMISH( "SQUEAMISH" );
static const trait_id trait_VEGAN( "VEGAN" );
static const trait_id trait_WOOLALLERGY( "WOOLALLERGY" );

nc_color item_penalties::color_for_stacking_badness() const
{
    switch( badness() ) {
        case 0:
            return c_light_gray;
        case 1:
            return c_yellow;
        case 2:
            return c_light_red;
    }
    debugmsg( "Unexpected badness %d", badness() );
    return c_light_gray;
}

bool attire_is_stackable_container_with_contents( const item &it )
{
    return it.count_by_charges() && it.charges > 1 &&
           it.is_container() && !ccb::domains::items::container_type_pockets_empty( it );
}

static bool is_wearable_empty_stackable_container_stack( const item_location &loc )
{
    return loc && loc->count_by_charges() && loc->charges > 1 &&
           loc->is_container() && ccb::domains::items::container_type_pockets_empty( *loc );
}

bool attire_character_controlled( const Character &ch )
{
    return ch.world() && ch.world()->controls() ?
           ch.world()->controls()->controlled( ch ) : ch.has_native_player_control();
}

namespace
{
ret_val<void> check_wear_anatomy_and_medical( const Character &ch, const item &it )
{
    if( !it.has_flag( flag_OVERSIZE ) && !it.has_flag( flag_INTEGRATED ) &&
        !it.has_flag( flag_SEMITANGIBLE ) && !it.has_flag( flag_MORPHIC ) &&
        !it.has_flag( flag_UNRESTRICTED ) ) {
        for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( ch ) ) {
            const mutation_branch &branch = mut.obj();
            if( branch.conflicts_with_item( it ) ) {
                return ret_val<void>::make_failure( attire_character_controlled( ch ) ?
                                                    _( "Your %s mutation prevents you from wearing your %s." ) :
                                                    _( "My %s mutation prevents me from wearing this %s." ),
                                                    ch.mutation_name( mut ), it.type_name() );
            }
        }
        if( ccb::domains::items::covers( it, body_part_head ) && !it.has_flag( flag_SEMITANGIBLE ) &&
            ccb::domains::items::is_rigid( it ) &&
            ( ch.has_trait( trait_HORNS_POINTED ) || ch.has_trait( trait_ANTENNAE ) ||
              ch.has_trait( trait_ANTLERS ) ) ) {
            return ret_val<void>::make_failure( _( "Cannot wear a helmet over %s." ),
                                                ( ch.has_trait( trait_HORNS_POINTED ) ? _( "horns" ) :
                                                  ( ch.has_trait( trait_ANTENNAE ) ? _( "antennae" ) : _( "antlers" ) ) ) );
        }
    }

    if( it.has_flag( flag_SPLINT ) ) {
        bool need_splint = false;
        for( const bodypart_id &bp : ch.get_all_body_parts() ) {
            if( !ccb::domains::items::covers( it, bp ) ) {
                continue;
            }
            if( ch.is_limb_broken( bp ) && !ch.worn_with_flag( flag_SPLINT, bp ) &&
                !bp->has_flag( json_flag_BIONIC_LIMB ) ) {
                need_splint = true;
                break;
            }
        }
        if( !need_splint ) {
            return ret_val<void>::make_failure( attire_character_controlled( ch ) ?
                                                _( "You don't have any broken limbs this could help." )
                                                : _( "%s doesn't have any broken limbs this could help." ), ch.get_name() );
        }
    }

    if( it.has_flag( flag_TOURNIQUET ) ) {
        bool need_tourniquet = false;
        for( const bodypart_id &bp : ch.get_all_body_parts() ) {
            if( !ccb::domains::items::covers( it, bp ) ) {
                continue;
            }
            const effect &e = ch.get_effect( effect_bleed, bp );
            if( !e.is_null() && e.get_intensity() > e.get_max_intensity() / 4 &&
                !ch.worn_with_flag( flag_TOURNIQUET, bp ) ) {
                need_tourniquet = true;
                break;
            }
        }
        if( !need_tourniquet ) {
            std::string msg;
            if( attire_character_controlled( ch ) ) {
                msg = _( "You don't need a tourniquet to stop the bleeding." );
            } else {
                msg = string_format( _( "%s doesn't need a tourniquet to stop the bleeding." ), ch.get_name() );
            }
            return ret_val<void>::make_failure( msg );
        }
    }

    return ret_val<void>::make_success();
}

ret_val<void> check_wear_equipment_conflicts( const Character &ch, const item &it )
{
    const ccb::domains::character::CharacterInventoryAndWorn &inv = ch.inventory_state();
    {
        ret_val<void> power_armor_conflicts = inv.worn.power_armor_conflicts( it );
        if( !power_armor_conflicts.success() ) {
            return power_armor_conflicts;
        }
    }

    if( it.has_flag( flag_RESTRICT_HANDS ) && ( ch.worn_with_flag( flag_RESTRICT_HANDS ) ||
            ccb::domains::items::is_two_handed( inv.weapon, ch ) ) ) {
        return ret_val<void>::make_failure( ( attire_character_controlled( ch ) ?
                                              _( "You don't have a hand free to wear that." ) :
                                              string_format( _( "%s doesn't have a hand free to wear that." ), ch.get_name() ) ) );
    }

    {
        ret_val<void> conflict = inv.worn.only_one_conflicts( it );
        if( !conflict.success() ) {
            return conflict;
        }
    }

    if( ccb::domains::items::is_rigid( it ) ) {
        ret_val<void> conflict = inv.worn.check_rigid_conflicts( it );
        if( !conflict.success() ) {
            return conflict;
        }
    }

    if( ch.amount_worn( it.typeId() ) >= ccb::domains::items::max_worn( it ) ) {
        return ret_val<void>::make_failure( _( "Can't wear %1$i or more %2$s at once." ),
                                            ccb::domains::items::max_worn( it ) + 1,
                                            it.tname( ccb::domains::items::max_worn( it ) + 1 ) );
    }

    if( it.has_flag( flag_ROBOFAC_LENS_ACCESSORY ) &&
        ( !ch.worn_with_flag( flag_ROBOFAC_LENS_HELMET ) ) ) {
        return ret_val<void>::make_failure( ( attire_character_controlled( ch ) ?
                                              _( "You can't wear that without a LENS helmet." ) :
                                              string_format( _( "%s can't wear that without a LENS helmet." ), ch.get_name() ) ) );
    }

    return ret_val<void>::make_success();
}
} // namespace

ret_val<void> Character::can_wear( const item &it, bool with_equip_change ) const
{
    if( it.has_flag( json_flag_MUTATED_ANATOMY_ONLY ) ) {
        int wearable_parts = 0;
        for( const bodypart_id &bp : get_all_body_parts() ) {
            if( ccb::domains::items::covers( it, bp ) ) {
                wearable_parts++;
            }
        }
        if( wearable_parts == 0 ) {
            return ret_val<void>::make_failure(
                       _( "Can't wear that, it's made for particular mutated anatomy." ) );
        }
    }

    if( it.has_flag( flag_INTEGRATED ) ) {
        return ret_val<void>::make_success();
    }
    if( it.has_flag( flag_CANT_WEAR ) ) {
        return ret_val<void>::make_failure( _( "Can't be worn directly." ) );
    }
    if( has_effect( effect_incorporeal ) ) {
        return ret_val<void>::make_failure( _( "You can't wear anything while incorporeal." ) );
    }
    if( !it.is_armor() ) {
        return ret_val<void>::make_failure( _( "Putting on a %s would be tricky." ), it.tname() );
    }
    if( attire_is_stackable_container_with_contents( it ) ) {
        return ret_val<void>::make_failure( _( "Can't wear a stackable container with contents." ) );
    }

    if( has_trait( trait_WOOLALLERGY ) && ( it.made_of( material_wool ) ||
                                            it.has_own_flag( flag_wooled ) ) ) {
        return ret_val<void>::make_failure( _( "Can't wear that, it's made of wool!" ) );
    }

    if( has_trait( trait_VEGAN ) && ( it.made_of( material_leather ) ||
                                      it.has_own_flag( flag_ANIMAL_PRODUCT ) ||
                                      it.made_of( material_fur ) ||
                                      it.made_of( material_wool ) ||
                                      it.made_of( material_chitin ) ||
                                      it.made_of( material_bone ) ||
                                      it.made_of( material_gutskin ) ||
                                      it.made_of( material_acidchitin ) ) ) {
        return ret_val<void>::make_failure( _( "Can't wear that, it's made from an animal!" ) );
    }

    if( it.is_filthy() && has_trait( trait_SQUEAMISH ) ) {
        return ret_val<void>::make_failure( _( "Can't wear that, it's filthy!" ) );
    }

    const ret_val<void> anatomy_check = check_wear_anatomy_and_medical( *this, it );
    if( !anatomy_check.success() ) {
        return anatomy_check;
    }

    if( it.has_flag( flag_RESTRICT_HANDS ) &&
        !ccb::domains::character::has_min_manipulators( *this ) ) {
        return ret_val<void>::make_failure( ( attire_character_controlled( *this ) ?
                                              _( "You don't have enough arms to wear that." ) :
                                              string_format( _( "%s doesn't have enough arms to wear that." ), get_name() ) ) );
    }

    // Everything checked after here should be something that could be solved by changing equipment
    if( with_equip_change ) {
        return ret_val<void>::make_success();
    }

    return check_wear_equipment_conflicts( *this, it );
}

std::optional<std::list<item>::iterator>
Character::wear( int pos, bool interactive )
{
    return wear( item_location( *this, &ccb::domains::character::i_at( *this,  pos ) ), interactive );
}

std::optional<std::list<item>::iterator>
Character::wear( item_location item_wear, bool interactive, std::optional<bool> theft_consent,
                 int quantity )
{
    // Need to account for case where we're trying to wear something that belongs to someone else
    if( !item_wear || ( theft_consent ?
                        ( !*theft_consent && !item_wear->is_owned_by( *this, true ) ) :
                        !avatar_action::check_stealing( *this, *item_wear ) ) ) {
        return std::nullopt;
    }

    if( is_worn( *item_wear ) ) {
        if( interactive ) {
            add_msg_player_or_npc( m_info,
                                   _( "You are already wearing that." ),
                                   _( "<npcname> is already wearing that." )
                                 );
        }
        return std::nullopt;
    }
    if( item_wear->is_null() ) {
        if( interactive ) {
            add_msg_player_or_npc( m_info,
                                   _( "You don't have that item." ),
                                   _( "<npcname> doesn't have that item." ) );
        }
        return std::nullopt;
    }
    if( quantity < 0 || quantity > item_wear->count() ) {
        return std::nullopt;
    }
    if( quantity == 0 && is_wearable_empty_stackable_container_stack( item_wear ) ) {
        quantity = 1;
    }

    item &to_wear = *item_wear;
    item to_wear_copy( to_wear );
    const bool partial = quantity > 0 && quantity < to_wear.count();
    const bool was_weapon = !partial && &to_wear == &inventory_.weapon;
    if( partial ) {
        if( !to_wear.count_by_charges() || !to_wear.all_items_top().empty() ) {
            return std::nullopt;
        }
        to_wear_copy.charges = quantity;
    }
    inventory_.worn.check_rigid_sidedness( to_wear_copy );
    inventory_.worn.one_per_layer_sidedness( to_wear_copy );

    // Pre-validate before removing from pocket/map/vehicle so a rejected wear
    // leaves the item at its source instead of rolling back through i_add/wield.
    if( !was_weapon ) {
        const auto can_wear_item = can_wear( to_wear_copy );
        if( !can_wear_item.success() ) {
            if( interactive ) {
                add_msg_if_player( m_info, "%s", can_wear_item.c_str() );
            }
            return std::nullopt;
        }
    }
    const bool external_source = !was_weapon && !has_item( to_wear );
    const int obtain_mv = ( interactive && !was_weapon &&
                            item_wear.where() != item_location::type::character )
                          ? item_wear.obtain_cost( *this, partial ? quantity : -1 )
                          : 0;
    if( partial ) {
        to_wear.charges -= quantity;
    } else if( was_weapon ) {
        inventory_.weapon = item();
    } else if( !external_source ) {
        remove_item( to_wear );
    } else {
        item_wear.remove_item();
    }

    const character_action_guard lifetime( *this );
    auto result = wear_item( to_wear_copy, interactive );
    if( !lifetime ) {
        return std::nullopt;
    }
    if( result ) {
        if( obtain_mv > 0 ) {
            mod_moves( -obtain_mv );
        }
        if( external_source && world() != nullptr && world()->overmaps() != nullptr ) {
            overmapbuffer &omb = *world()->overmaps();
            if( omb.note( pos_abs_omt() ) == to_wear_copy.display_name() ) {
                omb.delete_note( pos_abs_omt() );
            }
        }
    }
    if( partial ) {
        if( item_wear ) {
            if( !result ) {
                item_wear->charges += quantity;
            }
            item_wear.on_contents_changed();
        }
        return result;
    }
    if( !result ) {
        // set it to no longer be sided
        ccb::domains::items::set_side( to_wear_copy,  side::BOTH );
        if( was_weapon ) {
            inventory_.weapon = to_wear_copy;
        } else {
            i_add( to_wear_copy, true, nullptr, nullptr, true, !has_weapon() );
        }
        return std::nullopt;
    }

    if( was_weapon ) {
        cata::event e = cata::event::make<event_type::character_wields_item>( getID(),
                        inventory_.weapon.typeId() );
        if( world() != nullptr && world()->events() != nullptr ) {
            world()->events()->send_with_talker( this, &item_wear, e );
        }
    }

    return result;
}

std::optional<std::list<item>::iterator> outfit::wear_item( Character &guy, const item &to_wear,
        bool interactive, bool do_calc_encumbrance, bool do_sort_items, bool quiet,
        item_location *transferred_source )
{
    const bool was_deaf = guy.is_deaf();
    const bool supertinymouse = guy.get_size() == creature_size::tiny;
    guy.inventory_state().last_item = to_wear.typeId();

    std::list<item>::iterator new_item_it = worn.end();

    if( do_sort_items ) {
        std::list<item>::iterator position = position_to_wear_new_item( to_wear );
        new_item_it = worn.insert( position, to_wear );
    } else {
        // this is used for debug and putting on clothing in the wrong order
        worn.push_back( to_wear );
        new_item_it = std::prev( worn.end() );
    }

    item_location loc = new_item_it != worn.end() ?
                        item_location( guy, &*new_item_it ) : item_location();
    std::optional<character_action_guard> transferred_lifetime;
    if( transferred_source ) {
        transferred_lifetime.emplace( guy );
        transferred_source->remove_item();
        if( !*transferred_lifetime || !loc ) {
            return std::nullopt;
        }
    }
    cata::event e = cata::event::make<event_type::character_wears_item>( guy.getID(),
                    guy.inventory_state().last_item );
    if( guy.world() != nullptr && guy.world()->events() != nullptr ) {
        guy.world()->events()->send_with_talker( &guy, &loc, e );
    }
    if( transferred_lifetime && ( !*transferred_lifetime || !loc ) ) {
        return std::nullopt;
    }

    if( interactive ) {
        if( !quiet ) {
            guy.add_msg_player_or_npc(
                _( "You put on your %s." ),
                _( "<npcname> puts on their %s." ),
                to_wear.tname() );
        }
        guy.mod_moves( -ccb::domains::character::item_wear_cost( guy,  to_wear ) );

        if( !quiet ) {
            for( const bodypart_id &bp : guy.get_all_body_parts() ) {
                if( ccb::domains::items::covers( to_wear,  bp ) &&
                    ccb::domains::character::encumb( guy,  bp ) >= 40 ) {
                    guy.add_msg_if_player( m_warning,
                                           bp == body_part_eyes ?
                                           _( "Your %s are very encumbered!  %s" ) : _( "Your %s is very encumbered!  %s" ),
                                           body_part_name( bp ), encumb_text( bp ) );
                }
            }
            if( !was_deaf && guy.is_deaf() ) {
                guy.add_msg_if_player( m_info, _( "You're deafened!" ) );
            }
            if( supertinymouse && !to_wear.has_flag( flag_UNDERSIZE ) ) {
                guy.add_msg_if_player( m_warning,
                                       _( "This %s is too big to wear comfortably!  Maybe it could be refitted." ),
                                       to_wear.tname() );
            } else if( !supertinymouse && to_wear.has_flag( flag_UNDERSIZE ) ) {
                guy.add_msg_if_player( m_warning,
                                       _( "This %s is too small to wear comfortably!  Maybe it could be refitted." ),
                                       to_wear.tname() );
            }
        }
    } else if( !quiet && !attire_character_controlled( guy ) ) {
        if( guy.world() != nullptr && guy.world()->active_map_context() != nullptr &&
            guy.world()->player_view() != nullptr &&
            guy.world()->player_view()->sees( guy.world()->current_map(), guy ) ) {
            guy.add_msg_if_npc( _( "<npcname> puts on their %s." ), to_wear.tname() );
        }
    }

    // skip this for unsorted items in debug mode
    if( do_sort_items ) {
        ccb::domains::items::on_wear( *new_item_it,  guy );

        guy.inventory_state().inv->update_invlet( *new_item_it );
        guy.inventory_state().inv->update_cache_with_item( *new_item_it );
    }

    ccb::domains::character::clear_inventory_search_cache( guy );
    guy.invalidate_crafting_inventory();
    guy.invalidate_weight_carried_cache();

    if( do_calc_encumbrance ) {
        ccb::domains::character::recalc_sight_limits( guy );
        guy.calc_encumbrance();
        ccb::domains::character::calc_discomfort( guy );
    }

    if( ccb::domains::items::is_rigid( to_wear ) || ccb::domains::items::is_ablative( to_wear ) ) {
        recalc_ablative_blocking( &guy );
    }

    guy.body_state().recoil = MAX_RECOIL;

    return new_item_it;
}

void outfit::recalc_ablative_blocking( const Character *guy )
{
    std::set<sub_bodypart_id> rigid_locations;

    // get all rigid locations
    // ablative pocketed armor shouldn't block adding ablative pieces
    for( const item &w : worn ) {
        if( ccb::domains::items::is_rigid( w ) && !ccb::domains::items::is_ablative( w ) ) {
            for( const sub_bodypart_id &sbp : ccb::domains::items::get_covered_sub_body_parts( w ) ) {
                if( ccb::domains::items::is_bp_rigid( w,  sbp ) ) {
                    rigid_locations.emplace( sbp );
                }
            }
        }
    }

    bool should_warn = false;

    // pass that info to all the ablative pockets
    for( item &w : worn ) {
        if( ccb::domains::items::is_ablative( w ) ) {
            should_warn = true;
            for( item_pocket *p : ccb::domains::items::get_ablative_pockets( w ) ) {
                p->set_no_rigid( rigid_locations );
            }
        }
    }

    if( should_warn && !rigid_locations.empty() ) {
        guy->add_msg_if_player( m_warning,
                                _( "You are wearing rigid armor with armor that has pockets for armor.  Until hard armor is removed inserting plates on those locations will be disabled." ) );
    }
}

bool ccb::domains::character::wear_transferred_item( Character &char_self,  item_location &source,
        Character &donor )
{
    cata_assert( donor.world() != nullptr && donor.world()->active_map_context() != nullptr );
    map &here = donor.world()->current_map();
    if( !source || !source.held_by( donor ) ||
        ( &donor == ( &char_self ) && !char_self.is_wielding( *source ) ) ||
        resolve_item_source( donor, here, capture_item_source( donor, source ) ) != source ) {
        return false;
    }
    item prepared = *source;
    prepared.set_owner( char_self );
    char_self.inventory_state().worn.check_rigid_sidedness( prepared );
    char_self.inventory_state().worn.one_per_layer_sidedness( prepared );
    if( !char_self.can_wear( prepared ).success() ) {
        return false;
    }
    ccb::domains::character::invalidate_inventory_validity_cache( char_self );
    ccb::domains::character::invalidate_leak_level_cache( char_self );
    char_self.inventory_state().worn.wear_item( char_self, prepared, false, true, true, false,
            &source );
    // The source is debited before a wear callback can consume the new item.
    return !source;
}

int ccb::domains::character::item_wear_cost( const Character &char_self,  const item &it )
{
    double mv = ccb::domains::character::item_handling_cost( char_self,  it );

    for( layer_level layer : ccb::domains::items::get_layer( it ) ) {
        switch( layer ) {
            case layer_level::SKINTIGHT:
                mv *= 1.5;
                break;

            case layer_level::NORMAL:
                break;

            case layer_level::WAIST:
            case layer_level::OUTER:
                mv /= 1.5;
                break;

            case layer_level::BELTED:
                mv /= 2.0;
                break;

            case layer_level::PERSONAL:
            case layer_level::AURA:
            default:
                break;
        }
    }

    mv *= std::max( ccb::domains::items::get_avg_encumber( it,  char_self ) / 10.0, 1.0 );

    return mv;
}
