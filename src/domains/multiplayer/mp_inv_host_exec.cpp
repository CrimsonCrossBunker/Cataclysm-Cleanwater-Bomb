#include "domains/multiplayer/mp_internal.h"
#include "mp_inventory_activity.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "character.h"
#include "character_action_guard.h"
#include "coordinates.h"
#include "game.h"
#include "item.h"
#include "item_location.h"
#include "json.h"
#include "map.h"
#include "messages.h"
#include "mp_gamestate.h"
#include "mp_world_session.h"
#include "npc.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "safe_reference.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "bionics.h"
#include "bionic_activation.h"
#include "bionic_water_activity.h"
#include "butchery.h"
#include "clzones.h"
#include "zone_edit.h"
#include "construction.h"
#include "craft_result_state.h"
#include "crafting.h"
#include "disassembly.h"
#include "handle_liquid.h"
#include "item_disposition.h"
#include "item_move.h"
#include "item_source.h"
#include "liquid_transfer.h"
#include "magic.h"
#include "mp_combat_result.h"
#include "mp_item_source.h"
#include "mp_pickup.h"
#include "mp_player_view.h"
#include "radio_car_control.h"
#include "recipe.h"
#include "remote_vehicle_activity.h"
#include "repair_activity.h"
#include "safecracking.h"
#include "spell_casting_choice.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "vehicle_heating.h"
#include "vertical_movement.h"
#include "line.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

static const activity_id ACT_CHOP_LOGS( "ACT_CHOP_LOGS" );
static const activity_id ACT_CHOP_PLANKS( "ACT_CHOP_PLANKS" );
static const activity_id ACT_CHOP_TREE( "ACT_CHOP_TREE" );
static const activity_id ACT_CHURN( "ACT_CHURN" );
static const activity_id ACT_FILL_LIQUID( "ACT_FILL_LIQUID" );
static const activity_id ACT_FURNITURE_MOVE( "ACT_FURNITURE_MOVE" );
static const activity_id ACT_GLIDE( "ACT_GLIDE" );
static const activity_id ACT_HOTWIRE_CAR( "ACT_HOTWIRE_CAR" );
static const activity_id ACT_LONGSALVAGE( "ACT_LONGSALVAGE" );
static const activity_id ACT_MOVE_ITEMS( "ACT_MOVE_ITEMS" );
static const activity_id ACT_WEAR( "ACT_WEAR" );
static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );
static const activity_id ACT_REMOTE_VEHICLE( "ACT_REMOTE_VEHICLE" );
static const activity_id ACT_SOCIALIZE( "ACT_SOCIALIZE" );
static const activity_id ACT_SPELLCASTING( "ACT_SPELLCASTING" );
static const activity_id ACT_START_ENGINES( "ACT_START_ENGINES" );
static const activity_id ACT_START_FIRE( "ACT_START_FIRE" );
static const activity_id ACT_TRAIN( "ACT_TRAIN" );
static const activity_id ACT_VEHICLE_FOLD( "ACT_VEHICLE_FOLD" );
static const activity_id ACT_VEHICLE_UNFOLD( "ACT_VEHICLE_UNFOLD" );
static const activity_id ACT_WAIT_NPC( "ACT_WAIT_NPC" );

namespace cata_mp
{
using namespace ccb::internal::mp_split;

std::string execute_inventory_activity_request( Character &who, map &here,
        const JsonObject &request,
        inventory_activity_host_state &state, pickup_host_state &inventory, bool authorized )
{
    const int64_t sequence = request.get_int64( "request" );
    const std::string operation = request.get_string( "operation" );
    state.refresh_observers = false;
    state.changed_tiles.clear();
    state.refresh_vehicle_snapshots.clear();
    bool zone_editor_requested = false;
    std::optional<vertical_move_prompt> vertical_prompt;
    bool zone_action_menu = false;
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return {};
    }
    if( const auto *firstaid = native_firstaid( who ) ) {
        state.tracks_body = true;
        state.healing_patient = firstaid->patient_id();
    }
    if( native_construction( who ) ) {
        state.tracks_body = state.tracks_needs = true;
    }
    if( native_craft( who ) ) {
        state.tracks_crafting = state.tracks_body = state.tracks_needs = true;
    }
    if( state.dialogue_session ) {
        state.tracks_dialogue = state.tracks_body = state.tracks_needs = true;
        if( !dialogue_session_participants_alive( *state.dialogue_session ) ) {
            dialogue_session_finish( *state.dialogue_session, who );
            state.dialogue_session.reset();
        }
    }
    if( who.activity && who.activity.execution() == activity_execution::authoritative ) {
        state.tracks_item_use = state.tracks_body = state.tracks_needs = true;
        state.refresh_observers = who.activity.id() == ACT_START_ENGINES ||
                                  who.activity.id() == ACT_START_FIRE ||
                                  who.activity.id() == ACT_CHOP_TREE ||
                                  who.activity.id() == ACT_CHOP_LOGS ||
                                  who.activity.id() == ACT_CHOP_PLANKS ||
                                  who.activity.id() == ACT_CHURN ||
                                  who.activity.id() == ACT_LONGSALVAGE ||
                                  who.activity.id() == ACT_VEHICLE_FOLD ||
                                  who.activity.id() == ACT_VEHICLE_UNFOLD ||
                                  who.activity.id() == ACT_HOTWIRE_CAR ||
                                  who.activity.id() == ACT_REMOTE_VEHICLE ||
                                  who.activity.id() == ACT_FILL_LIQUID ||
                                  who.activity.id() == ACT_SPELLCASTING ||
                                  who.activity.id() == ACT_MOVE_LOOT ||
                                  who.activity.id() == ACT_FURNITURE_MOVE ||
                                  who.activity.id() == ACT_MOVE_ITEMS ||
                                  who.activity.id() == ACT_WEAR ||
                                  who.activity.id() == ACT_GLIDE ||
                                  who.activity.id() == ACT_TRAIN ||
                                  who.activity.id() == ACT_WAIT_NPC ||
                                  who.activity.id() == ACT_SOCIALIZE ||
                                  dynamic_cast<const butchery_activity_actor *>( who.activity.actor.get() ) ||
                                  dynamic_cast<const disassemble_activity_actor *>( who.activity.actor.get() ) ||
                                  dynamic_cast<const zone_activity_actor *>( who.activity.actor.get() ) ||
                                  dynamic_cast<const multi_zone_activity_actor *>( who.activity.actor.get() ) ||
                                  is_vehicle_heating( who.activity ) ||
                                  dynamic_cast<repair_activity_actor *>( who.activity.actor.get() );
        const auto *bash = dynamic_cast<const bash_activity_actor *>( who.activity.actor.get() );
        const auto *pulp = dynamic_cast<const pulp_activity_actor *>( who.activity.actor.get() );
        const auto *safe = dynamic_cast<const safecracking_activity_actor *>( who.activity.actor.get() );
        const std::optional<tripoint_abs_ms> work = bash ? bash->work_location() :
            pulp ? pulp->work_location() : safe ? safe->work_location() : std::nullopt;
        if( work ) {
            state.refresh_observers = true;
            state.changed_tiles.push_back( *work );
        }
        if( const auto *consume = dynamic_cast<const consume_activity_actor *>
                                  ( who.activity.actor.get() ) ) {
            if( const auto &ground = consume->ground_food_after_harvest() ) {
                state.refresh_observers = true;
                state.changed_tiles.push_back( ground->position );
            }
        }
        if( const auto *work = dynamic_cast<const vehicle_activity_actor *>( who.activity.actor.get() ) ) {
            if( const auto position = work->owned_work_position() ) {
                state.refresh_observers = true;
                state.changed_tiles.push_back( *position );
                state.changed_tiles.push_back( who.pos_abs() );
            }
        }
        const auto *move = dynamic_cast<const move_items_activity_actor *>( who.activity.actor.get() );
        if( move && move->selected_move() ) {
            append_item_move_tiles( *move->selected_move(), state.changed_tiles );
        }
        if( who.activity.id() == ACT_START_FIRE || who.activity.id() == ACT_FILL_LIQUID ) {
            for( const tripoint_bub_ms &p : here.points_in_radius( who.pos_bub( here ), 1 ) ) {
                state.changed_tiles.push_back( here.get_abs( p ) );
            }
        }
        if( const auto *fire = dynamic_cast<const fire_start_activity_actor *>
                               ( who.activity.actor.get() ) ) {
            fire->append_work_tiles( state.changed_tiles );
            refresh_vehicles_at_changed_tiles( here, state );
        }
        if( who.activity.id() == ACT_FILL_LIQUID ) {
            append_owned_liquid_transfer_changes( who.activity, state.changed_tiles,
                                                  state.refresh_vehicle_snapshots );
            refresh_vehicles_at_changed_tiles( here, state );
        }
    }
    if( const auto *consume = native_consume( who ) ) {
        state.refresh_observers = state.refresh_observers || consume->consumes_vehicle_water();
        if( const auto position = consume->ground_source() ) {
            state.refresh_observers = true;
            state.changed_tiles.push_back( *position );
        }
    }
    if( authorized && sequence > state.last_request && sequence < std::numeric_limits<int64_t>::max() &&
        ( operation == "cancel" || pickup_inventory_revision_matches( request, inventory ) ) ) {
        state.last_request = sequence;
        state.peek.reset();
        state.spellbook_ready = false;
        if( operation == "start" && !state.dialogue_session ) {
            execute_inventory_activity_start( who, here, request, state, zone_editor_requested,
                                              zone_action_menu, vertical_prompt, lifetime, sequence );
            if( !lifetime ) {
                return {};
            }
        } else if( state.dialogue_session &&
                   request.get_string( "activity" ) == dialogue_session_activity_id( *state.dialogue_session ) ) {
            const auto conversation = state.dialogue_session;
            if( operation == "cancel" ) {
                dialogue_session_cancel( *conversation );
                if( lifetime && state.dialogue_session == conversation ) {
                    state.dialogue_session.reset();
                }
            } else if( operation == "choose" && who.get_moves() > 0 ) {
                state.refresh_observers = true;
                if( !dialogue_session_choose( *conversation, who, here, request, state ) && lifetime &&
                    state.dialogue_session == conversation ) {
                    state.dialogue_session.reset();
                }
            }
        } else if( owns_inventory_activity( who ) && request.get_string( "activity" ) ==
                   std::to_string( who.activity.identity_generation() ) ) {
            // Cancellation covers every actor; reload accessibility is checked only later.
            // NOLINTNEXTLINE(bugprone-branch-clone)
            if( operation == "cancel" ) {
                // This must work with exhausted AP, and a replay cannot cancel
                // a replacement activity with a different identity.
                who.cancel_activity();
                state.needs_placement = false;
            } else if( auto *remote = dynamic_cast<remote_vehicle_activity_actor *>
                                      ( who.activity.actor.get() ) ) {
                if( operation == "choose" && who.get_moves() > 0 && request.has_bool( "remote_security" ) ) {
                    remote->answer_security( who, request.get_bool( "remote_security" ) );
                } else if( operation == "choose" && who.get_moves() > 0 &&
                           request.has_object( "vehicle_control" ) ) {
                    vehicle_control_selection selection;
                    request.read( "vehicle_control", selection, true );
                    remote->apply_action( who, selection );
                }
            } else if( auto *casting = dynamic_cast<spellcasting_activity_actor *>
                                       ( who.activity.actor.get() ) ) {
                if( operation == "choose" && who.get_moves() > 0 && request.has_object( "spell_choice" ) ) {
                    spell_casting_choice choice;
                    request.read( "spell_choice", choice, true );
                    casting->apply_choice( who, std::move( choice ) );
                } else if( operation == "step" && who.get_moves() > 0 && !casting->pending_choice() ) {
                    who.activity.do_turn( who );
                }
            } else if( auto *tree = dynamic_cast<chop_tree_activity_actor *>( who.activity.actor.get() ) ) {
                if( operation == "choose" && who.get_moves() > 0 && request.has_member( "tree_direction" ) ) {
                    tripoint_rel_ms direction;
                    request.read( "tree_direction", direction, true );
                    if( tree->apply_direction( who, direction ) ) {
                        who.activity.do_turn( who );
                    }
                } else if( operation == "step" && who.get_moves() > 0 && !tree->pending_direction() ) {
                    who.activity.do_turn( who );
                }
            } else if( auto *work = dynamic_cast<vehicle_activity_actor *>( who.activity.actor.get() );
                       work && work->owned_work_position() ) {
                if( !work->can_continue_owned_work( who, here ) ) {
                    who.cancel_activity();
                } else if( operation == "step" && who.get_moves() > 0 ) {
                    const int64_t changed_vehicle = work->changed_vehicle_snapshot();
                    const auto generation = who.activity.identity_generation();
                    who.activity.do_turn( who );
                    if( lifetime && who.activity.identity_generation() != generation ) {
                        state.refresh_vehicle_snapshots.push_back( changed_vehicle );
                    }
                }
            } else if( auto *mend = dynamic_cast<mend_item_activity_actor *>( who.activity.actor.get() );
                       mend && mend->owned_selection() ) {
                if( operation == "step" && who.get_moves() > 0 ) {
                    const item_source target = mend->owned_selection()->target.source;
                    const auto generation = who.activity.identity_generation();
                    who.activity.do_turn( who );
                    if( lifetime && who.activity.identity_generation() != generation ) {
                        refresh_repaired_item( state, target );
                    }
                }
            } else if( auto *bash = dynamic_cast<bash_activity_actor *>( who.activity.actor.get() ) ) {
                if( !bash->can_smash_at( who, here ) ) {
                    who.cancel_activity();
                } else if( operation == "choose" && bash->needs_confirmation() &&
                           request.has_bool( "confirm" ) ) {
                    if( request.get_bool( "confirm" ) ) {
                        bash->confirm_continuation();
                    } else {
                        who.cancel_activity();
                    }
                } else if( operation == "step" && who.get_moves() > 0 && !bash->needs_confirmation() ) {
                    who.activity.do_turn( who );
                }
            } else if( auto *pulp = dynamic_cast<pulp_activity_actor *>( who.activity.actor.get() ) ) {
                if( operation == "choose" && pulp->needs_confirmation() && request.has_bool( "confirm" ) ) {
                    pulp->confirm_long_pulp( request.get_bool( "confirm" ) );
                } else if( operation == "step" && who.get_moves() > 0 && !pulp->needs_confirmation() ) {
                    who.activity.do_turn( who );
                }
            } else if( auto *repair = dynamic_cast<repair_activity_actor *>( who.activity.actor.get() ) ) {
                if( operation == "choose" && who.get_moves() > 0 && request.has_object( "repair_choice" ) ) {
                    repair_activity_choice choice;
                    request.read( "repair_choice", choice, true );
                    if( repair->apply_choice( who, choice ) && choice.target.kind == "vehicle_part" ) {
                        refresh_repaired_item( state, choice.target );
                    }
                } else if( operation == "step" && who.get_moves() > 0 && !repair->waiting ) {
                    const auto target = repair->choice ? std::make_optional( repair->choice->target ) :
                                        std::nullopt;
                    const auto generation = who.activity.identity_generation();
                    const int remaining = who.activity.moves_left;
                    who.activity.do_turn( who );
                    if( target && lifetime &&
                        ( who.activity.identity_generation() != generation || repair->waiting ||
                          who.activity.moves_left >= remaining ) ) {
                        refresh_repaired_item( state, *target );
                    }
                }
            } else if( auto *disassemble = dynamic_cast<disassemble_activity_actor *>
                                           ( who.activity.actor.get() ) ) {
                if( operation == "choose" && who.get_moves() > 0 && request.has_object( "disassembly_choice" ) ) {
                    disassembly_preparation choice;
                    request.read( "disassembly_choice", choice, true );
                    state.refresh_observers = true;
                    disassemble->apply_preparation( who, std::move( choice ) );
                } else if( operation == "choose" && who.get_moves() > 0 && request.has_object( "liquid" ) ) {
                    unload_liquid_choice choice;
                    request.read( "liquid", choice, true );
                    state.refresh_observers = true;
                    disassemble->apply_liquid_choice( who, choice, request.get_bool( "allow_consequences", false ) );
                } else if( operation == "step" && who.get_moves() > 0 &&
                           !disassemble->pending_preparation( who ) && !disassemble->pending_liquid( who ) ) {
                    who.activity.do_turn( who );
                }
            } else if( auto *butcher = dynamic_cast<butchery_activity_actor *>( who.activity.actor.get() ) ) {
                if( operation == "choose" && who.get_moves() > 0 && request.has_object( "liquid" ) ) {
                    unload_liquid_choice choice;
                    request.read( "liquid", choice, true );
                    state.refresh_observers = true;
                    butcher->apply_liquid_choice( who, choice, request.get_bool( "allow_consequences", false ) );
                } else if( operation == "step" && who.get_moves() > 0 && !butcher->pending_liquid( who ) ) {
                    who.activity.do_turn( who );
                }
            } else if( is_vehicle_heating( who.activity ) ) {
                if( operation == "choose" && who.get_moves() > 0 ) {
                    unload_liquid_choice choice;
                    request.read( "liquid", choice, true );
                    state.refresh_observers = true;
                    apply_vehicle_heating_liquid( who, choice, request.get_bool( "allow_consequences", false ) );
                } else if( operation == "step" && who.get_moves() > 0 ) {
                    who.activity.do_turn( who );
                }
            } else if( auto *water = dynamic_cast<bionic_water_activity_actor *>( who.activity.actor.get() ) ) {
                if( water->prepare( who ) && operation == "choose" && who.get_moves() > 0 ) {
                    unload_liquid_choice choice;
                    request.read( "liquid", choice, true );
                    state.refresh_observers = true;
                    water->apply_choice( who, choice, request.get_bool( "allow_consequences", false ) );
                }
            } else if( auto *build = native_construction( who ) ) {
                if( !build->prepare_owned_turn( who ) ) {
                    who.cancel_activity();
                } else if( operation == "choose" ) {
                    build->apply_owned_choice( who, request );
                } else if( operation == "step" && who.get_moves() > 0 && build->waiting_for().empty() ) {
                    who.activity.do_turn( who );
                }
            } else if( craft_activity_actor *craft = native_craft( who ) ) {
                if( operation == "restart" ) {
                    start_craft( who, request, true );
                } else if( !craft->prepare_owned_turn( who ) ) {
                    who.cancel_activity();
                } else if( who.get_moves() > 0 && operation == "step" && craft->waiting_for().empty() ) {
                    who.activity.do_turn( who );
                } else if( operation == "choose" ) {
                    craft->apply_owned_choice( who, request );
                } else if( who.get_moves() > 0 && operation == "results" &&
                           ( craft->waiting_for() == "results" || craft->waiting_for() == "components" ) ) {
                    std::vector<unload_liquid_choice> liquids;
                    request.read( "liquids", liquids, true );
                    std::set<int64_t> seen;
                    const bool valid = std::all_of( liquids.begin(), liquids.end(),
                    [&]( const unload_liquid_choice & choice ) {
                        return seen.insert( choice.source ).second && choice.kind >= LD_NULL &&
                               choice.kind <= LD_GROUND && choice.kind != LD_CONSUME;
                    } );
                    if( valid ) {
                        craft->deliver_owned_results( who, liquids );
                    }
                }
            } else if( firstaid_activity_actor *firstaid = native_firstaid( who ) ) {
                if( !firstaid->prepare_owned_turn( who ) ) {
                    who.cancel_activity();
                } else if( who.get_moves() > 0 && operation == "step" ) {
                    who.activity.do_turn( who );
                }
            } else if( consume_activity_actor *consume = native_consume( who ) ) {
                if( !consume->prepare_owned_turn( who ) ) {
                    who.cancel_activity();
                } else if( who.get_moves() > 0 && operation == "step" ) {
                    who.activity.do_turn( who );
                }
            } else if( insert_item_activity_actor *insert = native_insert( who ) ) {
                if( !insert->prepare_owned_turn( who ) ) {
                    who.cancel_activity();
                } else if( who.get_moves() > 0 && operation == "step" ) {
                    who.activity.do_turn( who );
                }
            } else if( unload_activity_actor *unload = native_unload( who ) ) {
                const item_location target = unload->unload_target( who );
                if( !target || resolve_item_source( who, here,
                                                    capture_item_source( who, target ) ) != target ) {
                    who.cancel_activity();
                } else if( who.get_moves() > 0 && operation == "step" ) {
                    who.activity.do_turn( who );
                }
            } else if( who.activity.execution() == activity_execution::authoritative ) {
                if( operation == "step" && who.get_moves() > 0 ) {
                    who.activity.do_turn( who );
                }
            } else {
                reload_activity_actor *actor = native_reload( who );
                if( !reload_locations_accessible( who, here, *actor ) ) {
                    who.cancel_activity();
                    state.needs_placement = false;
                } else if( who.get_moves() > 0 && operation == "step" ) {
                    const std::uint64_t identity = who.activity.identity_generation();
                    const bool ready = actor->prepare_owned_turn( who );
                    if( lifetime && who.activity.identity_generation() == identity ) {
                        state.needs_placement = !ready;
                        if( ready ) {
                            who.activity.do_turn( who );
                        } else if( !actor->preview_remaining() ) {
                            who.cancel_activity();
                            state.needs_placement = false;
                        }
                    }
                } else if( who.get_moves() > 0 && operation == "place" && state.needs_placement ) {
                    const std::string placement = request.get_string( "placement" );
                    const std::uint64_t identity = who.activity.identity_generation();
                    const auto preview = actor->preview_remaining();
                    bool ready = preview && ( placement != "wield" || reload_wield_allowed( who, *actor, *preview ) );
                    if( ready && placement == "wield" && who.has_wield_conflicts( *preview ) ) {
                        const item_location weapon = who.get_wielded_item();
                        ready = who.can_wield( *preview ).success() && request.has_object( "disposition" );
                        if( ready ) {
                            const JsonObject selected = request.get_object( "disposition" );
                            const item_disposition choice{ selected.get_string( "action" ),
                                                           selected.get_int64( "container" ), selected.get_int64( "pocket" ) };
                            ready = execute_item_disposition( who, weapon, choice );
                        }
                    }
                    if( lifetime && who.activity.identity_generation() == identity && ready &&
                        ( placement == "wield" || placement == "drop" ) &&
                        actor->place_target( who, placement == "wield" ) ) {
                        state.needs_placement = false;
                    }
                }
            }
        }
    }
    if( !lifetime ) {
        return {};
    }
    reload_activity_actor *actor = native_reload( who );
    if( !actor ) {
        state.needs_placement = false;
    }
    if( who.activity && who.activity.execution() == activity_execution::authoritative ) {
        state.tracks_item_use = state.tracks_body = state.tracks_needs = true;
    }
    const std::string combat = make_combat_result( who, inventory );
    std::ostringstream stream;
    JsonOut out( stream );
    out.start_object();
    out.member( "type", "inventory_activity_result" );
    out.member( "request", sequence );
    if( zone_editor_requested ) {
        out.member( "zone_actions", zone_action_menu );
        out.member( "zone_editor" );
        zone_edit_session( who, zone_manager::get_manager() ).write_view( out );
    }
    if( vertical_prompt ) {
        out.member( "vertical_prompt", *vertical_prompt );
    }
    if( state.peek && state.peek->request == sequence ) {
        out.member( "peek", *state.peek );
    }
    out.member( "spellbook_ready", state.spellbook_ready );
    out.member( "spellbook_recast", state.spellbook_recast );
    const bool active = owns_inventory_activity( who );
    if( !active && state.automatic_mining_target ) {
        const tripoint_abs_ms destination = *state.automatic_mining_target;
        if( authorized && sequence == state.last_request && operation == "step" &&
            here.inbounds( destination ) && who.pos_abs().z() == destination.z() &&
            rl_dist( who.pos_abs(), destination ) == 1 && here.passable( here.get_bub( destination ) ) &&
            ( here.ter( here.get_bub( destination ) ).id() != state.automatic_mining_terrain ||
              here.furn( here.get_bub( destination ) ).id() != state.automatic_mining_furniture ) ) {
            out.member( "automatic_mining_destination", destination );
        }
        state.automatic_mining_target.reset();
    }
    const auto *craft = native_craft( who );
    const auto *build = native_construction( who );
    const partial_con *site = build ? here.partial_con_at( here.get_bub( build->location() ) ) :
                              nullptr;
    const bool craft_progress = craft && craft->target();
    const bool explicit_progress = craft_progress || site;
    const int progress = craft_progress ? craft->target()->item_counter : site ? site->counter : 0;
    out.member( "activity", state.dialogue_session ? dialogue_session_activity_id(
                    *state.dialogue_session ) :
                active ? std::to_string( who.activity.identity_generation() ) : "" );
    out.member( "moves_total", explicit_progress ? 10000000 : active ? who.activity.moves_total : 0 );
    out.member( "moves_left", explicit_progress ? 10000000 - std::clamp( progress, 0, 10000000 ) :
                active ? who.activity.moves_left : 0 );
    if( state.dialogue_session ) {
        out.member( "dialogue_prompt", dialogue_session_prompt( *state.dialogue_session ) );
    }
    if( build ) {
        out.member( "construction_progress", build->get_progress_message( who.activity ) );
        out.member( "construction_decision", build->waiting_for() );
        out.member( "construction_prompt", build->choice_prompt() );
        out.member( "construction_text", build->choice_is_text() );
    }
    if( const auto *disassemble = dynamic_cast<const disassemble_activity_actor *>
                                  ( who.activity.actor.get() ) ) {
        if( const auto selection = disassemble->pending_preparation( who ) ) {
            out.member( "disassembly_prompt", *selection );
        }
        if( const item *liquid = disassemble->pending_liquid( who ) ) {
            out.member( "liquid_source_uid", liquid->uid().get_value() );
            out.member( "liquid_preview", *liquid );
        }
    }
    if( const auto *butcher = dynamic_cast<const butchery_activity_actor *>
                              ( who.activity.actor.get() ) ) {
        if( const item *liquid = butcher->pending_liquid( who ) ) {
            out.member( "liquid_source_uid", liquid->uid().get_value() );
            out.member( "liquid_preview", *liquid );
        }
    }
    if( auto *water = dynamic_cast<bionic_water_activity_actor *>( who.activity.actor.get() ) ) {
        const auto preview = water->preview( who );
        if( preview ) {
            out.member( "liquid_source_uid", water->source_uid() );
            out.member( "liquid_preview", *preview );
        }
    }
    if( const auto *casting = dynamic_cast<const spellcasting_activity_actor *>
                              ( who.activity.actor.get() ) ) {
        if( casting->pending_choice() ) {
            out.member( "spell_prompt", *casting->pending_choice() );
        }
    }
    if( const auto *tree = dynamic_cast<const chop_tree_activity_actor *>
                           ( who.activity.actor.get() ) ) {
        out.member( "tree_direction_prompt", tree->pending_direction() );
    }
    if( active ) {
        const auto *bash = dynamic_cast<const bash_activity_actor *>( who.activity.actor.get() );
        const auto *pulp = dynamic_cast<const pulp_activity_actor *>( who.activity.actor.get() );
        if( bash && bash->needs_confirmation() ) {
            out.member( "smash_prompt", "continue" );
        } else if( pulp && pulp->needs_confirmation() ) {
            out.member( "smash_prompt", "long_pulp" );
        }
    }
    if( const auto *repair = dynamic_cast<const repair_activity_actor *>( who.activity.actor.get() ) ) {
        if( repair->waiting ) {
            out.member( "repair_prompt", *repair );
        }
    }
    if( const item *liquid = vehicle_heating_liquid( who.activity ) ) {
        out.member( "liquid_source_uid", liquid->uid().get_value() );
        out.member( "liquid_preview", *liquid );
    }
    if( active && state.tracks_item_use ) {
        out.member( "item_use_progress", who.activity.get_verb().translated() );
    }
    if( const auto *remote = dynamic_cast<const remote_vehicle_activity_actor *>
                             ( who.activity.actor.get() ) ) {
        out.member( "remote_security_prompt", remote->waiting_for_security() );
        out.member( "remote_vehicle_target", remote->waiting_for_action() ? remote->target_id() : 0 );
        if( remote->uses_bionic() ) {
            if( const item_location source = remote->source( who ) ) {
                out.member( "remote_controller_preview", *source );
            }
        } else {
            out.member( "remote_controller", capture_item_source( who, remote->source( who ) ) );
        }
    }
    out.member( "radio_car" );
    write_radio_car_binding( who, here, out );
    out.member( "remote_vehicle" );
    write_remote_vehicle_binding( who, here, out );
    out.member( "controlling_vehicle", who.controlling_vehicle );
    out.member( "in_vehicle", who.in_vehicle );
    out.member( "needs_placement", state.needs_placement );
    if( craft ) {
        out.member( "craft_progress", craft->get_progress_message( who.activity ) );
        out.member( "craft_decision", craft->waiting_for() );
        if( !craft->waiting_for().empty() && craft->target() ) {
            out.member( "craft_preview", *craft->target() );
        }
        if( craft->waiting_for() == "repeat" ) {
            out.member( "craft_recipe", craft->repeat_recipe() );
            out.member( "craft_batch", craft->repeat_batch() );
            out.member( "craft_location", craft->repeat_location() );
        }
    }
    if( actor && state.needs_placement ) {
        const auto preview = actor->preview_remaining();
        if( preview ) {
            out.member( "preview", *preview );
            out.member( "can_wield", reload_wield_allowed( who, *actor, *preview ) );
        }
    }
    if( state.tracks_needs ) {
        out.member( "needs" );
        who.store_needs_state( out );
    }
    if( state.tracks_body ) {
        out.member( "body" );
        who.store_turn_state( out );
        out.member( "practice" );
        const bool learned = state.tracks_dialogue || state.tracks_item_use || state.tracks_walking ||
                             ( state.tracks_crafting &&
                               ( !craft ||
                                 craft->waiting_for() == "repeat" || ( craft->target() &&
                                     craft->target()->get_craft_results().stage >= craft_completion_stage::byproducts ) ) );
        who.store_practice_state( out, learned );
        out.member( "missions" );
        write_mission_view( out, who );
    }
    if( state.tracks_dialogue || state.tracks_item_use || state.tracks_walking ) {
        out.member( "lua_character_state", who.lua_character_state );
    }
    if( state.tracks_dialogue ) {
        out.member( "radio_contacts" );
        write_radio_contacts( out, who );
    }
    if( state.tracks_dialogue || state.tracks_item_use ) {
        out.member( "casting_state" );
        who.magic->store_casting_state( out );
    }
    out.member( "combat" );
    *out.get_stream() << combat;
    out.set_need_separator();
    out.end_object();
    return stream.str();
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
