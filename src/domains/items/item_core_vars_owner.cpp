
#include <cata_lazy.h>
#include <crafting_enums.h>
#include <global_vars.h>
#include <item_components.h>
#include <item_contents.h>
#include <item_location.h>
#include <item_pocket.h>
#include <item_uid.h>
#include <math_parser_diag_value.h>
#include <safe_reference.h>
#include <type_id.h>
#include <visitable.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "activity_actor_definitions.h"
#include "ammo.h"
#include "bionics.h"
#include "butchery.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "color.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "craft_command.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enum_bitset.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h"
#include "game_constants.h"
#include "iexamine.h"
#include "smoking_rack.h"
#include "mill.h"
#include "item_category.h"
#include "item_factory.h"
#include "item_group.h"
#include "item_tname.h"
#include "item_transformation.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "martialarts.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "relic.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "stomach.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "text_snippets.h"
#include "trait_group.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"
#include "weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/game/sim_world.h"
#include "game.h"
#include "sim/world/world_runtime.h"
#include "character.h"
#include "player_control.h"


static const material_id material_wool( "wool" );
static const trait_id trait_WOOLALLERGY( "WOOLALLERGY" );

void item::set_var( const std::string &key, diag_value value )
{
    tags_state_.item_vars[ key ] = std::move( value );
    tags_state_.has_item_vars_ = true;
}

double item::get_var( std::string_view key, double default_value ) const
{
    if( !tags_state_.has_item_vars_ ) {
        return default_value;
    }
    if( diag_value const *ret = maybe_get_value( key ); ret ) {
        return ret->dbl();
    }

    return default_value;
}

std::string item::get_var( std::string_view key, std::string default_value ) const
{
    if( !tags_state_.has_item_vars_ ) {
        return default_value;
    }
    if( diag_value const *ret = maybe_get_value( key ); ret ) {
        return ret->str();
    }

    return default_value;
}

tripoint_abs_ms item::get_var( std::string_view key, tripoint_abs_ms default_value ) const
{
    if( !tags_state_.has_item_vars_ ) {
        return default_value;
    }
    if( diag_value const *ret = maybe_get_value( key ); ret ) {
        return ret->tripoint();
    }

    return default_value;
}

void ccb::domains::items::remove_var( item &item_self,  const std::string &key )
{
    item_self.tags_state().item_vars.erase( key );
    item_self.tags_state().has_item_vars_ = !item_self.tags_state().item_vars.empty();
}

// item_vars is keyed by std::string, but the public accessors take a
// std::string_view. Reuse a thread_local buffer for the lookup key so we avoid
// a heap allocation on every get_value/maybe_get_value/has_var call. The
// returned reference is only valid until the next call on the same thread,
// which is fine: each caller consumes it immediately for a single map lookup.
static const std::string &sv_to_var_key( std::string_view name )
{
    thread_local std::string key_buf;
    key_buf.assign( name.data(), name.size() );
    return key_buf;
}

diag_value const &item::get_value( std::string_view name ) const
{
    if( !tags_state_.has_item_vars_ ) {
        return global_variables::null_diag_value;
    }
    return global_variables::_common_get_value( sv_to_var_key( name ), tags_state_.item_vars );
}

diag_value const *item::maybe_get_value( std::string_view name ) const
{
    if( !tags_state_.has_item_vars_ ) {
        return nullptr;
    }
    return global_variables::_common_maybe_get_value( sv_to_var_key( name ), tags_state_.item_vars );
}

bool item::has_var( std::string_view name ) const
{
    return tags_state_.has_item_vars_ && tags_state_.item_vars.count( sv_to_var_key( name ) ) > 0;
}

void item::erase_var( const std::string &name )
{
    tags_state_.item_vars.erase( name );
    tags_state_.has_item_vars_ = !tags_state_.item_vars.empty();
}

void ccb::domains::items::clear_vars( item &item_self )
{
    item_self.tags_state().item_vars.clear();
    item_self.tags_state().has_item_vars_ = false;
}

bool item::is_owned_by( const Character &c, bool available_to_take ) const
{
    // owner.is_null() implies faction_id( "no_faction" ) which shouldn't happen, or no owner at all.
    // either way, certain situations this means the thing is available to take.
    // in other scenarios we actually really want to check for id == id, even for no_faction
    if( get_owner().is_null() ) {
        return available_to_take;
    }
    if( !c.get_faction() ) {
        debugmsg( "Character %s has no faction", c.disp_name() );
        return false;
    }
    return c.get_faction()->id == get_owner();
}

bool item::is_owned_by( const monster &m, bool available_to_take ) const
{
    // owner.is_null() implies faction_id( "no_faction" ) which shouldn't happen, or no owner at all.
    // either way, certain situations this means the thing is available to take.
    // in other scenarios we actually really want to check for id == id, even for no_faction
    if( get_owner().is_null() ) {
        return available_to_take;
    }
    if( m.world() == nullptr || m.world()->factions() == nullptr ) {
        return false;
    }
    for( const std::pair<const faction_id, faction> &fact : m.world()->factions()->all() ) {
        if( fact.second.mon_faction != m.faction.id() ) {
            continue;
        }
        return fact.first == get_owner();
    }
    return false;
}

bool ccb::domains::items::is_old_owner( const item &item_self,  const Character &c, bool available_to_take )
{
    if( item_self.get_old_owner().is_null() ) {
        return available_to_take;
    }
    if( !c.get_faction() ) {
        debugmsg( "Character %s has no faction.", c.disp_name() );
        return false;
    }
    return c.get_faction()->id == item_self.get_old_owner();
}

std::string ccb::domains::items::get_old_owner_name( const item &item_self )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
    return ccb::domains::items::get_old_owner_name( item_self, world );
}

std::string ccb::domains::items::get_old_owner_name( const item &item_self,
        const ccb::sim::WorldRuntime *world )
{
    faction_manager *const factions = world != nullptr ? world->factions() : nullptr;
    if( factions == nullptr || !factions->get( item_self.get_old_owner() ) ) {
        debugmsg( "item::get_owner_name() item %s has no valid nor null faction id", item_self.tname() );
        return "no owner";
    }
    return factions->get( item_self.get_old_owner() )->get_name();
}

std::string ccb::domains::items::get_owner_name( const item &item_self )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
    return ccb::domains::items::get_owner_name( item_self, world );
}

std::string ccb::domains::items::get_owner_name( const item &item_self,
        const ccb::sim::WorldRuntime *world )
{
    faction_manager *const factions = world != nullptr ? world->factions() : nullptr;
    if( factions == nullptr || !factions->get( item_self.get_owner() ) ) {
        debugmsg( "item::get_owner_name() item %s has no valid nor null faction id ", item_self.tname() );
        return "no owner";
    }
    return factions->get( item_self.get_owner() )->get_name();
}

void item::set_owner( const faction_id &new_owner )
{
    runtime_state_.owner = new_owner;
    for( item *e : contents.all_items_top() ) {
        e->set_owner( new_owner );
    }
}

void item::set_owner( const Character &c )
{
    if( !c.get_faction() ) {
        debugmsg( "item::set_owner() Character %s has no valid faction", c.disp_name() );
        return;
    }
    set_owner( c.get_faction()->id );
}

faction_id item::get_owner() const
{
    ccb::domains::items::validate_ownership( *this );
    return runtime_state_.owner;
}

faction_id item::get_old_owner() const
{
    ccb::domains::items::validate_ownership( *this );
    return runtime_state_.old_owner;
}

void ccb::domains::items::validate_ownership( const item &item_self )
{
    ccb::domains::items::validate_ownership( item_self, item_self.runtime_state().world );
}

void ccb::domains::items::validate_ownership( const item &item_self,
        const ccb::sim::WorldRuntime *world )
{
    faction_manager *const factions = world != nullptr ? world->factions() : nullptr;
    if( factions == nullptr ) {
        return;
    }
    if( !item_self.runtime_state().old_owner.is_null() && !factions->get( item_self.runtime_state().old_owner, false ) ) {
        ccb::domains::items::remove_old_owner( item_self );
    }
    if( !item_self.runtime_state().owner.is_null() && !factions->get( item_self.runtime_state().owner, false ) ) {
        ccb::domains::items::remove_owner( item_self );
    }
}

const std::string &item::symbol() const
{
    if( ccb::domains::items::has_itype_variant( *this ) && runtime_state_._itype_variant->alt_sym ) {
        return *runtime_state_._itype_variant->alt_sym;
    }
    return type->sym;
}

nc_color ccb::domains::items::get_fault_color( const item &item_self,  const nc_color base_color )
{
    fault_severity severity = fault_severity::none;
    for( const fault_id &fault : item_self.faults ) {
        severity = std::max( severity, fault->severity() );
        if( severity == fault_severity::critical ) {
            break;
        }
    }

    switch( severity ) {
        case fault_severity::none:
            return base_color;
        case fault_severity::minor:
            return c_light_red;
        case fault_severity::major:
            return red_background( c_black );
        case fault_severity::critical:
            return yellow_background( c_yellow );
        default:
            return base_color;
    }
}

namespace
{

std::optional<nc_color> color_for_spellbook(
    const item &it, const Character &player_character, nc_color base )
{
    if( !it.type->can_use( "learn_spell" ) ) {
        return std::nullopt;
    }
    nc_color ret = base;
    const use_function *iuse = it.get_use( "learn_spell" );
    const learn_spell_actor *actor_ptr =
        static_cast<const learn_spell_actor *>( iuse->get_actor_ptr() );
    for( const std::string &spell_id_str : actor_ptr->spells ) {
        const spell_id sp_id( spell_id_str );
        std::optional<int> max_book_level = sp_id->get_max_book_level();
        if( player_character.progression().magic->knows_spell( sp_id ) &&
            !player_character.progression().magic->get_spell( sp_id ).is_max_level( player_character ) &&
            !( max_book_level.has_value() &&
               player_character.progression().magic->get_spell( sp_id ).get_level() >= max_book_level.value() ) ) {
            ret = c_yellow;
        }
        if( !player_character.progression().magic->knows_spell( sp_id ) &&
            player_character.progression().magic->can_learn_spell( player_character, sp_id ) ) {
            return c_light_blue;
        }
    }
    return ret;
}

std::optional<nc_color> color_for_status_flags(
    const item &it, const Character &player_character )
{
    if( it.has_flag( flag_WET ) ) {
        return c_cyan;
    }
    if( it.has_flag( flag_LITCIG ) ) {
        return c_red;
    }
    if( it.is_armor() && player_character.has_trait( trait_WOOLALLERGY ) &&
        ( it.made_of( material_wool ) || it.has_own_flag( flag_wooled ) ) ) {
        return c_red;
    }
    if( it.is_filthy() || it.has_own_flag( flag_DIRTY ) ) {
        return c_brown;
    }
    if( ( it.is_relic() && !it.has_flag( flag_MUNDANE ) ) || it.has_flag( flag_RELIC_PINK ) ) {
        return c_pink;
    }
    return std::nullopt;
}

std::optional<nc_color> color_for_bionic_or_activity(
    const item &it, const Character &player_character, nc_color base )
{
    if( ccb::domains::items::is_bionic( it ) ) {
        if( ccb::domains::character::is_installable( player_character, &it, false ).success() &&
            ( !player_character.has_bionic( it.type->bionic->id ) || it.type->bionic->id->dupes_allowed ) ) {
            return ccb::domains::character::bionic_installation_issues( player_character,
                    it.type->bionic->id ).empty() ? c_green : c_red;
        }
        if( !it.has_flag( flag_NO_STERILE ) ) {
            return c_dark_gray;
        }
        return base;
    }
    if( it.has_flag( flag_LEAK_DAM ) && it.has_flag( flag_RADIOACTIVE ) && it.damage() > 0 ) {
        return c_light_green;
    }
    if( ( it.active && !ccb::domains::items::has_temperature( it ) ) || ( it.is_corpse() && ccb::domains::items::can_revive( it ) ) ) {
        // Active items show up as yellow (corpses only if reviving)
        return c_yellow;
    }
    if( it.is_medication() || ccb::domains::items::is_medical_tool( it ) ) {
        return c_light_blue;
    }
    return std::nullopt;
}

std::optional<nc_color> color_for_food_item(
    const item &it, const Character &player_character, nc_color base )
{
    if( !it.is_food() ) {
        return std::nullopt;
    }
    // Give color priority to allergy (allergy > inedible by freeze or other conditions)
    // TODO: refactor u.will_eat to let this section handle coloring priority without duplicating code.
    if( ccb::domains::character::allergy_type( player_character, it ) != morale_type::NULL_ID() ) {
        return c_red;
    }

    const ret_val<edible_rating> rating = ccb::domains::character::will_eat( player_character, it );
    switch( rating.value() ) {
        case EDIBLE:
        case TOO_FULL:
            if( ccb::domains::items::is_going_bad( it ) ) {
                return c_yellow;
            }
            if( ccb::domains::items::goes_bad( it ) ) {
                return c_light_cyan;
            }
            return c_cyan;
        case INEDIBLE:
        case INEDIBLE_MUTATION:
            return c_dark_gray;
        case ALLERGY:
        case ALLERGY_WEAK:
        case CANNIBALISM:
        case PARASITES:
            return c_red;
        case ROTTEN:
            return c_brown;
        case NAUSEA:
            return c_pink;
        case NO_TOOL:
            return base;
    }
    return base;
}

std::optional<nc_color> color_for_ranged_or_ammo_or_mag(
    const item &it, const Character &player_character, nc_color base )
{
    if( it.is_gun() ) {
        for( const ammotype &at : it.ammo_types() ) {
            bool has_ammo = !ccb::domains::character::get_ammo( player_character, at ).empty() ||
                            !ccb::domains::character::find_ammo( player_character, it, false, -1, false ).empty();
            bool has_mag = ccb::domains::items::magazine_integral( it ) ||
                           !ccb::domains::character::find_ammo( player_character, it, true, -1, false ).empty();
            if( has_ammo && has_mag ) {
                return c_green;
            }
            if( has_ammo || has_mag ) {
                return c_light_red;
            }
        }
        return base;
    }
    if( it.is_ammo() ) {
        bool has_gun = player_character.cache_has_item_with( "is_gun", &item::is_gun,
        [&it]( const item & i ) {
            return i.ammo_types().count( it.ammo_type() );
        } );
        bool has_mag = player_character.cache_has_item_with( "is_gun", &item::is_gun,
        [&it]( const item & i ) {
            return ccb::domains::items::magazine_integral( i ) && i.ammo_types().count( it.ammo_type() );
        } );
        has_mag = has_mag ? true :
                  player_character.cache_has_item_with( "is_magazine", &item::is_magazine,
        [&it]( const item & i ) {
            return i.ammo_types().count( it.ammo_type() );
        } );
        if( has_gun && has_mag ) {
            return c_green;
        }
        if( has_gun || has_mag ) {
            return c_light_red;
        }
        return base;
    }
    if( it.is_magazine() ) {
        bool has_gun = player_character.cache_has_item_with( "is_gun", &item::is_gun,
        [&it]( const item & other ) {
            return ccb::domains::items::magazine_compatible( other ).count( it.typeId() ) > 0;
        } );
        bool has_ammo = !ccb::domains::character::find_ammo( player_character, it, false, -1, false ).empty();
        if( has_gun && has_ammo ) {
            return c_green;
        }
        if( has_gun || has_ammo ) {
            return c_light_red;
        }
        return base;
    }
    return std::nullopt;
}

std::optional<nc_color> color_for_book_item(
    const item &it, const Character &player_character, nc_color base )
{
    if( !it.is_book() ) {
        return std::nullopt;
    }
    const islot_book &tmp = *it.type->book;
    if( !player_character.has_identified( it.typeId() ) ) {
        if( ( tmp.skill || it.type->can_use( "MA_MANUAL" ) ) ||
            !ccb::domains::character::studied_all_recipes( player_character, *it.type ) ) {
            return c_red;
        }
        return c_light_red;
    }
    if( tmp.skill &&
        player_character.get_skill_level_object( tmp.skill ).can_train() &&
        player_character.get_knowledge_level( tmp.skill ) >= tmp.req &&
        player_character.get_knowledge_level( tmp.skill ) < tmp.level ) {
        return c_light_blue;
    }
    if( it.type->can_use( "MA_MANUAL" ) &&
        !player_character.progression().martial_arts_data->has_martialart( martial_art_learned_from( *it.type ) ) ) {
        return c_light_blue;
    }
    if( tmp.skill &&
        player_character.get_skill_level_object( tmp.skill ).can_train() &&
        player_character.get_knowledge_level( tmp.skill ) < tmp.level ) {
        return c_pink;
    }
    if( !ccb::domains::character::studied_all_recipes( player_character, *it.type ) ) {
        return c_yellow;
    }
    return base;
}

} // namespace

nc_color ccb::domains::items::color_in_inventory( const item &item_self,  const Character *const ch )
{
    const Character *resolved_ch = ch;
    if( resolved_ch == nullptr && item_self.runtime_state().world != nullptr &&
        item_self.runtime_state().world->primary_avatar() != nullptr ) {
        resolved_ch = &item_self.runtime_state().world->player();
    }
    const Character &player_character = resolved_ch ? *resolved_ch : g->runtime().player(); // WAVE2-CROSS-SHARD

    // Only item not otherwise colored gets colored as favorite
    const nc_color base = item_self.is_favorite ? c_white : c_light_gray;
    if( const std::optional<nc_color> c = color_for_spellbook( item_self, player_character, base ) ) {
        return *c;
    }
    if( const std::optional<nc_color> c = color_for_status_flags( item_self, player_character ) ) {
        return *c;
    }
    if( const std::optional<nc_color> c = color_for_bionic_or_activity( item_self, player_character, base ) ) {
        return *c;
    }
    if( const std::optional<nc_color> c = color_for_food_item( item_self, player_character, base ) ) {
        return *c;
    }
    if( const std::optional<nc_color> c = color_for_ranged_or_ammo_or_mag( item_self, player_character, base ) ) {
        return *c;
    }
    if( const std::optional<nc_color> c = color_for_book_item( item_self, player_character, base ) ) {
        return *c;
    }
    return base;
}

void ccb::domains::items::handle_pickup_ownership( item &item_self,  Character &c )
{
    if( c.world() == nullptr ) {
        throw std::logic_error( "Character has no bound WorldRuntime" );
    }
    const map &here = c.world()->current_map();

    if( item_self.is_owned_by( c ) ) {
        return;
    }
    // Add ownership to item if unowned
    if( item_self.runtime_state().owner.is_null() ) {
        item_self.set_owner( c );
    } else {
        if( !item_self.is_owned_by( c ) && ( c.world()->controls() != nullptr ?
                                             c.world()->controls()->controlled( c ) :
                                             c.has_native_player_control() ) ) {
            const std::vector<Creature *> candidates =
                c.world()->creatures() != nullptr ?
                c.world()->creatures()->get_creatures_if( [&c, &here]( const Creature & cr ) {
                return &cr != &c && rl_dist( cr.pos_abs(), c.pos_abs() ) < MAX_VIEW_DISTANCE &&
                       cr.sees( here, c );
            } ) : std::vector<Creature *> {};
            struct theft_witness {
                Creature *creature;
                const npc *witness_npc;
                int monster_difficulty;
            };
            std::vector<theft_witness> witnesses;
            for( Creature *cr : candidates ) {
                const npc *const witness_npc = cr->as_npc();
                const monster *const witness_mon = witness_npc ? nullptr : cr->as_monster();
                bool owned_by = false;
                if( witness_npc ) {
                    owned_by = item_self.is_owned_by( *witness_npc );
                } else if( witness_mon ) {
                    owned_by = item_self.is_owned_by( *witness_mon );
                }
                if( owned_by ) {
                    witnesses.push_back( {
                        cr, witness_npc, witness_mon ? witness_mon->type->get_total_difficulty() : 0
                    } );
                }
            }
            std::sort( witnesses.begin(), witnesses.end(),
            []( const theft_witness & lhs, const theft_witness & rhs ) {
                if( !lhs.witness_npc && !rhs.witness_npc ) {
                    // Sort more difficult monsters first
                    return lhs.monster_difficulty > rhs.monster_difficulty;
                } else if( lhs.witness_npc && !rhs.witness_npc ) {
                    return true;
                } else if( !lhs.witness_npc && rhs.witness_npc ) {
                    return false;
                }
                return npc::theft_witness_compare( lhs.witness_npc, rhs.witness_npc );
            } );
            for( const theft_witness &w : witnesses ) {
                if( !w.witness_npc ) {
                    // Sorted to have NPCs first
                    break;
                }
                w.witness_npc->say( "<witnessed_thievery>", 7 );
            }
            if( !witnesses.empty() ) {
                ccb::domains::items::set_old_owner( item_self,  item_self.get_owner() );
                witnesses[0].creature->witness_thievery( (&item_self) );
            }
            item_self.set_owner( c );
        }
    }
}

void ccb::domains::items::on_pickup( item &item_self,  Character &p )
{
    // Fake characters are used to determine pickup weight and volume
    if( p.is_fake() ) {
        return;
    }
    // if game is loaded - don't want ownership assigned during char creation
    if( p.world() != nullptr && p.world()->primary_character() != nullptr &&
        p.world()->primary_character()->getID().is_valid() ) {
        ccb::domains::items::handle_pickup_ownership( item_self,  p );
    }
    item_self.get_contents().on_pickup( p, (&item_self) );

    ccb::domains::character::flag_encumbrance( p );
    ccb::domains::character::on_item_acquire( p,  item_self );
}

void ccb::domains::items::update_inherited_flags( item &item_self )
{
    item_self.tags_state().inherited_tags_cache.clear();

    auto const inehrit_flags = [&item_self]( item::FlagsSetType const & Flags ) {
        for( flag_id const &f : Flags ) {
            if( f->inherit() ) {
                item_self.tags_state().inherited_tags_cache.insert( f );
            }
        }
    };

    for( const item *e : item_self.is_gun() ? ccb::domains::items::gunmods( item_self ) : ccb::domains::items::toolmods( item_self ) ) {
        // gunmods fired separately do not contribute to base gun flags
        if( !e->is_gun() ) {
            inehrit_flags( e->get_flags() );
            inehrit_flags( e->type->get_flags() );
        }
    }

    for( const item_pocket *pocket : item_self.get_contents().get_container_pockets() ) {
        if( pocket->inherits_flags() ) {
            for( const item *e : pocket->all_items_top() ) {
                inehrit_flags( e->get_flags() );
                inehrit_flags( e->type->get_flags() );
            }
        }
    }

    // ensure efiles in device can be used in darkness if edevice can be used in darkness
    if( item_self.has_flag( flag_CAN_USE_IN_DARK ) ) {
        for( item *file : ccb::domains::items::efiles( item_self ) ) {
            file->set_flag( flag_CAN_USE_IN_DARK );
        }
    }

    item_self.tags_state().hot_flags_inherited = 0;
    const item::FlagsSetType &inherited = item_self.tags_state().inherited_tags_cache;
    for( const flag_id &f : inherited ) {
        item_self.tags_state().hot_flags_inherited |= hot_bit_for( f );
    }

    ccb::domains::items::update_prefix_suffix_flags( item_self );
}

void ccb::domains::items::update_prefix_suffix_flags( item &item_self )
{
    item_self.tags_state().prefix_tags_cache.clear();
    item_self.tags_state().suffix_tags_cache.clear();
    auto const insert_prefix_suffix_flags = [&item_self]( item::FlagsSetType const & Flags ) {
        for( flag_id const &f : Flags ) {
            ccb::domains::items::update_prefix_suffix_flags( item_self,  f );
        }
    };
    insert_prefix_suffix_flags( item_self.get_flags() );
    insert_prefix_suffix_flags( item_self.type->get_flags() );
    insert_prefix_suffix_flags( item_self.tags_state().inherited_tags_cache );
}

void ccb::domains::items::update_prefix_suffix_flags( item &item_self,  const flag_id &f )
{
    if( !f->item_prefix().empty() ) {
        item_self.tags_state().prefix_tags_cache.insert( f );
    }
    if( !f->item_suffix().empty() ) {
        item_self.tags_state().suffix_tags_cache.insert( f );
    }
}
