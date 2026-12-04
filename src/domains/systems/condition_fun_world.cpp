#include "condition.h"
#include "domains/systems/systems_internal.h"
#include "game.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "basecamp.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "character_id.h"
#include "coordinates.h"
#include "creature.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "enum_conversions.h"
#include "enum_traits.h"
#include "faction.h"
#include "field.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "generic_factory.h"
#include "global_vars.h"
#include "item_category.h"
#include "item_location.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_parser.h"
#include "math_parser_diag_value.h"
#include "math_parser_type.h"
#include "memory_fast.h"
#include "messages.h"
#include "mission.h"
#include "mission_dialogue.h"
#include "mod_id_compat.h"
#include "mtype.h"
#include "mutation.h"
#include "options.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "point.h"
#include "profession.h"
#include "recipe_groups.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "type_id.h"
#include "units.h"
#include "vehicle.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weather.h"
#include "widget.h"
#include "worldfactory.h"
#include "domains/items/item_crafting_ops.h"


namespace
{
const ccb::sim::WorldRuntime *cond_world_runtime( const const_dialogue &d )
{
    return d.world() != nullptr ? d.world() : ( g != nullptr ? &g->runtime() : nullptr );
}
} // namespace

namespace conditional_fun
{

conditional_t::func f_at_om_location( const JsonObject &jo, std::string_view member,
                                      bool is_npc )
{
    str_or_var location = get_str_or_var( jo.get_member( member ), member, true );
    return [location, is_npc]( const_dialogue const & d ) {
        overmapbuffer *omb = g ? g->runtime().overmaps() : nullptr;
        if( omb == nullptr ) {
            return false;
        }
        const tripoint_abs_omt omt_pos = d.const_actor( is_npc )->pos_abs_omt();
        const oter_id &omt_ter = omb->ter( omt_pos );
        const std::string &omt_str = omt_ter.id().str();
        std::string location_value = location.evaluate( d );

        if( location_value == "FACTION_CAMP_ANY" ) {
            std::optional<basecamp *> bcp = omb->find_camp( omt_pos.xy() );
            if( bcp ) {
                return true;
            }
            // TODO: legacy check to be removed once primitive field camp OMTs have been purged
            return omt_str.find( "faction_base_camp" ) != std::string::npos;
        } else if( location_value == "FACTION_CAMP_START" ) {
            const std::optional<mapgen_arguments> *maybe_args = omb->mapgen_args( omt_pos );
            return !recipe_group::get_recipes_by_id( "all_faction_base_types", omt_ter, maybe_args ).empty();
        } else {
            return oter_no_dir_or_connections( omt_ter ) == location_value;
        }
    };
}

conditional_t::func f_overmap_at_point( const JsonObject &jo, std::string_view member )
{

    str_or_var location = get_str_or_var( jo.get_member( member ), member, true );

    std::optional<var_info> loc_var;
    optional( jo, false, "point", loc_var );

    return [loc_var, location]( const_dialogue const & d ) {
        overmapbuffer *omb = g ? g->runtime().overmaps() : nullptr;
        if( omb == nullptr ) {
            return false;
        }
        tripoint_abs_ms target_location;
        if( loc_var.has_value() ) {
            target_location = read_var_value( *loc_var, d ).tripoint();
        } else {
            target_location = d.const_actor( false )->pos_abs();
        }
        tripoint_abs_omt omt_pos = project_to<coords::omt>( target_location );
        const oter_id &omt_ter = omb->ter( omt_pos );
        std::string location_value = location.evaluate( d );

        return oter_no_dir_or_connections( omt_ter ) == location_value;
    };
}

conditional_t::func f_near_om_location( const JsonObject &jo, std::string_view member,
                                        bool is_npc )
{
    str_or_var location = get_str_or_var( jo.get_member( member ), member, true );
    const dbl_or_var range = get_dbl_or_var( jo, "range", false, 1 );
    return [location, range, is_npc]( const_dialogue const & d ) {
        overmapbuffer *omb = g ? g->runtime().overmaps() : nullptr;
        if( omb == nullptr ) {
            return false;
        }
        const tripoint_abs_omt omt_pos = d.const_actor( is_npc )->pos_abs_omt();
        // A literal location is the same for every tile, so evaluate and classify it once.
        // A variable or function location is still evaluated for each tile, after that
        // tile's terrain is read: reading terrain can generate an overmap, and placing its
        // specials can run EOCs or Lua that change the value.
        const bool constant_location = location.is_constant();
        std::string location_value;
        bool camp_any = false;
        bool camp_start = false;
        const auto evaluate_location = [&]() {
            location_value = location.evaluate( d );
            camp_any = location_value == "FACTION_CAMP_ANY";
            camp_start = location_value == "FACTION_CAMP_START";
        };
        if( constant_location ) {
            evaluate_location();
        }
        for( const tripoint_abs_omt &curr_pos : points_in_radius( omt_pos,
                range.evaluate( d ) ) ) {
            const oter_id &omt_ter = omb->ter( curr_pos );
            if( !constant_location ) {
                evaluate_location();
            }

            if( camp_any ) {
                std::optional<basecamp *> bcp = omb->find_camp( curr_pos.xy() );
                if( bcp ) {
                    return true;
                }
                // TODO: legacy check to be removed once primitive field camp OMTs have been purged
                if( omt_ter.id().str().find( "faction_base_camp" ) != std::string::npos ) {
                    return true;
                }
            } else if( camp_start ) {
                const auto *maybe_args = omb->mapgen_args( omt_pos );
                if( !recipe_group::get_recipes_by_id( "all_faction_base_types", omt_ter,
                                                      maybe_args ).empty() ) {
                    return true;
                }
            } else if( oter_no_dir_or_connections( omt_ter ) == location_value ) {
                return true;
            }
        }
        // should never get here this is for safety
        return false;
    };
}


conditional_t::func f_is_season( const JsonObject &jo, std::string_view member )
{
    str_or_var season_name = get_str_or_var( jo.get_member( member ), member, true );
    return [season_name]( const_dialogue const & d ) {
        const season_type season = season_of_year( calendar::now( cond_world_runtime( d ) ) );
        return ( season == SPRING && season_name.evaluate( d ) == "spring" ) ||
               ( season == SUMMER && season_name.evaluate( d ) == "summer" ) ||
               ( season == AUTUMN && season_name.evaluate( d ) == "autumn" ) ||
               ( season == WINTER && season_name.evaluate( d ) == "winter" );
    };
}

conditional_t::func f_mission_goal( const JsonObject &jo, std::string_view member,
                                    bool is_npc )
{
    str_or_var mission_goal_str = get_str_or_var( jo.get_member( member ), member, true );
    return [mission_goal_str, is_npc]( const_dialogue const & d ) {
        mission *miss = d.const_actor( is_npc )->selected_mission();
        if( !miss ) {
            return false;
        }
        const mission_goal mgoal = io::string_to_enum<mission_goal>( mission_goal_str.evaluate( d ) );
        return miss->get_type().goal == mgoal;
    };
}


conditional_t::func f_is_alive( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->get_is_alive();
    };
}

conditional_t::func f_is_warm( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_warm();
    };
}

conditional_t::func f_exists( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        if( ( is_npc && !d.has_beta ) || ( !is_npc && !d.has_alpha ) ) {
            return false;
        } else {
            return true;
        }
    };
}
conditional_t::func f_is_avatar( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        const Character *ch = d.const_actor( is_npc )->get_const_character();
        return ch != nullptr && ch == &( ch->world() != nullptr ? ch->world()->u() : g->runtime().u() );
    };
}

conditional_t::func f_is_npc( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->get_const_npc();
    };
}

conditional_t::func f_is_character( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->get_const_character();
    };
}

conditional_t::func f_is_monster( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->get_const_monster();
    };
}

conditional_t::func f_is_item( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->get_const_item();
    };
}

conditional_t::func f_is_furniture( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->get_const_computer();
    };
}

conditional_t::func f_is_vehicle( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->get_const_vehicle();
    };
}

conditional_t::func f_vehicle_owned_by_avatar( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        const vehicle *veh = d.const_actor( is_npc )->get_const_vehicle();
        return veh && veh->is_owned_by( veh->world() != nullptr ? veh->world()->u() : g->runtime().u() );
    };
}

conditional_t::func f_player_see( bool is_npc )
{
    const map &here = g->runtime().current_map();

    return [is_npc, &here]( const_dialogue const & d ) {
        if( d.has_actor( is_npc ) ) {
            const Creature *c = d.const_actor( is_npc )->get_const_creature();
            viewer &player_view = ( c != nullptr && c->world() != nullptr &&
                                    c->world()->player_view() != nullptr ) ?
                                  *c->world()->player_view() : *g->runtime().player_view();
            return player_view.sees( here, *c );
        }
        return false;
    };
}

conditional_t::func f_see_opposite( bool is_npc )
{
    const map &here = g->runtime().current_map();

    return [is_npc, &here]( const_dialogue const & d ) {
        if( d.const_actor( is_npc )->get_const_creature() &&
            d.const_actor( !is_npc )->get_const_creature() ) {
            return d.const_actor( is_npc )->get_const_creature()->sees(
                       here, *d.const_actor( !is_npc )->get_const_creature() );
        } else {
            return false;
        }
    };
}

conditional_t::func f_see_opposite_coordinates( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        const Creature *c_alpha = d.const_actor( is_npc )->get_const_creature();
        const Creature *c_beta = d.const_actor( !is_npc )->get_const_creature();
        if( c_alpha && c_beta ) {
            const map &here = ( c_alpha->world() != nullptr &&
                                c_alpha->world()->active_map_context() != nullptr ) ?
                              c_alpha->world()->current_map() : g->runtime().current_map();
            tripoint_bub_ms alpha_pos = c_alpha->pos_bub( here );
            tripoint_bub_ms beta_pos = c_beta->pos_bub( here );

            // function is made specifically to bypass light level, and the only way to pick the creature vision distance is affected by light level
            // hence MAX_VIEW_DISTANCE
            return here.sees( alpha_pos, beta_pos, MAX_VIEW_DISTANCE );

        } else {
            return false;
        }
    };
}

conditional_t::func f_has_alpha()
{
    return []( const_dialogue const & d ) {
        return d.has_alpha;
    };
}

conditional_t::func f_has_beta()
{
    return []( const_dialogue const & d ) {
        return d.has_beta;
    };
}

conditional_t::func f_is_driven( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_driven();
    };
}

conditional_t::func f_is_remote_controlled( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_remote_controlled();
    };
}

conditional_t::func f_can_fly( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->can_fly();
    };
}

conditional_t::func f_is_flying( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_flying();
    };
}

conditional_t::func f_can_float( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->can_float();
    };
}

conditional_t::func f_is_floating( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_floating();
    };
}

conditional_t::func f_is_falling( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_falling();
    };
}

conditional_t::func f_is_skidding( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_skidding();
    };
}

conditional_t::func f_is_sinking( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_sinking();
    };
}

conditional_t::func f_is_on_rails( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_on_rails();
    };
}

conditional_t::func f_is_avatar_passenger( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_passenger( g->runtime().player() );
    };
}

conditional_t::func f_is_in_vehicle( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_in_vehicle();
    };
}


conditional_t::func f_is_controlling_vehicle( bool is_npc )
{
    const map &here = g->runtime().current_map();

    return [is_npc, &here]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        if( const optional_vpart_position &vp = here.veh_at( actor->pos_bub( here ) ) ) {
            return actor->is_in_control_of( vp->vehicle() );
        }
        return false;
    };
}

conditional_t::func f_is_driving( bool is_npc )
{
    const map &here = g->runtime().current_map();

    return [is_npc, &here]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        if( const optional_vpart_position &vp = here.veh_at( actor->pos_abs( ) ) ) {
            return vp->vehicle().is_moving() && actor->is_in_control_of( vp->vehicle() );
        }
        return false;
    };
}

conditional_t::func f_has_stolen_item( bool /*is_npc*/ )
{
    return []( const_dialogue const & d ) {
        return d.const_actor( false )->has_stolen_item( *d.const_actor( true ) );
    };
}

conditional_t::func f_is_day()
{
    return []( const_dialogue const & d ) {
        return !is_night( calendar::now( cond_world_runtime( d ) ) );
    };
}

conditional_t::func f_is_outside( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return is_creature_outside( *d.const_actor( is_npc )->get_const_creature() );
    };
}

conditional_t::func f_tile_is_outside( const JsonObject &jo, std::string_view member )
{
    std::optional<var_info> loc_var;
    optional( jo, false, member, loc_var );

    return [loc_var]( const_dialogue const & d ) {
        map &here = g->runtime().current_map();
        tripoint_abs_ms target_location;
        if( loc_var.has_value() ) {
            target_location = read_var_value( *loc_var, d ).tripoint();
        } else {
            target_location = d.const_actor( false )->pos_abs();
        }
        return here.is_outside( here.get_bub( target_location ) );
    };
}

conditional_t::func f_is_underwater( bool is_npc )
{
    const map &here = g->runtime().current_map();

    return [is_npc, &here]( const_dialogue const & d ) {
        return here.is_divable( d.const_actor( is_npc )->pos_bub( here ) );
    };
}

conditional_t::func f_one_in_chance( const JsonObject &jo, std::string_view member )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [dov]( const_dialogue const & d ) {
        return ccb::sim::random::chance( d.world(),  dov.evaluate( d ) );
    };
}

conditional_t::func f_line_of_sight( const JsonObject &jo, std::string_view member )
{
    dbl_or_var range = get_dbl_or_var( jo, member );
    var_info loc_var_1 = read_var_info( jo.get_object( "loc_1" ) );
    var_info loc_var_2 = read_var_info( jo.get_object( "loc_2" ) );
    bool with_fields = true;
    if( jo.has_bool( "with_fields" ) ) {
        with_fields = jo.get_bool( "with_fields" );
    }
    return [range, loc_var_1, loc_var_2, with_fields]( const_dialogue const & d ) {
        map &here = g->runtime().current_map();
        tripoint_bub_ms loc_1 = here.get_bub( read_var_value( loc_var_1, d ).tripoint() );
        tripoint_bub_ms loc_2 = here.get_bub( read_var_value( loc_var_2, d ).tripoint() );

        return here.sees( loc_1, loc_2, range.evaluate( d ), with_fields );
    };
}


conditional_t::func f_x_in_y_chance( const JsonObject &jo, std::string_view member )
{
    const JsonObject &var_obj = jo.get_object( member );
    dbl_or_var dovx = get_dbl_or_var( var_obj, "x" );
    dbl_or_var dovy = get_dbl_or_var( var_obj, "y" );
    return [dovx, dovy]( const_dialogue const & d ) {
        return ccb::sim::random::ratio( d.world(),  dovx.evaluate( d ),
                       dovy.evaluate( d ) );
    };
}

conditional_t::func f_is_weather( const JsonObject &jo, std::string_view member )
{
    str_or_var weather = get_str_or_var( jo.get_member( member ), member, true );
    return [weather]( const_dialogue const & d ) {
        return ( *( d.world() != nullptr &&
                    d.world()->weather() != nullptr ? d.world()->weather() : cond_world_runtime(
                        d )->weather() ) ).weather_id ==
               weather_type_id( weather.evaluate( d ) );
    };
}

conditional_t::func f_map_ter_furn_with_flag( const JsonObject &jo, std::string_view member )
{
    str_or_var furn_type = get_str_or_var( jo.get_member( member ), member, true );
    var_info loc_var = read_var_info( jo.get_object( "loc" ) );
    bool terrain = true;
    if( member == "map_terrain_with_flag" ) {
        terrain = true;
    } else if( member == "map_furniture_with_flag" ) {
        terrain = false;
    }
    return [terrain, furn_type, loc_var]( const_dialogue const & d ) {
        map &here = g->runtime().current_map();
        tripoint_bub_ms loc = here.get_bub( read_var_value( loc_var, d ).tripoint() );
        if( terrain ) {
            return here.ter( loc )->has_flag( furn_type.evaluate( d ) );
        } else {
            return here.furn( loc )->has_flag( furn_type.evaluate( d ) );
        }
    };
}

conditional_t::func f_map_is_passable( const JsonObject &jo, std::string_view member )
{
    var_info loc_var = read_var_info( jo.get_object( member ) );
    return [loc_var]( const_dialogue const & d ) {
        map &here = g->runtime().current_map();
        const tripoint_bub_ms loc = here.get_bub( read_var_value( loc_var, d ).tripoint() );
        return !here.impassable( loc );
    };
}

conditional_t::func f_map_ter_furn_id( const JsonObject &jo, std::string_view member )
{
    str_or_var furn_type = get_str_or_var( jo.get_member( member ), member, true );
    var_info loc_var = read_var_info( jo.get_object( "loc" ) );

    return [member, furn_type, loc_var]( const_dialogue const & d ) {
        map &here = g->runtime().current_map();
        tripoint_bub_ms loc = here.get_bub( read_var_value( loc_var, d ).tripoint() );
        if( member == "map_terrain_id" ) {
            return here.ter( loc ) == ter_id( furn_type.evaluate( d ) );
        } else if( member == "map_furniture_id" ) {
            return here.furn( loc ) == furn_id( furn_type.evaluate( d ) );
        } else if( member == "map_field_id" ) {
            const field &fields_here = here.field_at( loc );
            return !!fields_here.find_field( field_type_id( furn_type.evaluate( d ) ) );
        } else {
            debugmsg( "Invalid map id: %s", member );
            return false;
        }
    };
}

conditional_t::func f_map_in_city( const JsonObject &jo, std::string_view member )
{
    var_info target = read_var_info( jo.get_member( member ) );
    return [target]( const_dialogue const & d ) {
        tripoint_abs_omt target_pos = project_to<coords::omt>( read_var_value( target, d ).tripoint() );

        // TODO: Remove this in favour of a separate condition for location z-level that can be used in conjunction with this map_in_city as needed
        if( target_pos.z() < -1 ) {
            return false;
        }

        overmapbuffer *omb = g ? g->runtime().overmaps() : nullptr;
        return omb != nullptr && omb->is_in_city( target_pos );
    };
}

conditional_t::func f_map_is_outside( const JsonObject &jo, std::string_view member )
{
    var_info loc_var = read_var_info( jo.get_member( member ) );
    return [loc_var]( const_dialogue const & d ) {
        map &here = g->runtime().current_map();
        tripoint_bub_ms loc = here.get_bub( read_var_value( loc_var, d ).tripoint() );
        if( here.inbounds( loc ) ) {
            return !here.is_outside( loc );
        }
        //TODO: Make work outside of reality bubble?
        return false;
    };
}


conditional_t::func f_is_on_terrain( const JsonObject &jo, std::string_view member,
                                     bool is_npc )
{
    const map &here = g->runtime().current_map();

    str_or_var terrain_type = get_str_or_var( jo.get_member( member ), member, true );
    return [terrain_type, is_npc, &here]( const_dialogue const & d ) {
        return here.ter( d.const_actor( is_npc )->pos_bub( here ) ) == ter_id( terrain_type.evaluate( d ) );
    };
}

conditional_t::func f_is_on_furniture( const JsonObject &jo, std::string_view member,
                                       bool is_npc )
{
    const map &here = g->runtime().current_map();

    str_or_var furn_type = get_str_or_var( jo.get_member( member ), member, true );
    return [furn_type, is_npc, &here]( const_dialogue const & d ) {
        return here.furn( d.const_actor( is_npc )->pos_bub( here ) ) == furn_id( furn_type.evaluate( d ) );
    };
}

conditional_t::func f_is_on_terrain_with_flag( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    const map &here = g->runtime().current_map();

    str_or_var terrain_type = get_str_or_var( jo.get_member( member ), member, true );
    return [terrain_type, is_npc, &here]( const_dialogue const & d ) {
        return here.ter( d.const_actor( is_npc )->pos_bub( here ) )->has_flag( terrain_type.evaluate( d ) );
    };
}

conditional_t::func f_is_on_furniture_with_flag( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    const map &here = g->runtime().current_map();

    str_or_var furn_type = get_str_or_var( jo.get_member( member ), member, true );
    return [furn_type, is_npc, &here]( const_dialogue const & d ) {
        return here.furn( d.const_actor( is_npc )->pos_bub( here ) )->has_flag( furn_type.evaluate( d ) );
    };
}

conditional_t::func f_is_in_field( const JsonObject &jo, std::string_view member,
                                   bool is_npc )
{
    const map &here = g->runtime().current_map();

    str_or_var field_type = get_str_or_var( jo.get_member( member ), member, true );
    return [field_type, is_npc, &here]( const_dialogue const & d ) {
        field_type_id ft = field_type_id( field_type.evaluate( d ) );
        for( const std::pair<const field_type_id, field_entry> &f : here.field_at( d.const_actor(
                    is_npc )->pos_bub( here ) ) ) {
            if( f.second.get_field_type() == ft ) {
                return true;
            }
        }
        return false;
    };
}


conditional_t::func f_can_see_location( const JsonObject &jo, std::string_view member,
                                        bool is_npc )
{
    var_info target = read_var_info( jo.get_member( member ) );
    return [is_npc, target]( const_dialogue const & d ) {
        tripoint_abs_ms const &target_pos = read_var_value( target, d ).tripoint();
        const_talker const *actor = d.const_actor( is_npc );
        const Creature *c = actor->get_const_creature();
        const map &here = ( c != nullptr && c->world() != nullptr &&
                            c->world()->active_map_context() != nullptr ) ? c->world()->current_map() :
                          g->runtime().current_map();
        return actor->can_see_location( here.get_bub( target_pos ) );
    };
}


conditional_t::func f_is_rotten()
{
    return []( const_dialogue const & d ) {
        item_location const *it = d.const_actor( true )->get_const_item();
        if( it ) {
            return ccb::domains::items::get_relative_rot( *(( *it )) ) > 1;
        } else {
            debugmsg( "beta talker must be Item" );
            return false;
        }
    };
}


} // namespace conditional_fun
