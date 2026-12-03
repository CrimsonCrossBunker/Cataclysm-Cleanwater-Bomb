#define MP_ENABLED
#include <activity_tracker.h>
#include <body_part_set.h>
#include <bodypart.h>
#include <character_id.h>
#include <compatibility.h>
#include <craft_command.h>
#include <creature.h>
#include <damage.h>
#include <flat_set.h>
#include <global_vars.h>
#include <grab.h>
#include <item_source.h>
#include <kill_statistics.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <player_activity.h>
#include <pocket_type.h>
#include <point.h>
#include <ranged.h>
#include <safe_reference.h>
#include <sleep.h>
#include <subbodypart.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <visitable.h>
#include <weighted_list.h>

#include "character_action_guard.h"
#include "game.h"
#include "item_activation.h"
#include "item_consumption.h"
#include "sim/world/world_runtime.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "addiction.h"
#include "anatomy.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bonuses.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "city.h"
#include "clone_ptr.h"
#include "color.h"
#include "combat_training.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "dialogue.h"
#include "display.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_repair.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse_actor.h"
#include "line.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "memorial_logger.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#ifdef MP_ENABLED
    #include "mp_client_conn.h"
    #include "mp_gamestate.h"
    #include "mp_inventory_activity.h"
#endif
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overlay_ordering.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "profession.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "scent_map.h"
#include "skill.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "submap.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/game/sim_world.h"


std::vector<std::pair<std::string, std::string>> Character::get_overlay_ids() const
{
    std::vector<std::pair<std::string, std::string>> rval;
    std::multimap<int, std::pair<std::string, std::string>> mutation_sorting;
    int order;
    std::string overlay_id;
    std::string variant;
    // first get effects
    if( show_creature_overlay_icons ) {
        for( const auto &eff_pr : *effects ) {
            rval.emplace_back( "effect_" + eff_pr.first.str(), "" );
        }
    }

    // then get mutations
    for( const auto &mut : body_state_.cached_mutations ) {
        if( mut.second.corrupted > 0 || !mut.second.show_sprite ) {
            continue;
        }
        overlay_id = ( mut.second.powered ? "active_" : "" ) + mut.first.str();
        if( mut.second.variant != nullptr ) {
            variant = mut.second.variant->id;
        }
        order = get_overlay_order_of_mutation( overlay_id );
        mutation_sorting.emplace( order, std::pair<std::string, std::string> { overlay_id, variant } );
    }

    // then get bionics
    for( const bionic &bio : *body_state_.my_bionics ) {
        if( !bio.show_sprite ) {
            continue;
        }
        overlay_id = ( bio.powered ? "active_" : "" ) + bio.id.str();
        order = get_overlay_order_of_mutation( overlay_id );
        mutation_sorting.emplace( order, std::pair<std::string, std::string> { overlay_id, "" } );
    }

    for( auto &mutorder : mutation_sorting ) {
        rval.emplace_back( "mutation_" + mutorder.second.first, mutorder.second.second );
    }

    // next clothing
    inventory_.worn.get_overlay_ids( rval );

    // last weapon
    // TODO: might there be clothing that covers the weapon?
    if( is_armed() ) {
        const std::string variant = ccb::domains::items::has_itype_variant( inventory_.weapon ) ? ccb::domains::items::itype_variant( inventory_.weapon ).id : "";
        rval.emplace_back( "wielded_" + inventory_.weapon.typeId().str(), variant );
    }

    if( !ccb::domains::character::is_walking( *this ) && show_creature_overlay_icons ) {
        rval.emplace_back( body_state_.move_mode.str(), "" );
    }

    return rval;
}

std::vector<std::pair<std::string, std::string>> Character::get_overlay_ids_when_override_look()
const
{
    std::vector<std::pair<std::string, std::string>> rval;
    if( !show_creature_overlay_icons ) {
        return rval;
    }
    // first get effects
    for( const auto &eff_pr : *effects ) {
        rval.emplace_back( "effect_" + eff_pr.first.str(), "" );
    }
    // then move_move sign
    if( !ccb::domains::character::is_walking( *this ) ) {
        rval.emplace_back( body_state_.move_mode.str(), "" );
    }
    return rval;
}



const profession *Character::get_profession() const
{
    return identity_.prof;
}

std::set<const profession *> Character::get_hobbies() const
{
    return identity_.hobbies;
}



std::vector<std::string> Character::extended_description() const
{
    std::vector<std::string> tmp;
    std::string name_str = colorize( get_name(), basic_symbol_color() );
    if( this == &( world() != nullptr ? world()->u() : g->runtime().u() ) ) {
        // <bad>This is me, <player_name>.</bad>
        tmp.emplace_back( string_format( _( "This is you - %s." ), name_str ) );
    } else {
        tmp.emplace_back( string_format( _( "This is %s." ), name_str ) );
    }

    tmp.emplace_back( "--" );

    const std::vector<bodypart_id> &bps = get_all_body_parts( get_body_part_flags::only_main );
    // Find length of bp names, to align
    // accumulate looks weird here, any better function?
    int longest = std::accumulate( bps.begin(), bps.end(), 0,
    []( int m, bodypart_id bp ) {
        return std::max( m, utf8_width( body_part_name_as_heading( bp, 1 ) ) );
    } );

    // This is a stripped-down version of the body_window function
    // This should be extracted into a separate function later on
    for( const bodypart_id &bp : bps ) {
        const std::string &bp_heading = body_part_name_as_heading( bp, 1 );

        const nc_color state_col = display::limb_color( *this, bp, true, true, true );
        nc_color name_color = state_col;
        std::pair<std::string, nc_color> hp_bar = get_hp_bar( get_part_hp_cur( bp ), get_part_hp_max( bp ),
            false );
        std::pair<std::string, nc_color> hp_numbers =
        { " " + std::to_string( get_part_hp_cur( bp ) ) + "/" + std::to_string( get_part_hp_max( bp ) ), c_white };

        std::string bp_stat = colorize( left_justify( bp_heading, longest ), name_color );
        if( debug_mode ) {
            bp_stat += colorize( hp_numbers.first, hp_numbers.second );
        } else {
            // Trailing bars. UGLY!
            // TODO: Integrate into get_hp_bar somehow
            bp_stat += colorize( hp_bar.first, hp_bar.second );
            bp_stat += colorize( std::string( 5 - utf8_width( hp_bar.first ), '.' ), c_white );
        }
        tmp.emplace_back( bp_stat );
    }

    tmp.emplace_back( "--" );
    std::string wielding;
    if( inventory_.weapon.is_null() ) {
        wielding = _( "Nothing" );
    } else {
        wielding = inventory_.weapon.tname();
    }

    tmp.emplace_back( string_format( _( "Wielding: %s" ), colorize( wielding, c_red ) ) );
    std::string wearing = _( "Wearing:" ) + std::string( " " );

    const std::list<item_location> visible_worn_items = ccb::domains::character::get_visible_worn_items( *this );
    std::string worn_string = enumerate_as_string( visible_worn_items.begin(), visible_worn_items.end(),
    []( const item_location & it ) {
        return it.get_item()->tname();
    } );
    wearing += !worn_string.empty() ? worn_string : _( "Nothing" );
    tmp.emplace_back( wearing );

    int visibility_cap = ( world() != nullptr ? world()->player() :
                           g->runtime().player() ).get_mutation_visibility_cap( this );
    const std::string trait_str = ccb::domains::character::visible_mutations( *this,  visibility_cap );
    if( !trait_str.empty() ) {
        tmp.emplace_back( string_format( _( "Traits: %s" ), trait_str ) );
    }

    std::vector<std::string> ret;
    ret.reserve( tmp.size() );
    for( const std::string &s : tmp ) {
        ret.emplace_back( replace_colors( s ) );
    }

    return ret;
}

social_modifiers ccb::domains::character::get_mutation_bionic_social_mods( const Character &char_self )
{
    social_modifiers mods;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        mods += mut->social_mods;
    }
    for( const bionic &bio : *char_self.body_state().my_bionics ) {
        mods += bio.info().social_mods;
    }
    return mods;
}



faction_id Character::get_faction_id() const
{
    const faction *fac = get_faction();
    return fac == nullptr ? faction_id() : fac->id;
}

void Character::set_fac_id( const std::string &my_fac_id )
{
    identity_.fac_id = faction_id( my_fac_id );
}



bool ccb::domains::character::is_visible_in_range( const Character &char_self,  const Creature &critter, const int range )
{
    const map &here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                      g->runtime().current_map();

    return char_self.sees( here, critter ) && rl_dist( char_self.pos_abs(), critter.pos_abs() ) <= range;
}

std::vector < Creature * > ccb::domains::character::get_visible_creatures( const Character &char_self,  const int range )
{
    const map &here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                      g->runtime().current_map();
    const tripoint_abs_ms origin = here.get_abs( ccb::domains::maps::observer_position( here,  char_self ) );

    return g->get_creatures_if( [&char_self, range, &here, origin]( const Creature & critter ) -> bool {
        return (&char_self) != &critter && origin != critter.pos_abs() &&
                rl_dist( origin, critter.pos_abs() ) <= range && char_self.sees( here, critter );
    } );
}

std::vector < vehicle * > ccb::domains::character::get_visible_vehicles( const Character &char_self,  const int range )
{
    const map &here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                      g->runtime().current_map();
    const tripoint_abs_ms origin = here.get_abs( ccb::domains::maps::observer_position( here,  char_self ) );

    return g->get_vehicles_if( [&char_self, range, &here, origin]( const vehicle & veh ) -> bool {
        return rl_dist( origin, veh.pos_abs() ) <= range && char_self.sees( here, veh.pos_bub( here ) );
    } );
}

std::vector < Creature * > ccb::domains::character::get_targetable_creatures( const Character &char_self,  const int range, bool melee )
{
    map &here = ( char_self.world() != nullptr &&
                  char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                g->runtime().current_map();
    const tripoint_abs_ms origin = here.get_abs( ccb::domains::maps::observer_position( here,  char_self ) );
    return g->get_creatures_if( [&char_self, range, melee, &here,
    origin]( const Creature & critter ) -> bool {
        //the call to map.sees is to make sure that even if we can see it through walls
        //via a mutation or cbm we only attack targets with a line of sight
        bool can_see = ( ( char_self.sees( here, critter ) || ccb::domains::character::sees_with_specials( char_self,  critter ) ) && !ccb::domains::maps::find_clear_path( here,  here.get_bub( origin ), critter.pos_bub( here ), true ).empty( ) );
        if( can_see && melee )  //handles the case where we can see something with glass in the way for melee attacks
        {
            std::vector < tripoint_bub_ms > path = ccb::domains::maps::find_clear_path( here,  here.get_bub( origin ),
                critter.pos_bub( here ) );
            for( const tripoint_bub_ms &point : path ) {
                if( here.impassable( point ) &&
                    !( char_self.inventory_state().weapon.has_flag( flag_SPEAR ) && // Fences etc. Spears can stab through those
                       here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE,
                                      point ) ) ) { //this mirrors melee.cpp function reach_attack
                    can_see = false;
                    break;
                }
            }
        }
        bool in_range = std::round( rl_dist_exact( origin, critter.pos_abs() ) ) <= range;
        if( melee && !ccb::domains::character::can_reach_attack( char_self,  critter ) )
        {
            in_range = false;
        }
#ifdef MP_ENABLED
        const std::optional<int> critter_char_id = critter.character_stable_id();
        bool valid_target = (&char_self) != &critter && origin != critter.pos_abs() &&
                            char_self.attitude_to( critter ) != Creature::Attitude::FRIENDLY &&
                            !( critter_char_id && cata_mp::is_partner_npc( character_id( *critter_char_id ) ) );
#else
        bool valid_target = (&char_self) != &critter && origin != critter.pos_abs() &&
                            attitude_to( critter ) != Creature::Attitude::FRIENDLY;
#endif
        return valid_target && in_range && can_see;
    } );
}

int Character::get_mutation_visibility_cap( const Character *observed ) const
{
    // as of now, visibility of mutations is between 0 and 10
    // 10 perception and 10 distance would see all mutations - cap 0
    // 10 perception and 30 distance - cap 5, some mutations visible
    // 3 perception and 3 distance would see all mutations - cap 0
    // 3 perception and 15 distance - cap 5, some mutations visible
    // 3 perception and 20 distance would be barely able to discern huge antlers on a person - cap 10
    const int dist = rl_dist( pos_bub(), observed->pos_bub() );
    int visibility_cap;
    if( get_per() <= 1 ) {
        visibility_cap = INT_MAX;
    } else {
        visibility_cap = std::round( dist * dist / 20.0 / ( get_per() - 1 ) );
    }
    return visibility_cap;
}

std::vector < Creature * > ccb::domains::character::get_hostile_creatures( const Character &char_self,  int range )
{
    const map &here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                      g->runtime().current_map();

    return g->get_creatures_if( [&char_self, range, &here]( const Creature & critter ) -> bool {
        // Fixes circular distance range for ranged attacks
        float dist_to_creature = std::round( rl_dist_exact( char_self.pos_abs(), critter.pos_abs() ) );
        return (&char_self) != &critter && char_self.pos_abs() != critter.pos_abs() &&
                dist_to_creature <= range && critter.attitude_to( char_self ) == Creature::Attitude::HOSTILE
                && char_self.sees( here, critter );
    } );
}



std::vector < std::string > ccb::domains::character::short_description_parts( const Character &char_self )
{
    std::vector < std::string > result;

    if( char_self.is_armed() ) {
        result.push_back( _( "Wielding: " ) + char_self.inventory_state().weapon.tname() );
    }
    const std::list < item_location > visible_worn_items = ccb::domains::character::get_visible_worn_items( char_self );
    const std::string worn_str = enumerate_as_string( visible_worn_items.begin(),
        visible_worn_items.end(),
    []( const item_location & it ) {
        return it.get_item()->tname();
    } );
    if( !worn_str.empty() ) {
        result.push_back( _( "Wearing: " ) + worn_str );
    }
    const int visibility_cap = 0; // no cap
    const std::string trait_str = ccb::domains::character::visible_mutations( char_self,  visibility_cap );
    if( !trait_str.empty() ) {
        result.push_back( _( "Traits: " ) + trait_str );
    }
    return result;
}

std::string ccb::domains::character::short_description( const Character &char_self )
{
    return string_join( ccb::domains::character::short_description_parts( char_self ), ";   " );
}



Creature::Attitude Creature::attitude_perceived_by( const Character & ) const
{
    return Attitude::NEUTRAL;
}

Creature::Attitude monster::attitude_perceived_by( const Character &observer ) const
{
    if( friendly != 0 ) {
        return Attitude::FRIENDLY;
    }
    switch( attitude( const_cast < Character * >( &observer ) ) ) {
        // player probably does not want to harm them, but doesn't care much at all.
        case MATT_FOLLOW:
        case MATT_FPASSIVE:
        case MATT_IGNORE:
        case MATT_FLEE:
            return Attitude::NEUTRAL;
        // player does not want to harm those.
        case MATT_FRIEND:
            return Attitude::FRIENDLY;
        case MATT_ATTACK:
            return Attitude::HOSTILE;
        case MATT_NULL:
        case NUM_MONSTER_ATTITUDES:
            break;
    }

    return Attitude::NEUTRAL;
}

Creature::Attitude npc::attitude_perceived_by( const Character & ) const
{
    if( is_enemy() ) {
        return Attitude::HOSTILE;
    } else if( is_player_ally() ) {
        return Attitude::FRIENDLY;
    }
    return Attitude::NEUTRAL;
}

Creature::Attitude Character::attitude_to( const Creature &other ) const
{
    return &other == this ? Attitude::FRIENDLY : other.attitude_perceived_by( *this );
}

npc_attitude Character::get_attitude() const
{
    return NPCATT_NULL;
}



bool ccb::domains::character::add_faction_warning( const Character &char_self,  const faction_id &id )
{
    const auto it = char_self.identity().warning_record.find( id );
    if( it != char_self.identity().warning_record.end() ) {
        it->second.first += 1;
        if( it->second.second - calendar::now( char_self.world() ) > 5_minutes ) {
            it->second.first -= 1;
        }
        it->second.second = calendar::now( char_self.world() );
        if( it->second.first > 3 ) {
            return true;
        }
    } else {
        char_self.identity().warning_record[id] = std::make_pair( 1, calendar::now( char_self.world() ) );
    }
    faction *fac = g->sim_world().faction_manager_ptr->get( id );
    if( fac != nullptr &&
        &char_self == &( char_self.world() != nullptr ? char_self.world()->u() : g->runtime().u() ) &&
        !fac->lone_wolf_faction ) {
        fac->likes_u -= 1;
        fac->respects_u -= 1;
        fac->trusts_u -= 1;
    }
    return false;
}

int ccb::domains::character::current_warnings_fac( Character &char_self,  const faction_id &id )
{
    const auto it = char_self.identity().warning_record.find( id );
    if( it != char_self.identity().warning_record.end() ) {
        if( it->second.second - calendar::now( char_self.world() ) > 5_minutes ) {
            it->second.first = std::max( 0,
                                         it->second.first - 1 );
        }
        return it->second.first;
    }
    return 0;
}

bool ccb::domains::character::beyond_final_warning( Character &char_self,  const faction_id &id )
{
    const auto it = char_self.identity().warning_record.find( id );
    if( it != char_self.identity().warning_record.end() ) {
        if( it->second.second - calendar::now( char_self.world() ) > 5_minutes ) {
            it->second.first = std::max( 0,
                                         it->second.first - 1 );
        }
        return it->second.first > 3;
    }
    return false;
}
