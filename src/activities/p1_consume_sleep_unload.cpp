#include "activities/activity_actor.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/systems/spell_casting_choice.h"
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "activities/activity_actor_definitions.h"
#include "activities/activity_item_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/items/contents_change_handler.h"
#include "domains/systems/coordinates.h"
#include "sim/world/choice_session.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/json.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/character/world_ui_session.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_water.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

static const activity_id ACT_CONSUME( "ACT_CONSUME" );
static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );
static const ammotype ammo_plutonium( "plutonium" );
static const efftype_id effect_sleep( "sleep" );
static const move_mode_id move_mode_prone( "prone" );
static const move_mode_id move_mode_walk( "walk" );

consume_activity_actor consume_activity_actor::client_view( bool reprompt )
{
    consume_activity_actor actor( item_location::nowhere, reprompt );
    actor.view_only = true;
    return actor;
}

bool consume_activity_actor::consumes_vehicle_water() const
{
    return is_vehicle_liquid_source( owned_source );
}

std::optional<tripoint_abs_ms> consume_activity_actor::ground_source() const
{
    return server_owned && owned_source.kind == "map" ?
           std::make_optional( owned_source.position ) : std::nullopt;
}

bool consume_activity_actor::prepare_owned_turn( Character &who )
{
    map &here = target_map( who );
    consume_location = consumes_vehicle_water() ?
                       resolve_vehicle_water_source( who, here, owned_source, vehicle_owner ) :
                       resolve_item_source( who, here, owned_source );
    return owned_consumption_allowed( who, consume_location, allow_consequences, allow_theft );
}

void consume_activity_actor::do_turn( player_activity &, Character &who )
{
    if( view_only && who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
        who.world()->mp_hooks()->client_step_inventory_activity( *who.world() );
    }
}

bool consume_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character & ) const
{
    const consume_activity_actor &c_actor = static_cast<const consume_activity_actor &>( other );
    if( view_only || c_actor.view_only || server_owned != c_actor.server_owned ||
        was_canceled != c_actor.was_canceled ) {
        return false;
    }
    if( server_owned ) {
        return consume_location == c_actor.consume_location &&
               allow_consequences == c_actor.allow_consequences &&
               allow_theft == c_actor.allow_theft &&
               vehicle_owner == c_actor.vehicle_owner &&
               owned_source.kind == c_actor.owned_source.kind &&
               owned_source.position == c_actor.owned_source.position &&
               owned_source.path == c_actor.owned_source.path &&
               owned_source.vehicle == c_actor.owned_source.vehicle &&
               owned_source.cargo == c_actor.owned_source.cargo;
    }
    return consume_location == c_actor.consume_location &&
           ( consume_location ||
             ccb::domains::items::same_snapshot( consume_item, c_actor.consume_item ) );
}

void consume_activity_actor::start( player_activity &act, Character &who )
{
    if( view_only ) {
        act.moves_left = act.moves_total = 1;
        return;
    }
    if( server_owned ) {
        if( owned_source.kind.empty() ) {
            owned_source = capture_item_source( who, consume_location );
        }
        if( !prepare_owned_turn( who ) ) {
            act.set_to_null();
            return;
        }
    }
    const item *target = consume_location ? &*consume_location :
                         !consume_item.is_null() ? &consume_item : nullptr;
    const bool allowed = target && ( server_owned ||
                                     ( ground_continuation && allow_consequences ? ccb::domains::character::can_eat( who,  *target ) :
                                       ccb::domains::character::will_eat( who,  *target,
                                               ( who.world() != nullptr && &who == who.world()->primary_avatar() ) &&
                                               !ground_continuation ) ).success() );
    if( !allowed ) {
        was_canceled = true;
        if( !target ) {
            reprompt_consume_menu = false;
        }
        if( who.world() != nullptr && &who == who.world()->primary_avatar() ) {
            ccb::domains::character::world_ui_session( *who.world() ).clear_consume_menu();
        }
    }
    act.moves_total = was_canceled ? 0 : to_moves<int>( ccb::domains::character::get_consume_time( who,
                      *target ) );
    act.moves_left = act.moves_total;
}

void consume_activity_actor::finish( player_activity &act, Character &who )
{
    if( view_only ) {
        return;
    }
    if( server_owned && !prepare_owned_turn( who ) ) {
        who.cancel_activity();
        return;
    }
    act.interruptable = false;
    const std::uint64_t identity = act.identity_generation();
    const safe_reference<Creature> lifetime = who.get_safe_reference();
    // Consumption callbacks can replace this activity. Keep all subsequent
    // inputs outside the actor before invoking the native operation.
    item_location location = consume_location;
    item temporary = consume_item;
    const bool owned = server_owned;
    const bool reprompt = reprompt_consume_menu;
    const auto ground = ground_continuation;
    map &here = target_map( who );
    const auto context = ground ? ccb::domains::maps::get_context_reference(
                             here ) : safe_reference<map>();
    bool consumed_ground_food = false;
    if( !was_canceled ) {
        if( location && consumes_vehicle_water() ) {
            drink_vehicle_liquid( who, here, location );
        } else if( location ) {
            ccb::domains::character::consume( who,  location, /*force=*/true, owned );
        } else if( !temporary.is_null() ) {
            consumed_ground_food = ccb::domains::character::consume( who,
                                   temporary, /*force=*/true ) != trinary::NONE;
        }
    }
    if( !lifetime ) {
        return;
    }
    if( act.id() == ACT_CONSUME && act.identity_generation() == identity ) {
        act.set_to_null();
        if( ground && consumed_ground_food && context && !who.is_dead_state() ) {
            start_ground_food( who, here, &*ground );
        }
    }
    if( ground ) {
        return;
    }
    if( ( who.world() == nullptr || &who != who.world()->primary_avatar() ) || owned ) {
        return;
    }
    auto &ui = ccb::domains::character::world_ui_session( *who.world() );
    if( act.id() == ACT_FIRSTAID && location ) {
        ui.consume_selected_items = { location };
    }
    if( !avatar_action::eat_here( who ) && reprompt ) {
        ui.reopen_consume_menu = true;
    }
}

void consume_activity_actor::canceled( player_activity &, Character &who )
{
    if( view_only && who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
        who.world()->mp_hooks()->client_cancel_inventory_activity( *who.world() );
    }
    if( who.world() != nullptr && &who == who.world()->primary_avatar() ) {
        ccb::domains::character::world_ui_session( *who.world() ).clear_consume_menu();
    }
}

void consume_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "server_owned", server_owned );
    jsout.member( "view_only", view_only );
    jsout.member( "allow_consequences", allow_consequences );
    jsout.member( "allow_theft", allow_theft );
    if( server_owned ) {
        jsout.member( "owned_source", owned_source );
        if( vehicle_owner ) {
            jsout.member( "vehicle_owner", *vehicle_owner );
        }
    } else if( !view_only ) {
        jsout.member( "consume_location", consume_location );
        jsout.member( "consume_item", consume_item );
        if( ground_continuation ) {
            jsout.member( "ground_continuation", *ground_continuation );
        }
    }
    jsout.member( "canceled", was_canceled );
    jsout.member( "reprompt_consume_menu", reprompt_consume_menu );

    jsout.end_object();
}

std::unique_ptr<activity_actor> consume_activity_actor::deserialize( JsonValue &jsin )
{
    item_location null;
    consume_activity_actor actor( null );

    JsonObject data = jsin.get_object();

    data.read( "server_owned", actor.server_owned );
    data.read( "view_only", actor.view_only );
    data.read( "allow_consequences", actor.allow_consequences );
    data.read( "allow_theft", actor.allow_theft );
    data.read( "owned_source", actor.owned_source );
    data.read( "vehicle_owner", actor.vehicle_owner );
    data.read( "consume_location", actor.consume_location );
    data.read( "consume_item", actor.consume_item );
    if( data.has_object( "ground_continuation" ) ) {
        actor.ground_continuation.emplace();
        data.read( "ground_continuation", *actor.ground_continuation, true );
    }
    data.read( "canceled", actor.was_canceled );
    if( data.has_member( "reprompt_consume_menu" ) ) {
        data.read( "reprompt_consume_menu", actor.reprompt_consume_menu );
    }
    //Remove obsolete reads after 0.J
    std::vector<int> obsolete_consume_menu_selections;
    std::vector < item_location > obsolete_cconsume_menu_selected_items;
    std::string obsolete_cconsume_menu_filter;
    activity_id obsolete_type;
    data.read( "consume_menu_selections", obsolete_consume_menu_selections );
    data.read( "consume_menu_selected_items", obsolete_cconsume_menu_selected_items );
    data.read( "consume_menu_filter", obsolete_cconsume_menu_filter );
    data.read( "type", obsolete_type );

    return actor.clone();
}

void try_sleep_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = to_moves<int>( duration );
    act.moves_left = act.moves_total;
    const character_action_guard lifetime( who );
    const auto identity = act.identity_generation();
    if( who.world() != nullptr && who.world()->events() != nullptr ) {
        who.world()->events()->send<event_type::character_attempt_to_fall_asleep>( who.getID() );
    }
    if( !lifetime || act.identity_generation() != identity ) {
        return;
    }
    who.set_movement_mode( move_mode_prone );
    if( lifetime ) {
        who.add_msg_if_player( _( "You lie down preparing to fall asleep." ) );
    }
}

void try_sleep_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( who.has_effect( effect_sleep ) ) {
        return;
    }
    if( ccb::domains::character::can_sleep( who ) ) {
        const character_action_guard lifetime( who );
        who.fall_asleep(); // calls act.set_to_null()
        if( lifetime && !who.has_effect( effect_sleep ) ) {
            // Character can potentially have immunity for 'effect_sleep'
            who.add_msg_if_player(
                _( "You feel you should've fallen asleep by now, but somehow you're still awake." ) );
        }
        return;
    }
    if( ccb::sim::random::chance( who.world(),  1000 ) ) {
        who.add_msg_if_player( _( "You toss and turn…" ) );
    }
    if( calendar::once_every( who.world(), 30_minutes ) ) {
        query_keep_trying( act, who );
    }
}

void try_sleep_activity_actor::finish( player_activity &act, Character &who )
{
    act.set_to_null();
    if( !who.has_effect( effect_sleep ) ) {
        who.add_msg_if_player( _( "You try to sleep, but can't." ) );
    }
    who.set_movement_mode( move_mode_walk );
}

void try_sleep_activity_actor::canceled( player_activity &, Character &who )
{
    if( ccb::domains::character::movement_mode_is( who,  move_mode_prone ) ) {
        who.set_movement_mode( move_mode_walk );
    }
}

void try_sleep_activity_actor::query_keep_trying( player_activity &act, Character &who )
{
    if( disable_query || who.world() == nullptr || &who != who.world()->primary_avatar() ) {
        return;
    }

    const std::vector<ccb::protocol::ChoiceOption> options = {
        { "stop", _( "Stop trying to fall asleep and get up." ), true },
        { "continue", _( "Continue trying to fall asleep." ), true },
        { "continue_always", _( "Continue trying to fall asleep and don't ask again." ), true }
    };
    const std::optional<ccb::protocol::ChoiceAnswer> ans = ccb::sim::ChoiceSession::consume_active(
                who.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "activity::keep_trying_sleep",
                    _( "You have trouble sleeping, keep trying?" ), options ) );
    if( !ans ) {
        if( ccb::sim::active_choice_session( who.world() ) != nullptr &&
            ccb::sim::active_choice_session( who.world() )->has_pending_choice() ) {
            return;
        }
        act.set_to_null();
        who.set_movement_mode( move_mode_walk );
        return;
    }
    if( ans->cancelled || ans->selected_id == "stop" ) {
        act.set_to_null();
        who.set_movement_mode( move_mode_walk );
    } else if( ans->selected_id == "continue_always" ) {
        disable_query = true;
    }
}

void try_sleep_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "disable_query", disable_query );
    jsout.member( "duration", duration );

    jsout.end_object();
}

std::unique_ptr<activity_actor> try_sleep_activity_actor::deserialize( JsonValue &jsin )
{
    try_sleep_activity_actor actor = try_sleep_activity_actor( 0_seconds );

    JsonObject data = jsin.get_object();

    data.read( "disable_query", actor.disable_query );
    data.read( "duration", actor.duration );

    return actor.clone();
}

unload_activity_actor unload_activity_actor::client_view()
{
    unload_activity_actor actor( 1, item_location::nowhere );
    actor.view_only = true;
    return actor;
}

void unload_activity_actor::do_turn( player_activity &, Character &who )
{
    if( view_only && who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
        who.world()->mp_hooks()->client_step_inventory_activity( *who.world() );
    }
}

void unload_activity_actor::canceled( player_activity &, Character &who )
{
    if( view_only && who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
        who.world()->mp_hooks()->client_cancel_inventory_activity( *who.world() );
    }
}

item_location unload_activity_actor::unload_target( Character &who ) const
{
    return is_server_owned() ? resolve_item_source( who, target_map( who ), owned_source ) : target;
}

void unload_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_left = moves_total;
    act.moves_total = moves_total;
    if( is_server_owned() ) {
        owned_source = capture_item_source( who, target );
    }
}

void unload_activity_actor::finish( player_activity &act, Character &who )
{
    item_location target_copy = unload_target( who );
    const unload_liquid_choices choices_copy = liquid_choices;
    const std::size_t backlog_before = who.mind().backlog.size();
    const activity_id prev_id = act.id();
    if( target_copy ) {
        unload( who, target_copy, choices_copy );
    }
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( who.world() );
    if( cs != nullptr && cs->has_pending_choice() ) {
        return;
    }
    const bool replaced = who.mind().activity && who.mind().activity.id() != prev_id;
    if( replaced && who.mind().backlog.size() > backlog_before ) {
        who.mind().backlog.pop_front();
    } else if( !replaced ) {
        act.set_to_null();
    }
}

namespace
{
bool unload_gun_chamber( Character &who, item &it, const unload_liquid_choices &choices )
{
    if( !it.is_gun() ) {
        return false;
    }
    bool unloaded = false;
    if( ccb::domains::items::has_spent_chamber_casing( it ) ) {
        const itype_id spent = ccb::domains::items::spent_chamber_ammo_id( it );
        ccb::domains::items::set_spent_chamber_casing( it, itype_id::NULL_ID() );
        if( !spent.is_null() && spent->ammo && spent->ammo->casing ) {
            item casing( *spent->ammo->casing );
            who.i_add_or_drop( casing );
        }
        unloaded = true;
    }
    if( ccb::domains::items::has_chamber_round( it ) ) {
        const itype_id ch = ccb::domains::items::chambered_ammo_id( it );
        item round( ch, calendar::now( who.world() ), 1 );
        if( it.is_filthy() ) {
            round.set_flag( flag_FILTHY );
        }
        if( receive_unloaded_item( who, round, it, nullptr, choices ) ) {
            ccb::domains::items::set_chambered_ammo( it, itype_id::NULL_ID() );
            unloaded = true;
        }
    }
    return unloaded;
}
} // namespace

void unload_activity_actor::unload( Character &who, item_location &target,
                                    const unload_liquid_choices &choices )
{
    if( !target ) {
        return;
    }
    int qty = 0;
    item &it = *target.get_item();
    bool actually_unloaded = false;
    const bool can_hold_legacy_plutonium = ( it.is_tool() || it.is_gun() || it.is_magazine() ) &&
                                           ccb::domains::items::ammo_capacity( it, ammo_plutonium, false,
                                                   who.world() ) > 0;

    if( it.is_container() ) {
        contents_change_handler handler;
        bool changed = false;

        for( pocket_type ptype : {
                 pocket_type::CONTAINER,
                 pocket_type::MAGAZINE_WELL,
                 pocket_type::MAGAZINE
             } ) {

            for( item *contained : it.all_items_top( ptype, true ) ) {
                int old_charges = contained->charges;
                ccb::domains::items::normalize_plutonium_fuel( *( contained ),  can_hold_legacy_plutonium );
                const bool consumed = receive_unloaded_item( who, *contained, it, contained, choices );
                if( consumed || contained->charges != old_charges ) {
                    changed = true;
                    handler.unseal_pocket_containing( item_location( target, contained ) );
                }
                if( consumed ) {
                    it.remove_item( *contained );
                }
                const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( who.world() );
                if( cs != nullptr && cs->has_pending_choice() ) {
                    if( changed ) {
                        it.on_contents_changed();
                        who.invalidate_weight_carried_cache();
                    }
                    return;
                }
            }

            if( changed ) {
                it.on_contents_changed();
                who.invalidate_weight_carried_cache();
                handler.handle_by( who );
                // Warning: the above call to `contents_change_handler::handle_by` will
                // call `Character::handle_contents_changed`, which might invalidate items
                // and item_locations. See description for `::handle_contents_changed`
                // in character.h .
                // Therefore, it is important that we don't use `target` or `it` after here.
                break;
            }
        }

        return;
    }

    if( unload_gun_chamber( who, it, choices ) ) {
        actually_unloaded = true;
    }

    std::vector<item *> remove_contained;
    for( item *contained : it.all_items_top() ) {
        ccb::domains::items::normalize_plutonium_fuel( *( contained ),  can_hold_legacy_plutonium );
        const int before = contained->charges;
        const bool consumed = receive_unloaded_item( who, *contained, it, contained, choices );
        if( consumed || contained->charges != before ) {
            qty += consumed ? before : before - contained->charges;
            actually_unloaded = true;
        }
        if( consumed ) {
            remove_contained.push_back( contained );
        }
    }
    // remove the ammo leads in the belt
    for( item *remove : remove_contained ) {
        it.remove_item( *remove );
        actually_unloaded = true;
    }
    if( actually_unloaded ) {
        it.on_contents_changed();
        who.invalidate_weight_carried_cache();
    }

    // remove the belt linkage
    if( ccb::domains::items::is_ammo_belt( it ) ) {
        if( it.type->magazine->linkage ) {
            item link( *it.type->magazine->linkage, calendar::now( who.world() ), qty );
            if( ccb::domains::character::add_or_drop_with_msg( who,  link, true ) ) {
                actually_unloaded = true;
            }
        }
        if( actually_unloaded ) {
            who.add_msg_if_player( _( "You disassemble your %s." ), it.tname() );
        }
    } else if( actually_unloaded ) {
        who.add_msg_if_player( _( "You unload your %s." ), it.tname() );
    }

    if( it.has_flag( flag_MAG_DESTROY ) && it.ammo_remaining( ) == 0 ) {
        target.remove_item();
    }

    who.body_state().recoil = MAX_RECOIL;
}

void unload_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves_total", moves_total );
    if( is_server_owned() ) {
        jsout.member( "owned_source", owned_source );
    } else {
        jsout.member( "target", target );
    }
    jsout.member( "liquid_choices", liquid_choices );
    jsout.member( "view_only", view_only );

    jsout.end_object();
}

std::unique_ptr<activity_actor> unload_activity_actor::deserialize( JsonValue &jsin )
{
    unload_activity_actor actor = unload_activity_actor( 0, item_location::nowhere );

    JsonObject data = jsin.get_object();

    data.read( "moves_total", actor.moves_total );
    data.read( "target", actor.target );
    data.read( "liquid_choices", actor.liquid_choices );
    data.read( "owned_source", actor.owned_source );
    data.read( "view_only", actor.view_only );

    return actor.clone();
}

