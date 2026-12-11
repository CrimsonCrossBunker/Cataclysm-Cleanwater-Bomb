#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "dialogue_internal.h"
#include "domains/game/world_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/map/clzones.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"

namespace ccb::internal::dialogue_split::talk_effect_fun
{

namespace
{

overmapbuffer *dialogue_overmaps( const dialogue &d )
{
    talker *actor = d.has_actor( false ) ? d.actor( false ) : nullptr;
    const Creature *actor_creature = actor ? actor->get_creature() : nullptr;
    ccb::sim::WorldRuntime *const rt =
        ( actor_creature != nullptr && actor_creature->world() != nullptr )
        ? actor_creature->world()
        : d.world();
    return rt ? rt->overmaps() : nullptr;
}

map &target_map( const dialogue &d, bool is_npc )
{
    talker *actor = d.has_actor( is_npc ) ? d.actor( is_npc ) : nullptr;
    const Creature *actor_creature = actor ? actor->get_creature() : nullptr;
    ccb::sim::WorldRuntime *const rt =
        ( actor_creature != nullptr && actor_creature->world() != nullptr )
        ? actor_creature->world()
        : d.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    return rt->current_map();
}

bool search_location_variable_target( map &here, const tripoint_abs_ms &abs_ms,
                                      const tripoint_abs_ms &talker_pos,
                                      const std::string &search_type_val,
                                      const std::string &cur_search_target,
                                      const int min_target_dist, const int max_target_dist,
                                      tripoint_abs_ms &target_pos )
{
    if( search_type_val == "monster" && !here.inbounds( abs_ms ) ) {
        here.spawn_monsters( true, true );
    }
    bool found = false;
    const tripoint_range<tripoint_bub_ms> points = here.points_in_radius( here.get_bub( abs_ms ),
            static_cast<size_t>( max_target_dist ), static_cast<size_t>( 0 ) );
    for( const tripoint_bub_ms &search_loc : points ) {
        if( rl_dist( here.get_bub( talker_pos ), search_loc ) <= min_target_dist ) {
            continue;
        }
        if( search_type_val == "terrain" ) {
            if( here.ter( search_loc ).id().c_str() == cur_search_target ) {
                target_pos = here.get_abs( search_loc );
                found = true;
                break;
            }
        } else if( search_type_val == "furniture" ) {
            const furn_str_id &fi = here.furn( search_loc ).id();
            if( fi.c_str() == cur_search_target || ( !fi.is_null() && cur_search_target.empty() ) ) {
                target_pos = here.get_abs( search_loc );
                found = true;
                break;
            }
        } else if( search_type_val == "field" ) {
            if( here.field_at( search_loc ).find_field( field_type_id( cur_search_target ) ) ||
                cur_search_target.empty() ) {
                target_pos = here.get_abs( search_loc );
                found = true;
                break;
            }
        } else if( search_type_val == "trap" ) {
            const trap &tr = here.tr_at( search_loc );
            if( tr.id.c_str() == cur_search_target || ( !tr.is_null() && cur_search_target.empty() ) ) {
                target_pos = here.get_abs( search_loc );
                found = true;
                break;
            }
        } else if( search_type_val == "monster" ) {
            ccb::sim::WorldRuntime *const rt = here.world();
            Creature *tmp_critter = ( rt != nullptr && rt->creatures() != nullptr )
                                    ? rt->creatures()->creature_at( here.get_abs( search_loc ) )
                                    : nullptr;
            if( const std::optional<mtype_id> mon_type =
                    tmp_critter ? tmp_critter->monster_type_id() : std::nullopt;
                mon_type && ( mon_type->c_str() == cur_search_target ||
                              cur_search_target.empty() ) ) {
                target_pos = here.get_abs( search_loc );
                found = true;
                if( rt != nullptr ) {
                    ccb::domains::game::despawn_nonlocal_monsters( *rt );
                }
                break;
            }
        } else if( search_type_val == "species" ) {
            ccb::sim::WorldRuntime *const rt = here.world();
            Creature *tmp_critter = ( rt != nullptr && rt->creatures() != nullptr )
                                    ? rt->creatures()->creature_at( here.get_abs( search_loc ) )
                                    : nullptr;
            const species_id species_target( cur_search_target );
            if( tmp_critter != nullptr && tmp_critter->is_monster_of_species( species_target ) ) {
                target_pos = here.get_abs( search_loc );
                found = true;
                if( rt != nullptr ) {
                    ccb::domains::game::despawn_nonlocal_monsters( *rt );
                }
                break;
            }
        } else if( search_type_val == "npc" ) {
            overmapbuffer *const omb = here.world() ? here.world()->overmaps() : nullptr;
            if( omb != nullptr ) {
                for( shared_ptr_fast<npc> &person :
                     omb->get_npcs_near( project_to<coords::sm>( abs_ms ), 1 ) ) {
                    if( person->pos_bub() == search_loc && ( person->myclass.c_str() == cur_search_target ||
                            cur_search_target.empty() ) ) {
                        target_pos = here.get_abs( search_loc );
                        found = true;
                        break;
                    }
                }
            }
        } else if( search_type_val == "zone" ) {
            if( here.world() != nullptr && here.world()->zones() != nullptr &&
                here.world()->zones()->get_zone_at( here.get_abs( search_loc ),
                                                    zone_type_id( cur_search_target ) ) ) {
                target_pos = here.get_abs( search_loc );
                found = true;
                break;
            }
        }
    }
    if( search_type_val == "monster" && here.world() != nullptr ) {
        ccb::domains::game::despawn_nonlocal_monsters( *here.world() );
    }
    return found;
}

} // namespace

talk_effect_fun_t::func f_location_variable( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc )
{
    dbl_or_var dov_min_radius = get_dbl_or_var( jo, "min_radius", false, 0 );
    dbl_or_var dov_max_radius = get_dbl_or_var( jo, "max_radius", false, 0 );
    dbl_or_var dov_z_adjust = get_dbl_or_var( jo, "z_adjust", false, 0 );
    dbl_or_var dov_x_adjust = get_dbl_or_var( jo, "x_adjust", false, 0 );
    dbl_or_var dov_y_adjust = get_dbl_or_var( jo, "y_adjust", false, 0 );
    const bool z_override = jo.get_bool( "z_override", false );
    const bool outdoor_only = jo.get_bool( "outdoor_only", false );
    const bool passable_only = jo.get_bool( "passable_only", false );
    std::optional<mission_target_params> target_params;
    if( jo.has_object( "target_params" ) ) {
        JsonObject target_obj = jo.get_object( "target_params" );
        target_params = mission_util::parse_mission_om_target( target_obj );
    }

    std::optional<str_or_var> search_target;
    std::optional<std::string> search_type;
    dbl_or_var dov_target_min_radius = get_dbl_or_var( jo, "target_min_radius", false, 0 );
    dbl_or_var dov_target_max_radius = get_dbl_or_var( jo, "target_max_radius", false, 0 );
    int target_types = 0;
    for( const char *key : { "terrain", "furniture", "field", "monster", "npc", "species", "trap", "zone" } ) {
        if( jo.has_member( key ) ) {
            target_types++;
            search_type = key;
        }
    }
    if( target_types == 1 ) {
        search_target = get_str_or_var( jo.get_member( search_type.value() ), search_type.value(), true );
    } else if( target_types > 1 ) {
        jo.throw_error( "Can only have one of terrain, furniture, field, monster, species, trap, zone, or npc." );
    }

    const var_info var = read_var_info( jo.get_object( member ) );
    const var_type type = var.type;
    const std::string var_name = var.name;
    const std::vector<effect_on_condition_id> true_eocs = load_eoc_vector( jo, "true_eocs", src );
    const std::vector<effect_on_condition_id> false_eocs = load_eoc_vector( jo, "false_eocs", src );

    return [dov_min_radius, dov_max_radius, var_name, outdoor_only, passable_only, target_params,
            is_npc, type, dov_x_adjust, dov_y_adjust, dov_z_adjust, z_override, true_eocs, false_eocs,
    search_target, search_type, dov_target_min_radius, dov_target_max_radius]( dialogue & d ) {
        talker *target = d.actor( is_npc );
        tripoint_abs_ms talker_pos = target->pos_abs();
        tripoint_abs_ms target_pos = talker_pos;
        if( target_params.has_value() ) {
            const tripoint_abs_omt omt_pos = mission_util::get_om_terrain_pos( target_params.value(), d );
            target_pos = tripoint_abs_ms( project_to<coords::ms>( omt_pos ).x(),
                                          project_to<coords::ms>( omt_pos ).y(),
                                          project_to<coords::ms>( omt_pos ).z() );
        }
        const tripoint_abs_ms abs_ms( target_pos );
        map *here_ptr = &target_map( d, is_npc );
        std::unique_ptr<map> distant_map = std::make_unique<map>();
        if( !here_ptr->inbounds( abs_ms ) ) {
            distant_map->bind_world( here_ptr->world() != nullptr ? here_ptr->world() : d.world() );
            distant_map->load( project_to<coords::sm>( abs_ms ), false );
            here_ptr = distant_map.get();
        }
        map &here = *here_ptr;
        if( search_target.has_value() ) {
            const bool found = search_location_variable_target(
                                   here, abs_ms, talker_pos, search_type.value(),
                                   search_target.value().evaluate( d ),
                                   dov_target_min_radius.evaluate( d ),
                                   dov_target_max_radius.evaluate( d ), target_pos );
            talker_pos = target_pos;
            if( !found ) {
                run_eoc_vector( false_eocs, d );
                return;
            }
        }

        const int max_radius = dov_max_radius.evaluate( d );
        if( max_radius > 0 ) {
            bool found = false;
            const int min_radius = dov_min_radius.evaluate( d );
            for( int attempts = 0; attempts < 25; attempts++ ) {
                target_pos = talker_pos + tripoint_rel_ms( ccb::sim::random::range( d.world(),  -max_radius,
                             max_radius ),
                             ccb::sim::random::range( d.world(),  -max_radius, max_radius ), 0 );
                if( ( !outdoor_only || here.is_outside( here.get_bub( target_pos ) ) ) &&
                    ( !passable_only || here.passable_through( here.get_bub( target_pos ) ) ) &&
                    rl_dist( target_pos, talker_pos ) >= min_radius ) {
                    found = true;
                    break;
                }
            }
            if( !found ) {
                run_eoc_vector( false_eocs, d );
                return;
            }
        }

        target_pos = target_pos + tripoint( dov_x_adjust.evaluate( d ), dov_y_adjust.evaluate( d ), 0 );
        if( z_override ) {
            target_pos = { target_pos.xy(), dov_z_adjust.evaluate( d ) };
        } else {
            target_pos = target_pos + tripoint( 0, 0, dov_z_adjust.evaluate( d ) );
        }
        write_var_value( type, var_name, &d, target_pos );
        run_eoc_vector( true_eocs, d );
    };
}

talk_effect_fun_t::func f_dimension_name( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    var_info var = read_var_info( jo.get_object( member ) );
    var_type type = var.type;
    std::string var_name = var.name;

    return [var_name, type]( dialogue & d ) {
        ccb::sim::WorldRuntime *const rt = d.world();
        cata_assert( rt != nullptr );
        write_var_value( type, var_name, &d,
                         ccb::domains::game::get_dimension_prefix( *rt ).str() );
    };
}

talk_effect_fun_t::func f_location_variable_adjust( const JsonObject &jo,
        std::string_view member, std::string_view )
{
    dbl_or_var dov_z_adjust = get_dbl_or_var( jo, "z_adjust", false, 0 );
    dbl_or_var dov_x_adjust = get_dbl_or_var( jo, "x_adjust", false, 0 );
    dbl_or_var dov_y_adjust = get_dbl_or_var( jo, "y_adjust", false, 0 );
    bool z_override = jo.get_bool( "z_override", false );
    bool overmap_tile = jo.get_bool( "overmap_tile", false );

    var_info input_var = read_var_info( jo.get_object( member ) );

    std::optional < var_info > output_var;
    optional( jo, false, "output_var", output_var );
    return [input_var, dov_x_adjust, dov_y_adjust, dov_z_adjust, z_override,
    output_var, overmap_tile ]( dialogue & d ) {
        tripoint_abs_ms target_pos = read_var_value( input_var, d ).tripoint();

        if( overmap_tile ) {
            target_pos = target_pos + tripoint( dov_x_adjust.evaluate( d ) * coords::map_squares_per(
                                                    coords::omt ), dov_y_adjust.evaluate( d ) * coords::map_squares_per( coords::omt ), 0 );
        } else {
            target_pos = target_pos + tripoint( dov_x_adjust.evaluate( d ), dov_y_adjust.evaluate( d ), 0 );
        }

        if( z_override ) {
            target_pos = { target_pos.xy(), dov_z_adjust.evaluate( d ) };
        } else {
            target_pos = target_pos + tripoint( 0, 0, dov_z_adjust.evaluate( d ) );
        }
        if( output_var.has_value() ) {
            write_var_value( output_var.value().type, output_var.value().name, &d, target_pos );
        } else {
            write_var_value( input_var.type, input_var.name,   &d, target_pos );
        }
    };
}

talk_effect_fun_t::func f_query_tile( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc )
{
    std::string type = jo.get_string( member );
    var_info target_var = read_var_info( jo.get_object( "target_var" ) );
    std::string message;
    if( jo.has_member( "message" ) ) {
        message = jo.get_string( "message" );
    }
    dbl_or_var range = get_dbl_or_var( jo, "range", false, 0 );
    bool z_level = jo.get_bool( "z_level", false );
    std::optional < var_info > center_var;
    optional( jo, false, "center_var", center_var );
    return [type, target_var, message, range, z_level, center_var, is_npc]( dialogue & d ) {
        map &here = target_map( d, is_npc );
        std::optional < tripoint_bub_ms > loc;
        Character *ch = d.actor( is_npc )->get_character();
        tripoint_bub_ms center;
        if( center_var.has_value() ) {
            tripoint_abs_ms abs_ms = read_var_value( *center_var, d ).tripoint();
            center = here.get_bub( abs_ms );
        } else {
            center = d.actor( is_npc )->pos_bub( here );
        }

        if( type != "line_of_sight" && range.evaluate( d ) != 0 ) {
            debugmsg( "Effect has range, but uses type \"%s\".  %s", type, d.get_callstack() );
        }


        ccb::sim::WorldRuntime *const rt =
            ( ch != nullptr && ch->world() != nullptr ) ? ch->world() : d.world();
        loc = prompt_query_tile(
                  rt,
                  ch != nullptr && rt != nullptr && rt->primary_avatar() != nullptr &&
                  ch == &rt->player(),
                  type, center, message, range.evaluate( d ), z_level );

        if( loc.has_value() ) {
            tripoint_abs_ms pos_global = here.get_abs( *loc );
            write_var_value( target_var.type, target_var.name, &d, pos_global );
        }
        return loc.has_value();
    };
}

talk_effect_fun_t::func f_query_omt( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc )
{
    std::optional < var_info > output_var;
    optional( jo, false, "output_var", output_var );

    var_info var = read_var_info( jo.get_object( member ) );

    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );

    translation_or_var message = get_translation_or_var( jo.get_member( "message" ), "message", true );
    dbl_or_var distance_limit = get_dbl_or_var( jo, "distance_limit", false, INT_MAX );
    dbl_or_var spread = get_dbl_or_var( jo, "spread", false, 1.0 );

    return [message, var, spread, distance_limit, target_var, is_npc]( dialogue & d ) {

        Character const *ch = d.const_actor( is_npc )->get_const_character();

        tripoint_abs_omt target_pos = d.actor( is_npc )->pos_abs_omt();
        if( target_var.has_value() ) {
            const tripoint_abs_ms abs_ms = read_var_value( *target_var, d ).tripoint();
            target_pos = project_to<coords::omt>( abs_ms );
        }
        const int distance = distance_limit.evaluate( d );
        ccb::sim::WorldRuntime *const rt =
            ( ch != nullptr && ch->world() != nullptr ) ? ch->world() : d.world();
        const std::optional<tripoint_abs_omt> pick = prompt_query_omt(
                rt,
                ch != nullptr && rt != nullptr && rt->primary_avatar() != nullptr &&
                ch == &rt->player(),
                message.evaluate( d ).translated(), target_pos, distance );
        if( pick.has_value() ) {
            tripoint_abs_ms abs_pos_ms = project_to<coords::ms>( *pick );
            abs_pos_ms.x() += rng_float( d.world(),  12 - spread.evaluate( d ), 12 + spread.evaluate( d ) );
            abs_pos_ms.y() += rng_float( d.world(),  12 - spread.evaluate( d ), 12 + spread.evaluate( d ) );
            write_var_value( var.type, var.name, &d, abs_pos_ms );
        }
    };
}

talk_effect_fun_t::func f_choose_adjacent_highlight( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc )
{
    var_info output_var = read_var_info( jo.get_object( member ) );

    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );

    translation_or_var message;
    optional( jo, false, "message", message );

    translation_or_var failure_message;
    optional( jo, false, "failure_message", failure_message );

    bool allow_vertical = jo.get_bool( "allow_vertical", false );
    bool allow_autoselect = jo.get_bool( "allow_autoselect", true );

    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );

    std::function < bool( const_dialogue const & ) > cond;
    read_condition( jo, "condition", cond, true );

    return [output_var, target_var, message, failure_message, allow_vertical, allow_autoselect, cond,
    false_eocs, is_npc]( dialogue & d ) {
        map &here = target_map( d, is_npc );
        tripoint_bub_ms target_pos;
        if( target_var.has_value() ) {
            tripoint_abs_ms abs_ms = read_var_value( *target_var, d ).tripoint();
            target_pos = here.get_bub( abs_ms );
        } else {
            target_pos = d.actor( is_npc )->pos_bub( here );
        }

        const std::function < bool( const tripoint_bub_ms & ) > f = [cond, &d, &here](
        const tripoint_bub_ms & pnt ) {
            write_var_value( var_type::context, "loc", &d, here.get_abs( pnt ) );
            return cond( d );
        };

        std::vector<tripoint_abs_ms> valid_abs;
        const int z_delta = allow_vertical ? 1 : 0;
        for( int dz = -z_delta; dz <= z_delta; ++dz ) {
            for( int dy = -1; dy <= 1; ++dy ) {
                for( int dx = -1; dx <= 1; ++dx ) {
                    const tripoint_bub_ms cand = target_pos + tripoint_rel_ms( dx, dy, dz );
                    if( here.inbounds( cand ) && f( cand ) ) {
                        valid_abs.push_back( here.get_abs( cand ) );
                    }
                }
            }
        }
        std::optional<tripoint_abs_ms> picked_abs;
        if( valid_abs.empty() ) {
            const std::string fail_msg = failure_message.evaluate( d ).translated();
            if( !fail_msg.empty() ) {
                ccb::sim::messages::push( here.world(),  m_info, "%s", fail_msg );
            }
        } else if( valid_abs.size() == 1 && allow_autoselect ) {
            picked_abs = valid_abs.front();
        } else {
            std::vector<ccb::protocol::ChoiceOption> options;
            options.reserve( valid_abs.size() );
            for( const tripoint_abs_ms &p_abs : valid_abs ) {
                const std::string coord_id = string_format( "%d,%d,%d", p_abs.x(), p_abs.y(), p_abs.z() );
                options.push_back( { coord_id, coord_id, true } );
            }
            const tripoint_abs_ms center_abs = here.get_abs( target_pos );
            ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::target_coord(
                                                 "dialogue::choose_adjacent",
                                                 message.evaluate( d ).translated(),
                                                 std::move( options ) );
            spec.suggested_target = ccb::protocol::world_coord{
                center_abs.x(), center_abs.y(), center_abs.z()
            };
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        here.world() != nullptr ? here.world() : d.world(), std::move( spec ) );
            if( ans && !ans->cancelled && ans->target_coord ) {
                picked_abs = tripoint_abs_ms(
                    ans->target_coord->x, ans->target_coord->y, ans->target_coord->z );
            }
        }

        if( picked_abs.has_value() ) {
            write_var_value( output_var.type, output_var.name, &d, *picked_abs );
        } else {
            run_eoc_vector( false_eocs, d );
        }
    };
}

talk_effect_fun_t::func f_mirror_coordinates( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    // remove it once we get proper coordinate operations in math
    var_info center_var;
    optional( jo, false, "center_var", center_var );
    var_info relative_var;
    optional( jo, false, "relative_var", relative_var );
    var_info output_var;
    optional( jo, false, member, output_var );
    return [center_var, relative_var, output_var]( dialogue & d ) {
        tripoint_abs_ms const center = read_var_value( center_var, d ).tripoint();
        tripoint_abs_ms const relative = read_var_value( relative_var, d ).tripoint();

        tripoint_abs_ms const mirrored( relative.raw().mirror_around( center.raw() ) );

        write_var_value( output_var.type, output_var.name, &d, mirrored );

    };
}

talk_effect_fun_t::func f_reveal_map( const JsonObject &jo, std::string_view member,
                                      std::string_view )
{
    var_info target_var = read_var_info( jo.get_object( member ) );
    dbl_or_var radius = get_dbl_or_var( jo, "radius", false, 0 );

    return [ radius, target_var ]( dialogue & d ) {
        tripoint_abs_omt omt = project_to < coords::omt > ( read_var_value( target_var, d ).tripoint() );
        if( overmapbuffer *const omb = dialogue_overmaps( d ) ) {
            omb->reveal( omt, radius.evaluate( d ) );
        }
    };
}

talk_effect_fun_t::func f_reveal_route( const JsonObject &jo, std::string_view member,
                                        std::string_view )
{
    var_info from = read_var_info( jo.get_object( member ) );
    var_info to = read_var_info( jo.get_object( "target_var" ) );
    dbl_or_var radius = get_dbl_or_var( jo, "radius", false, 0 );
    bool road_only = jo.get_bool( "road_only", false );

    return [ radius, from, to, road_only ]( dialogue & d ) {
        tripoint_abs_ms from_pos = read_var_value( from, d ).tripoint();
        tripoint_abs_omt omt_from = project_to < coords::omt > ( from_pos );
        tripoint_abs_ms to_pos = read_var_value( to, d ).tripoint();
        tripoint_abs_omt omt_to = project_to < coords::omt > ( to_pos );

        if( overmapbuffer *const omb = dialogue_overmaps( d ) ) {
            omb->reveal_route( omt_from, omt_to, radius.evaluate( d ), road_only );
        }
    };
}

talk_effect_fun_t::func f_closest_city( const JsonObject &jo, std::string_view member,
                                        std::string_view )
{
    var_info var = read_var_info( jo.get_object( member ) );
    var_type type = var.type;
    std::string var_name = var.name;
    bool known = jo.get_bool( "known", true );

    return [var, type, var_name, known]( dialogue & d ) {
        tripoint_abs_ms loc_ms = read_var_value( var, d ).tripoint();
        tripoint_abs_sm loc_sm = project_to < coords::sm > ( loc_ms );
        overmapbuffer *const omb = dialogue_overmaps( d );
        if( omb == nullptr ) {
            return;
        }

        if( known ) {
            city_reference city = omb->closest_known_city( loc_sm );
            if( city ) {
                tripoint_abs_omt city_center_omt = project_to < coords::omt > ( city.abs_sm_pos );
                write_var_value( type, var_name, &d, tripoint_abs_ms{ city_center_omt.raw() } );
                write_var_value( var_type::context, "city_name", &d, city.city->name );
                write_var_value( var_type::context, "city_size", &d, city.city->size );
            } else {
                return;
            }
        } else {
            city_reference city = omb->closest_city( loc_sm );
            if( city ) {
                tripoint_abs_omt city_center_omt = project_to < coords::omt > ( city.abs_sm_pos );
                write_var_value( type, var_name, &d, tripoint_abs_ms{ city_center_omt.raw() } );
                write_var_value( var_type::context, "city_name", &d, city.city->name );
                write_var_value( var_type::context, "city_size", &d, city.city->size );
            }
        }
    };
}

talk_effect_fun_t::func f_teleport( const JsonObject &jo, std::string_view member,
                                    std::string_view, bool is_npc )
{
    var_info target_var = read_var_info( jo.get_object( member ) );
    translation_or_var fail_message;
    optional( jo, false, "fail_message", fail_message );
    translation_or_var success_message;
    optional( jo, false, "success_message", success_message );

    bool force = jo.get_bool( "force", false );
    bool force_safe = jo.get_bool( "force_safe", false );

    return [is_npc, target_var, fail_message, success_message, force,
    force_safe]( dialogue const & d ) {
        tripoint_abs_ms target_pos = read_var_value( target_var, d ).tripoint();
        Creature *teleporter = d.actor( is_npc )->get_creature();
        if( teleporter ) {
            const tripoint_abs_ms old_pos = teleporter->pos_abs();
            if( teleport::teleport_to_point( *teleporter, target_map( d, is_npc ).get_bub( target_pos ), true,
                                             false,
                                             false, force, force_safe ) ) {
                if( Character *character = teleporter->as_character() ) {
                    translate_linked_items( *character, character->pos_abs() - old_pos );
                }
                teleporter->add_msg_if_player( success_message.evaluate( d ) );
            } else {
                teleporter->add_msg_if_player( fail_message.evaluate( d ) );
            }
        }
        item_location *it = d.actor( is_npc )->get_item();
        if( it && it->get_item() ) {
            item moved_item = *it->get_item();
            translate_linked_items( moved_item, target_pos - it->pos_abs() );
            map_add_item( target_map( d, is_npc ), moved_item, target_pos );
            ccb::sim::messages::push( d.world(),  success_message.evaluate( d ) );
            it->remove_item();
        }
        vehicle *veh = d.actor( is_npc )->get_vehicle();
        if( veh ) {
            const tripoint_abs_ms old_pos = veh->pos_abs();
            if( teleport::teleport_vehicle( *veh, target_pos, force ) ) {
                translate_vehicle_linked_items( *veh, veh->pos_abs() - old_pos );
                ccb::sim::messages::push( ( veh != nullptr ? veh->world() : nullptr ),
                                          success_message.evaluate( d ) );
            } else {
                ccb::sim::messages::push( ( veh != nullptr ? veh->world() : nullptr ),
                                          fail_message.evaluate( d ) );
            }
        }
        zone_data *zone = d.actor( is_npc )->get_zone();
        if( zone ) {
            zone_manager *const zm = d.world() != nullptr ? d.world()->zones() : nullptr;
            if( zm != nullptr && teleport::teleport_zone( *zone, target_pos, *zm ) ) {
                ccb::sim::messages::push( d.world(), success_message.evaluate( d ) );
            } else {
                ccb::sim::messages::push( d.world(), fail_message.evaluate( d ) );
            }
        }
    };
}

talk_effect_fun_t::func f_travel_to_dimension( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var dimension_prefix = get_str_or_var( jo.get_member( member ), member, true );
    translation_or_var fail_message;
    optional( jo, false, "fail_message", fail_message );
    translation_or_var success_message;
    optional( jo, false, "success_message", success_message );

    // accepts values "all"/"follower"/"enemy"
    str_or_var npc_travel_filter;
    optional( jo, false, "npc_travel_filter", npc_travel_filter, "all" );

    dbl_or_var npc_travel_radius;
    optional( jo, false, "npc_travel_radius", npc_travel_radius, 0 );

    dbl_or_var item_travel_radius;
    optional( jo, false, "item_travel_radius", item_travel_radius, -1 );

    str_or_var region_type_var;
    optional( jo, false, "region_type", region_type_var, "default" );

    bool take_vehicle = false;
    optional( jo, false, "take_vehicle", take_vehicle );

    std::optional < var_info > target_location;
    optional( jo, false, "target_location", target_location );


    return [fail_message, success_message, dimension_prefix, npc_travel_filter, target_location,
    npc_travel_radius, item_travel_radius, take_vehicle]( dialogue const & d ) {
        Creature *teleporter = d.actor( false )->get_creature();
        if( teleporter ) {
            ccb::sim::WorldRuntime *const rt =
                teleporter->world() != nullptr ? teleporter->world() : target_map( d, false ).world();
            cata_assert( rt != nullptr );
            dimension_id prefix( dimension_prefix.evaluate( d ) );
            if( prefix != ccb::domains::game::get_dimension_prefix( *rt ) && prefix.is_valid() ) {
                std::vector < npc * > travellers;
                std::string filter = npc_travel_filter.evaluate( d );
                int radius = npc_travel_radius.evaluate( d );
                if( radius > 0 && rt->creatures() != nullptr ) {
                    travellers = rt->creatures()->get_npcs_if( [teleporter, filter, radius]( const npc & guy ) {
                        int distance_to_player = rl_dist( guy.pos_abs(), teleporter->pos_abs() );
                        if( distance_to_player <= radius ) {
                            if( filter == "all" ) {
                                return true;
                            } else if( filter == "follower" ) {
                                return guy.is_following();
                            } else if( filter == "enemy" ) {
                                return guy.is_enemy();
                            } else {
                                return false;
                            }
                        } else {
                            return false;
                        }
                    } );
                }

                int item_radius = item_travel_radius.evaluate( d );
                std::vector < item_location > items;
                std::optional < tripoint_bub_ms > center;
                if( item_radius >= 0 ) {
                    map &here = target_map( d, false );
                    if( target_location ) {
                        center = here.get_bub( read_var_value( *target_location, d ).tripoint() );
                    } else {
                        center = here.get_bub( teleporter->pos_abs() );
                    }
                    for( const tripoint_bub_ms &pos : here.points_in_radius( *center, item_radius ) ) {
                        for( item &it : here.i_at( pos ) ) {
                            items.emplace_back( map_cursor( here, pos ), &it );
                        }
                    }
                }
                vehicle *veh = nullptr;
                if( take_vehicle ) {
                    const optional_vpart_position vp_here = target_map( d, false ).veh_at( teleporter->pos_bub() );
                    if( !vp_here ) {
                        teleporter->add_msg_if_player( fail_message.evaluate( d ) );
                        return;
                    }
                    veh = &vp_here->vehicle();
                }
                // returns False if fail
                if( ccb::domains::game::travel_to_dimension( *rt, prefix, travellers, items, center, veh ) ) {
                    teleporter->add_msg_if_player( success_message.evaluate( d ) );
                } else {
                    teleporter->add_msg_if_player( fail_message.evaluate( d ) );
                }
            } else {
                teleporter->add_msg_if_player( fail_message.evaluate( d ) );
            }
        }
    };
}

} // namespace ccb::internal::dialogue_split::talk_effect_fun
