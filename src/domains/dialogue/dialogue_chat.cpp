#include "cata_assert.h"
#include "creature_tracker.h"
#include "dialogue_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "sim/world/world_runtime.h"
#include "game.h"
#include "messages.h"

static const efftype_id effect_asked_to_train( "asked_to_train" );
static const efftype_id effect_riding( "riding" );
static const itype_id itype_animal( "animal" );
static const trait_id trait_PROF_FOODP( "PROF_FOODP" );
static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );

static void npc_batch_override_toggle(
    const std::vector < npc * > &npc_list, ally_rule rule, bool state )
{
    for( npc *p : npc_list ) {
        p->rules.toggle_specific_override_state( rule, state );
    }
}

static void tell_veh_stop_following( ccb::sim::WorldRuntime &world )
{
    cata_assert( world.primary_avatar() != nullptr && world.active_map_context() != nullptr );
    Character &player_character = world.player();
    for( wrapped_vehicle &veh : world.current_map().get_vehicles() ) {
        vehicle *v = veh.v;
        if( ccb::domains::vehicles::fuel::has_engine_type( *(v),  itype_animal, false ) && v->is_owned_by( player_character ) ) {
            v->is_following = false;
            v->engine_on = false;
        }
    }
}

static void assign_veh_to_follow( ccb::sim::WorldRuntime &world )
{
    cata_assert( world.primary_avatar() != nullptr && world.active_map_context() != nullptr );
    Character &player_character = world.player();
    map &here = world.current_map();

    for( wrapped_vehicle &veh : here.get_vehicles() ) {
        vehicle *v = veh.v;
        if( ccb::domains::vehicles::fuel::has_engine_type( *(v),  itype_animal, false ) && v->is_owned_by( player_character ) ) {
            ccb::domains::vehicles::autopilot::activate_animal_follow( *(v),  here, player_character );
        }
    }
}

static void tell_magic_veh_to_follow( ccb::sim::WorldRuntime &world )
{
    cata_assert( world.primary_avatar() != nullptr && world.active_map_context() != nullptr );
    Character &player_character = world.player();
    for( wrapped_vehicle &veh : world.current_map().get_vehicles() ) {
        vehicle *v = veh.v;
        if( v->magic ) {
            for( const vpart_reference &vp : v->get_all_parts() ) {
                const vpart_info &vpi = vp.info();
                if( vpi.has_flag( "MAGIC_FOLLOW" ) && v->is_owned_by( player_character ) ) {
                    ccb::domains::vehicles::autopilot::activate_magical_follow( *(v),  player_character );
                    break;
                }
            }
        }
    }
}

static void tell_magic_veh_stop_following( ccb::sim::WorldRuntime &world )
{
    cata_assert( world.active_map_context() != nullptr );
    for( wrapped_vehicle &veh : world.current_map().get_vehicles() ) {
        vehicle *v = veh.v;
        if( v->magic ) {
            for( const vpart_reference &vp : v->get_all_parts() ) {
                const vpart_info &vpi = vp.info();
                if( vpi.has_flag( "MAGIC_FOLLOW" ) ) {
                    v->is_following = false;
                    v->engine_on = false;
                    break;
                }
            }
        }
    }
}

namespace ccb::internal::dialogue_split
{

std::vector<training_option_entry> build_training_options( const Character &c )
{
    std::vector<training_option_entry> entries;
    for( const std::pair<const skill_id, SkillLevel> &s : *c.progression()._skills ) {
        const bool enabled = s.first->is_teachable() && s.second.level() > 0;
        entries.push_back( {
            s.first.c_str(),
            string_format( "%s: %s (%d)", _( "Skill" ), s.first->name(), s.second.level() ),
            enabled
        } );
    }
    for( const proficiency_id &p : ccb::domains::character::known_proficiencies( c ) ) {
        entries.push_back( {
            p.c_str(),
            string_format( "%s: %s", _( "Proficiency" ), p->name() ),
            p->is_teachable()
        } );
    }
    for( const matype_id &m : c.known_styles( true ) ) {
        entries.push_back( {
            m.c_str(),
            string_format( "%s: %s", _( "Style" ), m->name.translated() ),
            m->teachable
        } );
    }
    for( const spell_id &s : c.progression().magic->spells() ) {
        entries.push_back( {
            s.c_str(),
            string_format( "%s: %s", _( "Spell" ), s->name.translated() ),
            s->teachable
        } );
    }
    return entries;
}

std::string build_temp_orders_footer( const std::vector<npc *> &npc_list )
{
    npc *guy = npc_list.front();
    cata_assert( guy != nullptr && guy->world() != nullptr && guy->world()->primary_avatar() != nullptr );
    Character &player_character = guy->world()->player();
    int override_count = 0;
    std::string output_string = string_format( _( "%s currently has these temporary orders:" ),
        guy->get_name() );
    for( const auto &rule : ally_rule_strs ) {
        if( guy->rules.has_override_enable( rule.second.rule ) ) {
            override_count++;
            output_string += "\n  ";
            output_string += ( guy->rules.has_override( rule.second.rule ) ? rule.second.rule_true_text :
                               rule.second.rule_false_text );
        }
    }
    if( override_count == 0 ) {
        output_string += std::string( "\n  " ) + _( "None." ) + "\n";
    }
    if( npc_list.size() > 1 ) {
        output_string += std::string( "\n" ) +
                         _( "Other followers might have different temporary orders." );
    }
    parse_tags( output_string, player_character, *guy );
    return output_string;
}

std::vector<temp_order_entry_data> build_temp_order_entries( const npc &guy )
{
    return {
        { NPC_CHAT_DONE, 'd', _( "Done issuing orders" ) },
        {
            NPC_CHAT_FORBID_ENGAGE, 'f',
            guy.rules.has_override_enable( ally_rule::forbid_engage ) ?
                     _( "Go back to your usual engagement habits" ) : _( "Don't engage hostiles for the time being" )
        },
        {
            NPC_CHAT_NO_GUNS, 'g',
            guy.rules.has_override_enable( ally_rule::use_guns ) ?
                     _( "Use whatever weapon you normally would" ) : _( "Don't use ranged weapons for a while" )
        },
        {
            NPC_CHAT_PULP, 'p',
            guy.rules.has_override_enable( ally_rule::allow_pulp ) ?
                     _( "Pulp zombies if you like" ) : _( "Hold off on pulping zombies for a while" )
        },
        {
            NPC_CHAT_FOLLOW_CLOSE, 'c',
            guy.rules.has_override_enable( ally_rule::follow_close ) &&
                     guy.rules.has_override( ally_rule::follow_close ) ?
                     _( "Go back to keeping your usual distance" ) : _( "Stick close to me for now" )
        },
        {
            NPC_CHAT_MOVE_FREELY, 'm',
            guy.rules.has_override_enable( ally_rule::follow_close ) &&
                     !guy.rules.has_override( ally_rule::follow_close ) ?
                     _( "Go back to keeping your usual distance" ) : _( "Move farther from me if you need to" )
        },
        {
            NPC_CHAT_SLEEP, 's',
            guy.rules.has_override_enable( ally_rule::allow_sleep ) ?
                     _( "Go back to your usual sleeping habits" ) : _( "Take a nap if you need it" )
        },
        { NPC_CHAT_CLEAR_OVERRIDES, 'o', _( "Let's go back to your usual behaviors" ) }
    };
}

bool apply_temp_order_choice( int chosen_ret, const std::vector<npc *> &npc_list )
{
    switch( chosen_ret ) {
        case NPC_CHAT_FORBID_ENGAGE:
            npc_batch_override_toggle( npc_list, ally_rule::forbid_engage, true );
            return false;
        case NPC_CHAT_NO_GUNS:
            npc_batch_override_toggle( npc_list, ally_rule::use_guns, false );
            return false;
        case NPC_CHAT_PULP:
            npc_batch_override_toggle( npc_list, ally_rule::allow_pulp, false );
            return false;
        case NPC_CHAT_FOLLOW_CLOSE:
            npc_batch_override_toggle( npc_list, ally_rule::follow_close, true );
            return false;
        case NPC_CHAT_MOVE_FREELY:
            npc_batch_override_toggle( npc_list, ally_rule::follow_close, false );
            return false;
        case NPC_CHAT_SLEEP:
            npc_batch_override_toggle( npc_list, ally_rule::allow_sleep, true );
            return false;
        case NPC_CHAT_CLEAR_OVERRIDES:
            for( npc *p : npc_list ) {
                p->rules.clear_overrides();
            }
            return false;
        default:
            return true;
    }
}

const std::vector<chat_activity_entry_data> &get_npc_activity_entries()
{
    static const std::vector<chat_activity_entry_data> entries = {
        { NPC_CHAT_ACTIVITIES_MOVE_LOOT, 'l', _( "Organizing loot into zones" ) },
        { NPC_CHAT_ACTIVITIES_BUTCHERY, 'b', _( "Butchering corpses" ) },
        { NPC_CHAT_ACTIVITIES_CHOP_TREES, 't', _( "Chopping down trees" ) },
        { NPC_CHAT_ACTIVITIES_CHOP_PLANKS, 'p', _( "Chopping logs into planks" ) },
        { NPC_CHAT_ACTIVITIES_CONSTRUCTION, 'c', _( "Constructing blueprints" ) },
        { NPC_CHAT_ACTIVITIES_CRAFT, 'C', _( "Crafting item" ) },
        { NPC_CHAT_ACTIVITIES_DISASSEMBLY, 'd', _( "Disassembly of items" ) },
        { NPC_CHAT_ACTIVITIES_FARMING, 'f', _( "Farming plots" ) },
        { NPC_CHAT_ACTIVITIES_FISHING, 'F', _( "Fishing in a zone" ) },
        { NPC_CHAT_ACTIVITIES_MINING, 'M', _( "Mining out tiles" ) },
        { NPC_CHAT_ACTIVITIES_MOPPING, 'm', _( "Mopping up stains" ) },
        { NPC_CHAT_ACTIVITIES_READ_REPEATEDLY, 'R', _( "Study from books you have in order" ) },
        { NPC_CHAT_ACTIVITIES_STUDY, 's', _( "Study from books in study zones" ) },
        { NPC_CHAT_ACTIVITIES_VEHICLE_DECONSTRUCTION, 'v', _( "Deconstructing vehicles" ) },
        { NPC_CHAT_ACTIVITIES_VEHICLE_REPAIR, 'V', _( "Repairing vehicles" ) },
        { NPC_CHAT_ACTIVITIES_UNASSIGN, '-', _( "Taking it easy (Stop what they are working on)" ) }
    };
    return entries;
}

static void append_game_chat_menu_entries( const Character &player_character,
        game_chat_context &ctx )
{
    auto format_chat_title = []( const Creature * guy ) {
        return guy->display_name_and_activity();
    };
    if( !ctx.available.empty() ) {
        const std::string title = format_chat_title( ctx.available.front() );
        ctx.chat_entries.push_back( {
            NPC_CHAT_TALK, true, 't',
            ctx.available.size() == 1 ? string_format( _( "Talk to %s" ), title ) : _( "Talk to…" )
        } );
    }
    if( !ctx.available_for_activities.empty() ) {
        const std::string title = format_chat_title( ctx.available_for_activities.front() );
        ctx.chat_entries.push_back( {
            NPC_CHAT_ACTIVITIES, true, 'A',
            ctx.available_for_activities.size() == 1 ?
            string_format( _( "Tell %s to work on…" ), title ) : _( "Tell someone to work on…" )
        } );
    }
    ctx.chat_entries.push_back( { NPC_CHAT_YELL, true, 'a', _( "Yell" ) } );
    ctx.chat_entries.push_back( { NPC_CHAT_SENTENCE, true, 'b', _( "Yell a sentence" ) } );
    ctx.chat_entries.push_back( { NPC_CHAT_EMOTE, true, 'E', _( "Emote" ) } );
    if( !ctx.animal_vehicles.empty() ) {
        ctx.chat_entries.push_back( {
            NPC_CHAT_ANIMAL_VEHICLE_FOLLOW, true, 'F',
            _( "Whistle at your animals pulling vehicles to follow you." )
        } );
    }
    if( !ctx.magic_vehicles.empty() ) {
        ctx.chat_entries.push_back( {
            NPC_CHAT_COMMAND_MAGIC_VEHICLE_FOLLOW, true, 'Q',
            _( "Utter a magical command that will order your magical vehicles to follow you." )
        } );
    }
    if( !ctx.magic_following_vehicles.empty() ) {
        ctx.chat_entries.push_back( {
            NPC_CHAT_COMMAND_MAGIC_VEHICLE_STOP_FOLLOW, true, 'q',
            _( "Utter a magical command that will order your magical vehicles to stop following you." )
        } );
    }
    if( !ctx.following_vehicles.empty() ) {
        ctx.chat_entries.push_back( {
            NPC_CHAT_ANIMAL_VEHICLE_STOP_FOLLOW, true, 'S',
            _( "Whistle at your animals pulling vehicles to stop following you." )
        } );
    }
    if( !ctx.guards.empty() ) {
        ctx.chat_entries.push_back( {
            NPC_CHAT_FOLLOW, true, 'f',
            ctx.guards.size() == 1 ? string_format( _( "Tell %s to follow" ),
                                                    ctx.guards.front()->get_name() ) : _( "Tell someone to follow…" )
        } );
    }
    if( !ctx.followers.empty() ) {
        const bool enable_seminar = !player_character.has_effect( effect_asked_to_train );
        ctx.chat_entries.push_back( {
            NPC_CHAT_START_SEMINAR, enable_seminar, 'T',
            enable_seminar ? _( "Start a training seminar" ) :
            _( "Start a training seminar (You've already taught enough for now)" )
        } );
        ctx.chat_entries.push_back( {
            NPC_CHAT_GUARD, true, 'g',
            ctx.followers.size() == 1 ? string_format( _( "Tell %s to guard" ),
                    ctx.followers.front()->get_name() ) : _( "Tell someone to guard…" )
        } );
        ctx.chat_entries.push_back( {
            NPC_CHAT_MOVE_TO_POS, true, 'G',
            ctx.followers.size() == 1 ? string_format( _( "Tell %s to move to location" ),
                    ctx.followers.front()->get_name() ) : _( "Tell someone to move to location…" )
        } );
        ctx.chat_entries.push_back( { NPC_CHAT_AWAKE, true, 'w', _( "Tell everyone on your team to wake up" ) } );
        ctx.chat_entries.push_back( { NPC_CHAT_MOUNT, true, 'M', _( "Tell everyone on your team to mount up" ) } );
        ctx.chat_entries.push_back( { NPC_CHAT_DISMOUNT, true, 'm', _( "Tell everyone on your team to dismount" ) } );
        ctx.chat_entries.push_back( { NPC_CHAT_DANGER, true, 'D', _( "Tell everyone on your team to prepare for danger" ) } );
        ctx.chat_entries.push_back( { NPC_CHAT_CLEAR_OVERRIDES, true, 'r', _( "Tell everyone on your team to relax (Clear Overrides)" ) } );
        ctx.chat_entries.push_back( { NPC_CHAT_ORDERS, true, 'o', _( "Tell everyone on your team to temporarily…" ) } );
    }
}

// WAVE2-CROSS-SHARD: src/npctalk.cpp calls without WorldRuntime
bool build_game_chat_context( const std::optional<tripoint_bub_ms> &p, game_chat_context &ctx )
{
    return build_game_chat_context( g->runtime(), p, ctx );
}

bool build_game_chat_context( ccb::sim::WorldRuntime &world,
                              const std::optional<tripoint_bub_ms> &p, game_chat_context &ctx )
{
    cata_assert( world.primary_avatar() != nullptr && world.active_map_context() != nullptr &&
                 world.creatures() != nullptr );
    Character &player_character = world.player();
    map &here = world.current_map();
    ctx.volume = ccb::domains::character::get_shout_volume( player_character );

    ctx.available = world.creatures()->get_creatures_if( [&]( const Creature & guy ) {
        if( const npc *npc_guy = guy.as_npc(); npc_guy != nullptr && cata_mp::is_player_proxy( *npc_guy ) ) {
            return false;
        }
        return guy.can_converse_with_player() &&
               player_character.posz() == guy.posz() &&
               player_character.sees( here, guy.pos_bub( here ) ) &&
               rl_dist( player_character.pos_abs(), guy.pos_abs() ) <= SEEX * 2;
    } );

    if( p.has_value() ) {
        Creature *target = world.creatures()->creature_at( *p );
        if( target ) {
            auto it = std::find( ctx.available.begin(), ctx.available.end(), target );
            if( it != ctx.available.end() ) {
                world.u().talk_to( talker::create( **it ) );
                return false;
            }
        }
    }

    if( player_character.has_trait( trait_PROF_FOODP ) &&
        !( player_character.is_wearing( itype_foodperson_mask ) ||
           player_character.is_wearing( itype_foodperson_mask_on ) ) ) {
        ccb::sim::messages::push( &world, m_warning,
                                  _( "You can't speak without your face!" ) );
        return false;
    }

    ctx.followers = world.creatures()->get_npcs_if( [&]( const npc & guy ) {
        return !cata_mp::is_player_proxy( guy ) && guy.is_player_ally() && guy.is_following() &&
               ccb::domains::character::can_hear( guy, player_character.pos_bub(), ctx.volume );
    } );
    ctx.guards = world.creatures()->get_npcs_if( [&]( const npc & guy ) {
        return !cata_mp::is_player_proxy( guy ) && guy.mission == NPC_MISSION_GUARD_ALLY &&
               guy.companion_mission_role_id != "FACTION_CAMP" &&
               ccb::domains::character::can_hear( guy, player_character.pos_bub(), ctx.volume );
    } );
    ctx.available_for_activities = world.creatures()->get_npcs_if( [&]( const npc & guy ) {
        return !cata_mp::is_player_proxy( guy ) && guy.is_player_ally() &&
               ccb::domains::character::can_hear( guy, player_character.pos_bub(), ctx.volume ) &&
               guy.companion_mission_role_id != "FACTION_CAMP";
    } );

    for( wrapped_vehicle &veh : here.get_vehicles() ) {
        vehicle *&v = veh.v;
        if( ccb::domains::vehicles::fuel::has_engine_type( *( v ), itype_animal, false ) &&
            v->is_owned_by( player_character ) ) {
            ctx.animal_vehicles.push_back( v );
            if( v->is_following ) {
                ctx.following_vehicles.push_back( v );
            }
        }
        if( v->magic ) {
            for( const vpart_reference &vp : v->get_all_parts() ) {
                if( vp.info().has_flag( "MAGIC_FOLLOW" ) ) {
                    ctx.magic_vehicles.push_back( v );
                    if( v->is_following ) {
                        ctx.magic_following_vehicles.push_back( v );
                    }
                    break;
                }
            }
        }
    }

    append_game_chat_menu_entries( player_character, ctx );
    return true;
}

void start_seminar_for_selection( Character &player_character, const std::vector<npc *> &followers,
                                  const std::string &t )
{
    int id_type = -1;
    std::vector<Character *> clist( followers.begin(), followers.end() );
    const std::string query_str = _( "Who should participate in the training seminar?" );
    std::vector<int> selected;
    const skill_id sk( t );
    if( sk.is_valid() ) {
        selected = npcs_select_menu( clist, query_str, [&]( const Character * n ) {
            return !n ||
                   n->get_knowledge_level( sk ) >= static_cast<int>( player_character.get_skill_level( sk ) );
        } );
        id_type = 0;
    }
    const matype_id ma( t );
    if( ma.is_valid() ) {
        selected = npcs_select_menu( clist, query_str, [&]( const Character * n ) {
            return !n || n->has_martialart( ma );
        } );
        id_type = 1;
    }
    const proficiency_id pr( t );
    if( pr.is_valid() ) {
        selected = npcs_select_menu( clist, query_str, [&]( const Character * n ) {
            return !n || n->has_proficiency( pr );
        } );
        id_type = 2;
    }
    const spell_id sp( t );
    if( sp.is_valid() ) {
        selected = npcs_select_menu( clist, query_str, [&]( const Character * n ) {
            return !n || ( n->progression().magic->knows_spell( sp ) &&
                           n->progression().magic->get_spell( sp ).get_level() >= player_character.progression().magic->get_spell( sp ).get_level() );
        } );
        id_type = 3;
    }
    if( selected.empty() ) {
        return;
    }
    std::vector<Character *> to_train;
    for( int i : selected ) {
        if( followers[i] ) {
            to_train.push_back( followers[i] );
        }
    }
    talk_function::teach_domain d;
    d.skill = id_type == 0 ? sk : skill_id();
    d.style = id_type == 1 ? ma : matype_id();
    d.prof = id_type == 2 ? pr : proficiency_id();
    d.spell = id_type == 3 ? sp : spell_id();
    talk_function::start_training_gen( player_character, to_train, d );
}

// WAVE2-CROSS-SHARD: src/npctalk.cpp calls without WorldRuntime
bool apply_game_chat_move_to_pos( const std::vector<npc *> &followers, int npcselect,
                                  const tripoint_bub_ms &pos, std::string &yell_msg )
{
    return apply_game_chat_move_to_pos( g->runtime(), followers, npcselect, pos, yell_msg );
}

bool apply_game_chat_move_to_pos( ccb::sim::WorldRuntime &world,
                                  const std::vector<npc *> &followers, int npcselect,
                                  const tripoint_bub_ms &pos, std::string &yell_msg )
{
    ccb::sim::WorldRuntime *const rt =
        ( !followers.empty() && followers.front() != nullptr &&
          followers.front()->world() != nullptr )
        ? followers.front()->world()
        : &world;
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    if( here.impassable( pos ) ) {
        ccb::sim::messages::push( here.world(),  m_info, _( "This destination can't be reached." ) );
        return false;
    }
    if( npcselect == static_cast<int>( followers.size() ) ) {
        for( npc *them : followers ) {
            them->goto_to_this_pos = here.get_abs( pos );
        }
        yell_msg = _( "Everyone move there!" );
    } else {
        followers[npcselect]->goto_to_this_pos = here.get_abs( pos );
        yell_msg = string_format( _( "Move there, %s!" ), followers[npcselect]->get_name() );
    }
    return true;
}

void apply_game_chat_guard( const std::vector<npc *> &followers, int npcselect,
                            std::string &yell_msg )
{
    if( npcselect == static_cast<int>( followers.size() ) ) {
        for( npc *them : followers ) {
            talk_function::assign_guard( *them );
        }
        yell_msg = _( "Everyone guard here!" );
    } else {
        talk_function::assign_guard( *followers[npcselect] );
        yell_msg = string_format( _( "Guard here, %s!" ), followers[npcselect]->get_name() );
    }
}

void apply_game_chat_follow( const std::vector<npc *> &guards, int npcselect,
                             std::string &yell_msg )
{
    if( npcselect == static_cast<int>( guards.size() ) ) {
        for( npc *them : guards ) {
            talk_function::stop_guard( *them );
        }
        yell_msg = _( "Everyone follow me!" );
    } else {
        talk_function::stop_guard( *guards[npcselect] );
        yell_msg = string_format( _( "Follow me, %s!" ), guards[npcselect]->get_name() );
    }
}

void apply_game_chat_simple_team_order( int menu_ret, const std::vector<npc *> &followers,
                                        std::string &yell_msg )
{
    switch( menu_ret ) {
        case NPC_CHAT_AWAKE:
            for( npc *them : followers ) {
                talk_function::wake_up( *them );
            }
            yell_msg = _( "Stay awake!" );
            break;
        case NPC_CHAT_MOUNT:
            for( npc *them : followers ) {
                if( them->has_effect( effect_riding ) || them->is_hallucination() ) {
                    continue;
                }
                talk_function::find_mount( *them );
            }
            yell_msg = _( "Mount up!" );
            break;
        case NPC_CHAT_DISMOUNT:
            for( npc *them : followers ) {
                if( them->has_effect( effect_riding ) ) {
                    them->npc_dismount();
                }
            }
            yell_msg = _( "Dismount!" );
            break;
        case NPC_CHAT_DANGER:
            for( npc *them : followers ) {
                them->rules.set_danger_overrides();
            }
            yell_msg = _( "We're in danger.  Stay awake, stay close, don't go wandering off, "
                          "and don't open any doors." );
            break;
        case NPC_CHAT_CLEAR_OVERRIDES:
            for( npc *p : followers ) {
                talk_function::clear_overrides( *p );
            }
            yell_msg = _( "As you were." );
            break;
        default:
            break;
    }
}

void apply_game_chat_vehicle_order( ccb::sim::WorldRuntime &world, int menu_ret )
{
    switch( menu_ret ) {
        case NPC_CHAT_ANIMAL_VEHICLE_FOLLOW:
            assign_veh_to_follow( world );
            break;
        case NPC_CHAT_ANIMAL_VEHICLE_STOP_FOLLOW:
            tell_veh_stop_following( world );
            break;
        case NPC_CHAT_COMMAND_MAGIC_VEHICLE_FOLLOW:
            tell_magic_veh_to_follow( world );
            break;
        case NPC_CHAT_COMMAND_MAGIC_VEHICLE_STOP_FOLLOW:
            tell_magic_veh_stop_following( world );
            break;
        default:
            break;
    }
}

// WAVE2-CROSS-SHARD: src/npctalk.cpp calls without WorldRuntime
void apply_game_chat_vehicle_order( int menu_ret )
{
    apply_game_chat_vehicle_order( g->runtime(), menu_ret );
}

void apply_game_chat_activity( int activity, const std::vector<npc *> &available_for_activities,
                               const std::vector<int> &npcs_selected )
{
    std::vector<npc *> sorted_npcs( available_for_activities.begin(), available_for_activities.end() );
    std::sort( sorted_npcs.begin(), sorted_npcs.end(), []( const npc * a, const npc * b ) {
        return localized_compare( a->get_name(), b->get_name() );
    } );
    for( int i : npcs_selected ) {
        npc *selected_npc = sorted_npcs[i];
        switch( activity ) {
            case NPC_CHAT_ACTIVITIES_MOVE_LOOT:
                talk_function::sort_loot( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_BUTCHERY:
                talk_function::do_butcher( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_CHOP_PLANKS:
                talk_function::do_chop_plank( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_CHOP_TREES:
                talk_function::do_chop_trees( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_CONSTRUCTION:
                talk_function::do_construction( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_CRAFT:
                talk_function::do_craft( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_DISASSEMBLY:
                talk_function::do_disassembly( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_FARMING:
                talk_function::do_farming( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_FISHING:
                talk_function::do_fishing( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_READ_REPEATEDLY:
                talk_function::do_read_repeatedly( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_STUDY:
                talk_function::do_study( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_MINING:
                talk_function::do_mining( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_MOPPING:
                talk_function::do_mopping( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_VEHICLE_DECONSTRUCTION:
                talk_function::do_vehicle_deconstruct( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_VEHICLE_REPAIR:
                talk_function::do_vehicle_repair( *selected_npc );
                break;
            case NPC_CHAT_ACTIVITIES_UNASSIGN:
                talk_function::revert_activity( *selected_npc );
                break;
            default:
                break;
        }
    }
}

void finalize_game_chat( ccb::sim::WorldRuntime &world, const std::string &message,
                         const std::string &yell_msg, const std::string &emote_msg,
                         bool is_order, int volume )
{
    cata_assert( world.primary_avatar() != nullptr );
    Character &u = world.player();
    std::string final_msg = message;
    if( !yell_msg.empty() ) {
        final_msg = string_format( _( "\"%s\"" ), yell_msg );
    }
    if( !final_msg.empty() ) {
        ccb::sim::messages::push( &world, _( "You yell %s" ), final_msg );
        ccb::domains::character::shout( u, string_format( _( "%s yelling %s" ), u.disp_name(), final_msg ),
                                        is_order );
        if( cata_mp::is_client_mode() ) {
            cata_mp::mp_relay_shout( volume, is_order );
        }
    }
    if( !emote_msg.empty() ) {
        ccb::sim::messages::push( &world, emote_msg );
    }
    u.mod_moves( -u.get_speed() );
}

// WAVE2-CROSS-SHARD: src/npctalk.cpp calls without WorldRuntime
void finalize_game_chat( const std::string &message, const std::string &yell_msg,
                         const std::string &emote_msg, bool is_order, int volume )
{
    finalize_game_chat( g->runtime(), message, yell_msg, emote_msg, is_order, volume );
}

} // namespace ccb::internal::dialogue_split

std::vector < int > npcs_select_menu( const std::vector < Character * > &npc_list,
                                      const std::string &prompt,
                                      const std::function < bool( const Character * ) > &exclude_func )
{
    std::vector<std::string> names;
    std::vector<bool> enabled;
    names.reserve( npc_list.size() );
    enabled.reserve( npc_list.size() );
    for( const Character *candidate : npc_list ) {
        names.push_back( candidate->name_and_maybe_activity() );
        enabled.push_back( !exclude_func || !exclude_func( candidate ) );
    }
    return npcs_select_menu( names, prompt, enabled );
}
