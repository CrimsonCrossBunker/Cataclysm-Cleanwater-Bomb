#include "domains/systems/cata_assert.h"
#include "dialogue_internal.h"
#include "domains/character/player_session_state.h"
#include "domains/game/world_ops.h"
#include "domains/systems/calendar.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"

static const efftype_id effect_sleep( "sleep" );

namespace
{
ccb::sim::WorldRuntime *dialogue_runtime( const dialogue &d, bool is_npc )
{
    talker *actor = d.has_actor( is_npc ) ? d.actor( is_npc ) : nullptr;
    const Creature *actor_creature = actor ? actor->get_creature() : nullptr;
    if( actor_creature != nullptr && actor_creature->world() != nullptr ) {
        return actor_creature->world();
    }
    return d.world();
}

map *dialogue_bubble_map( const dialogue &d, bool is_npc, ccb::sim::WorldRuntime *rt = nullptr )
{
    talker *actor = d.has_actor( is_npc ) ? d.actor( is_npc ) : nullptr;
    const Creature *actor_creature = actor ? actor->get_creature() : nullptr;
    if( actor_creature != nullptr && actor_creature->world() != nullptr ) {
        return &actor_creature->bubble_map();
    }
    ccb::sim::WorldRuntime *resolved = rt != nullptr ? rt : d.world();
    return resolved != nullptr ? resolved->primary_map() : nullptr;
}

void invalidate_bubble_cache( const dialogue &d, ccb::sim::WorldRuntime *rt, int z )
{
    if( map *bubble = dialogue_bubble_map( d, false, rt ) ) {
        bubble->invalidate_map_cache( z );
    }
}

map &target_map( const dialogue &d, bool is_npc = false )
{
    ccb::sim::WorldRuntime *rt = dialogue_runtime( d, is_npc );
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    return rt->current_map();
}
} // namespace

namespace ccb::internal::dialogue_split::talk_effect_fun
{

talk_effect_fun_t::func f_transform_radius( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var transform = get_str_or_var( jo.get_member( "ter_furn_transform" ),
                                           "ter_furn_transform", true );
    dbl_or_var dov = get_dbl_or_var( jo, member );
    duration_or_var dov_time_in_future = get_duration_or_var( jo, "time_in_future", false,
        0_seconds );
    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );
    str_or_var key;
    optional( jo, false, "key", key );

    return [dov, transform, target_var, dov_time_in_future, key, is_npc]( dialogue & d ) {
        tripoint_abs_ms target_pos = d.actor( is_npc )->pos_abs();
        if( target_var.has_value() ) {
            target_pos = read_var_value( *target_var, d ).tripoint();
        } else {
            target_pos = d.actor( is_npc )->pos_abs();
        }

        int radius = dov.evaluate( d );
        time_duration future = dov_time_in_future.evaluate( d );
        if( future > 0_seconds ) {
            ccb::sim::WorldRuntime *rt = d.world();
            cata_assert( rt != nullptr && rt->timed_events() != nullptr );
            rt->timed_events()->add(
                timed_event_type::TRANSFORM_RADIUS,
                calendar::now( rt ) + future + 1_seconds,
                //Timed events happen before the player turn and eocs are during so we add a second here to sync them up using the same variable
                -1, target_pos, radius, transform.evaluate( d ), key.evaluate( d ) );
        } else {
            ccb::sim::WorldRuntime *rt = dialogue_runtime( d, is_npc );
            map *primary = dialogue_bubble_map( d, is_npc, rt );
            // Use the main map when possible to reduce performance overhead.
            if( primary != nullptr && primary->inbounds( target_pos - point{ radius, radius} ) &&
                primary->inbounds( target_pos + point{ radius, radius} ) ) {
                primary->transform_radius( ter_furn_transform_id( transform.evaluate( d ) ), radius, target_pos );
            } else {
                map tm;
                tm.bind_world( rt );
                tm.load( project_to < coords::sm > ( target_pos - point{ radius, radius} ), false );
                tm.transform_radius( ter_furn_transform_id( transform.evaluate( d ) ), radius, target_pos );
            }

        }
    };
}

talk_effect_fun_t::func f_explosion( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc )
{
    dbl_or_var dov_power;
    dbl_or_var dov_distance_factor;
    dbl_or_var dov_max_noise;
    bool fire;
    dbl_or_var dov_shrapnel_casing_mass = dbl_or_var( 0 );
    dbl_or_var dov_shrapnel_fragment_mass = dbl_or_var( 0.005f );
    dbl_or_var dov_shrapnel_recovery = dbl_or_var( 0 );
    str_or_var dov_shrapnel_drop = str_or_var( "null" );

    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );

    JsonObject jo_explosion = jo.get_object( member );
    dov_power = get_dbl_or_var( jo_explosion, "power", false, 0 );
    dov_distance_factor = get_dbl_or_var( jo_explosion, "distance_factor", false, 0.75f );
    dov_max_noise = get_dbl_or_var( jo_explosion, "max_noise", false, 90000000 );
    fire = jo_explosion.get_bool( "fire", false );
    if( jo_explosion.has_int( "shrapnel" ) ) {
        mandatory( jo_explosion, false, "casing_mass", dov_shrapnel_casing_mass );
    } else if( jo_explosion.has_object( "shrapnel" ) ) {
        JsonObject jo_shr = jo_explosion.get_object( "shrapnel" );
        mandatory( jo_shr, false, "casing_mass", dov_shrapnel_casing_mass );
        optional( jo_shr, false, "fragment_mass", dov_shrapnel_fragment_mass, 0.08 );
        optional( jo_shr, false, "recovery", dov_shrapnel_recovery, 0 );
        optional( jo_shr, false, "drop", dov_shrapnel_drop, "null" );
    }

    bool emp_blast = jo.get_bool( "emp_blast", false );
    bool scrambler_blast = jo.get_bool( "scrambler_blast", false );
    bool flashbang = jo.get_bool( "flashbang", false );
    bool flashbang_avatar_is_immune = jo.get_bool( "flashbang_avatar_is_immune", false );
    dbl_or_var flashbang_radius = get_dbl_or_var( jo, "flashbang_radius", false, 8 );

    return [target_var, dov_power, dov_distance_factor, dov_max_noise, fire, dov_shrapnel_casing_mass,
            dov_shrapnel_fragment_mass, dov_shrapnel_recovery, dov_shrapnel_drop, emp_blast, scrambler_blast,
    flashbang, flashbang_avatar_is_immune, flashbang_radius, is_npc]( dialogue const & d ) {
        map &here = target_map( d, is_npc );
        tripoint_bub_ms target_pos;
        if( target_var.has_value() ) {
            tripoint_abs_ms abs_ms = read_var_value( *target_var, d ).tripoint();
            target_pos = here.get_bub( abs_ms );
        } else {
            target_pos = d.actor( is_npc )->pos_bub( here );
        }
        Creature &guy = *d.actor( is_npc )->get_creature();

        explosion_data expl_data;
        expl_data.power = dov_power.evaluate( d );
        expl_data.distance_factor = dov_distance_factor.evaluate( d );
        expl_data.max_noise = dov_max_noise.evaluate( d );
        expl_data.fire = fire;
        expl_data.shrapnel.casing_mass = dov_shrapnel_casing_mass.evaluate( d );
        expl_data.shrapnel.fragment_mass = dov_shrapnel_fragment_mass.evaluate( d );
        expl_data.shrapnel.recovery = dov_shrapnel_recovery.evaluate( d );
        expl_data.shrapnel.drop = itype_id( dov_shrapnel_drop.evaluate( d ) );

        explosion_handler::explosion( &guy, &here, target_pos, expl_data );

        ccb::sim::WorldRuntime *const expl_rt =
            d.world() != nullptr ? d.world() : ( guy.world() != nullptr ? guy.world() : here.world() );
        cata_assert( expl_rt != nullptr );
        ccb::sim::WorldRuntime &rt = *expl_rt;
        if( emp_blast ) {
            explosion_handler::emp_blast( rt, target_pos );
        }
        if( scrambler_blast ) {
            explosion_handler::scrambler_blast( rt, target_pos );
        }
        if( flashbang ) {
            explosion_handler::flashbang( rt, target_pos,
                                          flashbang_avatar_is_immune && rt.primary_avatar() != nullptr
                                          ? &rt.player() : nullptr,
                                          flashbang_radius.evaluate( d ) );
        }
    };
}

talk_effect_fun_t::func f_transform_line( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var transform = get_str_or_var( jo.get_member( member ), member, true );
    var_info first = read_var_info( jo.get_object( "first" ) );
    var_info second = read_var_info( jo.get_object( "second" ) );

    return [transform, first, second]( dialogue const & d ) {
        tripoint_abs_ms const t_first = read_var_value( first, d ).tripoint();
        tripoint_abs_ms const t_second = read_var_value( second, d ).tripoint();
        tripoint_abs_ms const orig = coord_min( t_first, t_second );
        ccb::sim::WorldRuntime *rt = dialogue_runtime( d, false );
        map tm;
        tm.bind_world( rt );
        tm.load( project_to < coords::sm > ( orig ), false );
        tm.transform_line( ter_furn_transform_id( transform.evaluate( d ) ), t_first, t_second );
    };
}

talk_effect_fun_t::func f_place_override( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    translation_or_var new_place = get_translation_or_var( jo.get_member( member ), member );
    duration_or_var dov_length = get_duration_or_var( jo, "length", true );
    str_or_var key;
    optional( jo, false, "key", key );

    return [new_place, dov_length, key]( dialogue & d ) {
        ccb::sim::WorldRuntime *rt = d.world();
        cata_assert( rt != nullptr && rt->timed_events() != nullptr );
        rt->timed_events()->add(
            timed_event_type::OVERRIDE_PLACE,
            timed_event_due_time( calendar::now( rt ), dov_length.evaluate( d ), 1_seconds ),
            //Timed events happen before the player turn and eocs are during so we add a second here to sync them up using the same variable
            -1, tripoint_abs_ms::zero, -1, new_place.evaluate( d ).translated(), key.evaluate( d ) );
    };
}

talk_effect_fun_t::func f_clear_dimension( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var target_dimension = get_str_or_var( jo.get_member( member ), member, true );

    return [target_dimension]( dialogue const & d ) {
        const std::string target_dimension_id = target_dimension.evaluate(
                d );
        const std::vector < cata_path > dimensions_query = get_directories_with( target_dimension_id,
            PATH_INFO::dimensions_save_path( d.world() ) );
        if( dimensions_query.size() == 1 ) {
            // Sky Island clears the destination before travel_to_dimension.
            // Capture the previous complete save before deleting its maps.
            ccb::sim::WorldRuntime *const rt = d.world();
            cata_assert( rt != nullptr );
            ccb::domains::game::ensure_dimension_rollback_snapshot( *rt );
            std::filesystem::remove_all( ( PATH_INFO::dimensions_save_path( rt ) /
                                           target_dimension_id ).get_unrelative_path() );
        }
    };
}

talk_effect_fun_t::func f_mapgen_update( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    mission_target_params target_params = mission_util::parse_mission_om_target( jo );
    std::vector < str_or_var > update_ids;
    duration_or_var dov_time_in_future = get_duration_or_var( jo, "time_in_future", false,
        0_seconds );
    if( jo.has_string( member ) ) {
        update_ids.emplace_back( get_str_or_var( jo.get_member( member ), member ) );
    } else if( jo.has_array( member ) ) {
        for( JsonValue jv : jo.get_array( member ) ) {
            update_ids.emplace_back( get_str_or_var( jv, member ) );
        }
    }
    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );
    str_or_var key;
    optional( jo, false, "key", key );

    return apply_dialogue_map_update( std::move( target_params ), std::move( update_ids ),
                                      std::move( target_var ), std::move( dov_time_in_future ), std::move( key ) );
}

talk_effect_fun_t::func f_alter_timed_events( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var key = get_str_or_var( jo.get_member( member ), member, true );
    duration_or_var time_in_future = get_duration_or_var( jo, "time_in_future", false,
        0_seconds );
    return [key, time_in_future]( dialogue & d ) {
        ccb::sim::WorldRuntime *const rt = d.world();
        cata_assert( rt != nullptr && rt->timed_events() != nullptr );
        rt->timed_events()->set_all( key.evaluate( d ), time_in_future.evaluate( d ) );
    };
}

talk_effect_fun_t::func f_revert_location( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    duration_or_var dov_time_in_future = get_duration_or_var( jo, "time_in_future", true );
    str_or_var key;
    optional( jo, false, "key", key );

    var_info target_var = read_var_info( jo.get_object( member ) );
    return[target_var, dov_time_in_future, key]( dialogue & d ) {
        const tripoint_abs_ms abs_ms = read_var_value( target_var, d ).tripoint();
        tripoint_abs_omt omt_pos = project_to < coords::omt > ( abs_ms );
        ccb::sim::WorldRuntime *rt = d.world();
        cata_assert( rt != nullptr && rt->submaps() != nullptr && rt->timed_events() != nullptr );
        time_point tif = timed_event_due_time( calendar::now( rt ), dov_time_in_future.evaluate( d ),
                                               1_seconds );
        // Timed events happen before the player turn and eocs are during so we add a second here to sync them up using the same variable
        // maptile is 4 submaps so queue up 4 submap reverts
        const tripoint_abs_sm revert_sm_base = project_to < coords::sm > ( omt_pos );
        mapbuffer &submaps = *rt->submaps();
        if( !submaps.submap_exists( revert_sm_base ) ) {
            tinymap tm( rt );
            // This creates the submaps if they didn't already exist.
            // Note that all four submaps are loaded/created by this
            // call, so the submap lookup can fail at most once.
            tm.load( omt_pos, true );
        }
        for( int x = 0; x < 2; x++ ) {
            for( int y = 0; y < 2; y++ ) {
                const tripoint_abs_sm revert_sm = revert_sm_base + point( x, y );
                submap *sm = submaps.lookup_submap( revert_sm );
                rt->timed_events()->add(
                    timed_event_type::REVERT_SUBMAP, tif, -1,
                    project_to < coords::ms > ( revert_sm ), 0, "",
                    sm->get_revert_submap(), key.evaluate( d ) );
            }
        }

        invalidate_bubble_cache( d, rt, omt_pos.z() );
    };
}

talk_effect_fun_t::func f_copy_location( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    duration_or_var dov_time_in_future = get_duration_or_var( jo, "time_in_future", true );
    str_or_var key;
    optional( jo, false, "key", key );

    var_info new_loc = read_var_info( jo.get_object( "new_loc" ) );
    var_info target_var = read_var_info( jo.get_object( member ) );
    return[target_var, new_loc, dov_time_in_future, key]( dialogue & d ) {
        const tripoint_abs_ms abs_ms = read_var_value( target_var, d ).tripoint();
        const tripoint_abs_ms abs_ms_new = read_var_value( new_loc, d ).tripoint();
        tripoint_abs_omt omt_pos = project_to < coords::omt > ( abs_ms );
        tripoint_abs_omt omt_pos_new = project_to < coords::omt > ( abs_ms_new );

        ccb::sim::WorldRuntime *rt = d.world();
        cata_assert( rt != nullptr && rt->submaps() != nullptr && rt->timed_events() != nullptr &&
                     rt->primary_avatar() != nullptr );
        const time_point tif = timed_event_due_time(
                                   calendar::now( rt ), dov_time_in_future.evaluate( d ), 1_seconds );
        // Timed events happen before the player turn and eocs are during so we add a second here to sync them up using the same variable
        // maptile is 4 submaps so queue up 4 submap reverts
        const tripoint_abs_sm revert_sm_base = project_to < coords::sm > ( omt_pos );
        const tripoint_abs_sm new_sm_base = project_to < coords::sm > ( omt_pos_new );
        const tripoint_rel_ms copy_offset = project_to < coords::ms > ( omt_pos_new ) -
                                            project_to < coords::ms > ( omt_pos );
        mapbuffer &submaps = *rt->submaps();
        if( !submaps.submap_exists( new_sm_base ) ) {
            tinymap tm( rt );
            // This creates the submaps if they didn't already exist.
            // Note that all four submaps are loaded/created by this
            // call, so the submap lookup can fail at most once.
            tm.load( omt_pos_new, true );
        }
        for( int x = 0; x < 2; x++ ) {
            for( int y = 0; y < 2; y++ ) {
                const tripoint_abs_sm new_sm = new_sm_base + point( x, y );

                const tripoint_abs_sm revert_sm = revert_sm_base + point( x, y );
                submap *sm = submaps.lookup_submap( revert_sm );
                submap copied_submap = sm->get_revert_submap();
                translate_submap_linked_items( copied_submap, copy_offset );
                rt->timed_events()->add(
                    timed_event_type::REVERT_SUBMAP, tif, -1,
                    project_to < coords::ms > ( new_sm ), 0, "",
                    std::move( copied_submap ), key.evaluate( d ) );
            }
        }
        // We need to copy the translocator to target omt pos if it exists
        Character &player_character = rt->u();
        ccb::domains::character::translocators( player_character ).copy_translocator( omt_pos, omt_pos_new );
        invalidate_bubble_cache( d, rt, omt_pos_new.z() );
    };
}

talk_effect_fun_t::func f_sound_effect( const JsonObject &jo, std::string_view member,
                                        std::string_view )
{
    str_or_var variant = get_str_or_var( jo.get_member( member ), member, true );
    str_or_var id = get_str_or_var( jo.get_member( "id" ), "id", true );
    const bool outdoor_event = jo.get_bool( "outdoor_event", false );
    dbl_or_var volume;
    optional( jo, false, "volume", volume, -1 );

    return [variant, id, outdoor_event, volume]( dialogue & d ) {
        map &here = target_map( d );
        int local_volume = volume.evaluate( d );
        ccb::sim::WorldRuntime *const rt = here.world() != nullptr ? here.world() : d.world();
        Character *target = ( rt != nullptr && rt->primary_avatar() != nullptr )
                            ? &rt->player()
                            : nullptr; //Only the player can hear sound effects.
        if( target && !target->has_effect( effect_sleep ) && !target->is_deaf() ) {
            if( !outdoor_event || here.get_abs_sub().z() >= 0 ) {
                if( local_volume == -1 ) {
                    local_volume = 80;
                }
                sfx::play_variant_sound( rt, id.evaluate( d ), variant.evaluate( d ), local_volume,
                                         random_direction( rt ) );
            } else if( ccb::sim::random::chance( d.world(),  std::max( roll_remainder( d.world(),
                                                 2.0f * here.get_abs_sub().z() /
                                                 target->hearing_ability() ), 1 ) ) ) {
                if( local_volume == -1 ) {
                    local_volume = 80 * target->hearing_ability();
                }
                sfx::play_variant_sound( rt, id.evaluate( d ), variant.evaluate( d ), local_volume,
                                         random_direction( rt ) );
            }
        }
    };
}

talk_effect_fun_t::func f_signal_hordes( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    var_info var = read_var_info( jo.get_object( member ) );
    dbl_or_var signal_power = get_dbl_or_var( jo, "signal_power", true, 0 );
    return [var, signal_power]( dialogue & d ) {
        tripoint_abs_ms loc_ms = read_var_value( var, d ).tripoint();
        tripoint_abs_sm loc_sm = project_to < coords::sm > ( loc_ms );

        ccb::sim::WorldRuntime *rt = dialogue_runtime( d, false );
        if( rt && rt->overmaps() ) {
            rt->overmaps()->signal_hordes( loc_sm, signal_power.evaluate( d ) );
        }
    };
}

talk_effect_fun_t::func f_lightning()
{
    return []( dialogue const & d ) {
        const ccb::sim::WorldRuntime *const rt = d.world();
        cata_assert( rt != nullptr && rt->primary_avatar() != nullptr && rt->weather() != nullptr );
        if( rt->player().posz() >= 0 ) {
            rt->weather()->lightning_active = true;
        }
    };
}

talk_effect_fun_t::func f_next_weather()
{
    return []( dialogue const & d ) {
        ccb::sim::WorldRuntime *rt = d.world();
        cata_assert( rt != nullptr && rt->weather() != nullptr );
        rt->weather()->set_nextweather( calendar::now( rt ) );
    };
}

talk_effect_fun_t::func f_make_sound( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc )
{
    dbl_or_var volume = get_dbl_or_var( jo, "volume", true );
    bool ambient = jo.get_bool( "ambient", false );
    bool snippet = jo.get_bool( "snippet", false );
    bool same_snippet = jo.get_bool( "same_snippet", false );
    str_or_var snip_id;
    translation_or_var message;
    if( snippet ) {
        mandatory( jo, false, member, snip_id );
    } else {
        mandatory( jo, false, member, message );
    }
    sounds::sound_t type = sounds::sound_t::background;
    std::string type_string = jo.get_string( "type", "background" );
    if( type_string == "background" ) {
        type = sounds::sound_t::background;
    } else if( type_string == "weather" ) {
        type = sounds::sound_t::weather;
    } else if( type_string == "music" ) {
        type = sounds::sound_t::music;
    } else if( type_string == "movement" ) {
        type = sounds::sound_t::movement;
    } else if( type_string == "speech" ) {
        type = sounds::sound_t::speech;
    } else if( type_string == "electronic_speech" ) {
        type = sounds::sound_t::electronic_speech;
    } else if( type_string == "activity" ) {
        type = sounds::sound_t::activity;
    } else if( type_string == "destructive_activity" ) {
        type = sounds::sound_t::destructive_activity;
    } else if( type_string == "alarm" ) {
        type = sounds::sound_t::alarm;
    } else if( type_string == "combat" ) {
        type = sounds::sound_t::combat;
    } else if( type_string == "alert" ) {
        type = sounds::sound_t::alert;
    } else if( type_string == "order" ) {
        type = sounds::sound_t::order;
    } else {
        jo.throw_error( "Invalid message type." );
    }
    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );

    return [is_npc, snip_id, message, volume, ambient, type, target_var, snippet,
    same_snippet]( dialogue & d ) {
        tripoint_abs_ms target_pos;
        if( target_var ) {
            target_pos = read_var_value( *target_var, d ).tripoint();
        } else {
            target_pos = d.actor( is_npc )->pos_abs();
        }
        std::string translated_message;
        if( snippet ) {
            if( same_snippet ) {
                talker *target = d.actor( !is_npc );
                std::string sid = target->get_value( snip_id.evaluate( d ) + "_snippet_id" ).to_string();
                if( sid.empty() ) {
                    sid = SNIPPET.random_id_from_category( snip_id.evaluate( d ), d.world() ).c_str();
                    target->set_value( snip_id.evaluate( d ) + "_snippet_id", sid );
                }
                translated_message = SNIPPET.expand( SNIPPET.get_snippet_by_id( snippet_id( sid ) ).value_or(
                        translation() ).translated(), d.world() );
            } else {
                translated_message = SNIPPET.expand( SNIPPET.random_from_category( snip_id.evaluate( d ),
                                                     d.world() ).value_or(
                                                             translation() ).translated(), d.world() );
            }
        } else {
            translated_message = message.evaluate( d ).translated();
        }
        const map *bubble_map = dialogue_bubble_map( d, is_npc );
        if( bubble_map != nullptr ) {
            const ccb::sim::WorldRuntime *const rt =
                bubble_map->world() != nullptr ? bubble_map->world() : dialogue_runtime( d, is_npc );
            sounds::sound( rt, bubble_map->get_bub( target_pos ), volume.evaluate( d ), type,
                           translated_message,
                           ambient );
        }
    };
}

talk_effect_fun_t::func f_custom_light_level( const JsonObject &jo,
        std::string_view member, std::string_view )
{
    dbl_or_var dov = get_dbl_or_var( jo, member, true );
    duration_or_var dov_length = get_duration_or_var( jo, "length", false, 0_seconds );
    str_or_var key;
    optional( jo, false, "key", key );

    return [dov_length, dov, key]( dialogue & d ) {
        ccb::sim::WorldRuntime *rt = d.world();
        cata_assert( rt != nullptr && rt->timed_events() != nullptr );
        rt->timed_events()->add(
            timed_event_type::CUSTOM_LIGHT_LEVEL,
            calendar::now( rt ) + dov_length.evaluate( d ) +
            1_seconds/*We add a second here because this will get ticked on the turn its applied before it has an effect*/,
            -1, dov.evaluate( d ), key.evaluate( d ) );
    };
}

talk_effect_fun_t::func f_set_trap( const JsonObject &jo, std::string_view member,
                                    std::string_view )
{
    str_or_var trap = get_str_or_var( jo.get_member( member ), member, true );
    var_info location;
    mandatory( jo, false, "location", location );

    dbl_or_var dov_radius = get_dbl_or_var( jo, "radius", false, 1 );
    const bool square = jo.get_bool( "square", false );

    return [trap, dov_radius, location, square]( dialogue const & d ) {

        map &here = target_map( d );
        const tripoint_abs_ms loc = read_var_value( location, d ).tripoint();
        const int radius =  dov_radius.evaluate( d );
        const trap_id tr = trap_id( trap.evaluate( d ) );
        tripoint_range < tripoint_bub_ms > points( tripoint_bub_ms::zero, tripoint_bub_ms::zero );

        if( square ) {
            points = points_in_radius( here.get_bub( loc ), radius );
        } else {
            points = points_in_radius_circ( here.get_bub( loc ), radius );
        }

        for( const tripoint_bub_ms &dest : points ) {
            here.trap_set( dest, tr );
        }
    };
}

talk_effect_fun_t::func f_set_terrain( const JsonObject &jo, std::string_view member,
                                       std::string_view )
{
    str_or_var ter = get_str_or_var( jo.get_member( member ), member, true );
    var_info location;
    mandatory( jo, false, "location", location );
    dbl_or_var dov_radius = get_dbl_or_var( jo, "radius", false, 1 );
    bool avoid_creatures = jo.get_bool( "avoid_creatures", false );
    const bool square = jo.get_bool( "square", false );

    return [ter, dov_radius, avoid_creatures, location, square]( dialogue const & d ) {

        map &here = target_map( d );
        const tripoint_abs_ms loc = read_var_value( location, d ).tripoint();
        const int radius =  dov_radius.evaluate( d );
        const ter_id t = ter_id( ter.evaluate( d ) );

        tripoint_range < tripoint_bub_ms > points( tripoint_bub_ms::zero, tripoint_bub_ms::zero );

        if( square ) {
            points = points_in_radius( here.get_bub( loc ), radius );
        } else {
            points = points_in_radius_circ( here.get_bub( loc ), radius );
        }

        for( const tripoint_bub_ms &dest : points ) {
            here.ter_set( dest, t, avoid_creatures );
        }
    };
}

talk_effect_fun_t::func f_set_furniture( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var furn = get_str_or_var( jo.get_member( member ), member, true );
    var_info location;
    mandatory( jo, false, "location", location );
    dbl_or_var dov_radius = get_dbl_or_var( jo, "radius", false, 1 );
    bool avoid_creatures = jo.get_bool( "avoid_creatures", false );
    const bool square = jo.get_bool( "square", false );

    return [furn, dov_radius, avoid_creatures, location, square]( dialogue const & d ) {

        map &here = target_map( d );
        const tripoint_abs_ms loc = read_var_value( location, d ).tripoint();
        const int radius =  dov_radius.evaluate( d );
        const furn_id f = furn_id( furn.evaluate( d ) );

        tripoint_range < tripoint_bub_ms > points( tripoint_bub_ms::zero, tripoint_bub_ms::zero );

        if( square ) {
            points = points_in_radius( here.get_bub( loc ), radius );
        } else {
            points = points_in_radius_circ( here.get_bub( loc ), radius );
        }

        for( const tripoint_bub_ms &dest : points ) {
            here.furn_set( dest, f, false, avoid_creatures );
        }
    };
}

talk_effect_fun_t::func f_field( const JsonObject &jo, std::string_view member,
                                 std::string_view, bool is_npc )
{
    str_or_var new_field = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var dov_intensity = get_dbl_or_var( jo, "intensity", false, 1 );
    duration_or_var dov_age = get_duration_or_var( jo, "age", false, 1_turns );
    dbl_or_var dov_radius = get_dbl_or_var( jo, "radius", false, 1 );

    const bool outdoor_only = jo.get_bool( "outdoor_only", false );
    const bool indoor_only = jo.get_bool( "indoor_only", false );
    const bool hit_player = jo.get_bool( "hit_player", true );
    const bool square = jo.get_bool( "square", false );

    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );

    return [new_field, dov_intensity, dov_age, dov_radius, outdoor_only,
    hit_player, square, target_var, is_npc, indoor_only]( dialogue & d ) {
        map &here = target_map( d, is_npc );
        const int radius = dov_radius.evaluate( d );
        const field_type_str_id field = field_type_str_id( new_field.evaluate( d ) );
        tripoint_abs_ms target_pos = d.actor( is_npc )->pos_abs();
        if( target_var.has_value() ) {
            target_pos = read_var_value( *target_var, d ).tripoint();
        }

        tripoint_range < tripoint_bub_ms > points( tripoint_bub_ms::zero, tripoint_bub_ms::zero );
        if( square ) {
            points = points_in_radius( here.get_bub( target_pos ), radius );
        } else {
            points = points_in_radius_circ( here.get_bub( target_pos ), radius );
        }

        for( const tripoint_bub_ms &dest : points ) {
            if( ( !outdoor_only || here.is_outside( dest ) ) &&
                ( !indoor_only || !here.is_outside( dest ) ) ) {
                here.add_field( dest, field, dov_intensity.evaluate( d ), dov_age.evaluate( d ), hit_player );
            }
        }
    };
}

talk_effect_fun_t::func f_emit( const JsonObject &jo, std::string_view member,
                                std::string_view, bool is_npc )
{
    str_or_var emit = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var chance_mult = get_dbl_or_var( jo, "chance_mult", false, 1 );

    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );
    return [emit, target_var, chance_mult, is_npc ]( dialogue & d ) {
        map &here = target_map( d, is_npc );

        tripoint_abs_ms target_pos = d.actor( is_npc )->pos_abs();
        if( target_var.has_value() ) {
            target_pos = read_var_value( *target_var, d ).tripoint();
        }
        tripoint_bub_ms target = here.get_bub( target_pos );
        here.emit_field( target, emit_id( emit.evaluate( d ) ), chance_mult.evaluate( d ) );
    };
}

} // namespace ccb::internal::dialogue_split::talk_effect_fun
