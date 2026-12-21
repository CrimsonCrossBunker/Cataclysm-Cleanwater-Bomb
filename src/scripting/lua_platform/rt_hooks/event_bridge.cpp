#include "scripting/lua_platform/rt_hooks/impl.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_creatures.h"
#include "scripting/lua_platform/lua_platform_missions.h"
#include "domains/computer/computer.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster_uid.h"
#include "domains/vehicles/vehicle_uid.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::detail
{

int current_platform_event_dispatch_depth( const ccb::sim::WorldRuntime *const world ) noexcept
{
    if( world != nullptr ) {
        return world->transient_state().platform_event_dispatch_depth;
    }
    int max_depth = 0;
    for( const std::shared_ptr<runtime> &owner : active_runtime_values() ) {
        if( owner ) {
            max_depth = std::max( max_depth, owner->mapgen_dispatch_depth );
        }
    }
    return max_depth;
}

platform_event_dispatch_scope::platform_event_dispatch_scope(
    ccb::sim::WorldRuntime *const world ) noexcept
    : world_( world )
{
    if( world_ != nullptr ) {
        ++world_->transient_state().platform_event_dispatch_depth;
    } else {
        tracked_runtimes_ = true;
        for( const std::shared_ptr<runtime> &owner : active_runtime_values() ) {
            if( owner ) {
                ++owner->mapgen_dispatch_depth;
            }
        }
    }
}

platform_event_dispatch_scope::~platform_event_dispatch_scope()
{
    if( world_ != nullptr ) {
        --world_->transient_state().platform_event_dispatch_depth;
    } else if( tracked_runtimes_ ) {
        for( const std::shared_ptr<runtime> &owner : active_runtime_values() ) {
            if( owner && owner->mapgen_dispatch_depth > 0 ) {
                --owner->mapgen_dispatch_depth;
            }
        }
    }
}

void require_live_runtime( const std::weak_ptr<runtime> &weak,
                           const std::string_view api_name )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    if( !owner || !owner->world_is_ready ) {
        throw std::runtime_error( std::string( api_name ) +
                                  " is only available after world_ready" );
    }
}

bool runtime_callback_is_active( const std::weak_ptr<runtime> &weak )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    return owner && owner->world_is_ready && owner->callback_depth > 0;
}

void report_callback_error( const runtime &owner, std::string_view handler,
                            const sol::protected_function_result &result,
                            const std::string_view context )
{
    const sol::error error = result;
    std::string message = "Lua-first handler '" + owner.mod_id + ":" +
                          std::string( handler ) + "'";
    if( !context.empty() ) {
        message += " [" + std::string( context ) + "]";
    }
    message += " failed: ";
    message += error.what();
    DebugLog( D_ERROR, D_MAIN ) << message;
    ccb::sim::messages::push( owner.world_runtime, m_bad, message );
}

static sol::object platform_callback_entity_to_lua(
    runtime &owner, const cata::lua_platform::native_callback_entity &entity )
{
    sol::state_view lua( owner.lua->lua_state() );
    switch( entity.kind() ) {
        case cata::lua_platform::native_callback_entity_kind::creature: {
            const safe_reference<Creature> reference = entity.creature_reference();
            Creature *value = reference.get();
            return value == nullptr ?
                   sol::make_object( lua, sol::lua_nil ) :
                   sol::make_object( lua, platform_creature_handle( owner, *value ) );
        }
        case cata::lua_platform::native_callback_entity_kind::item: {
            const safe_reference<item> reference = entity.item_reference();
            item *value = reference.get();
            if( value == nullptr ) {
                return sol::make_object( lua, sol::lua_nil );
            }
            return sol::make_object( lua, cata::lua_platform::game_handle::from_item(
            *value, {
                "platform_callback_item", value->uid().get_value(),
                0, 0, 0, {}
            }, owner.handle_runtime(), runtime_world_generation_storage() ) );
        }
        case cata::lua_platform::native_callback_entity_kind::vehicle: {
            const safe_reference<vehicle> reference = entity.vehicle_reference();
            vehicle *value = reference.get();
            if( value == nullptr ) {
                return sol::make_object( lua, sol::lua_nil );
            }
            const tripoint_abs_ms position = value->pos_abs();
            return sol::make_object( lua, cata::lua_platform::game_handle::from_vehicle(
            *value, {
                "platform_callback_vehicle", 0,
                position.x(), position.y(), position.z(), {}
            }, owner.handle_runtime(), runtime_world_generation_storage() ) );
        }
        case cata::lua_platform::native_callback_entity_kind::none:
            return sol::make_object( lua, sol::lua_nil );
    }
    return sol::make_object( lua, sol::lua_nil );
}

static void attach_computer_talker_handle(
    sol::state_view lua, sol::table &snapshot, runtime &owner,
    computer *const comp, const tripoint_abs_ms &pos )
{
    if( comp == nullptr ) {
        return;
    }
    sol::table mt = lua.create_table();
    mt["__ccb_handle"] = cata::lua_platform::game_handle::from_computer(
    *comp, {
        "computer", 0, pos.x(), pos.y(), pos.z(), {}
    }, owner.handle_runtime(), runtime_world_generation_storage() );
    snapshot[sol::metatable_key] = std::move( mt );
}

sol::object platform_callback_talker_to_lua(
    runtime &owner, const cata::lua_platform::native_callback_talker &talker )
{
    sol::state_view lua( owner.lua->lua_state() );
    if( talker.entity ) {
        return platform_callback_entity_to_lua( owner, *talker.entity );
    }
    sol::table snapshot = owner.lua->create_table();
    snapshot["kind"] = talker.kind;
    snapshot["name"] = talker.name;
    sol::table position = owner.lua->create_table();
    position["coordinate_space"] = talker.coordinate_space;
    position["x"] = talker.pos.x();
    position["y"] = talker.pos.y();
    position["z"] = talker.pos.z();
    snapshot["position"] = std::move( position );
    attach_computer_talker_handle(
        lua, snapshot, owner, talker.computer_ref.get(), talker.pos );
    return sol::make_object( lua, std::move( snapshot ) );
}

Character *platform_event_character( const ccb::sim::WorldRuntime *world,
                                     const character_id &id )
{
    if( world == nullptr ) {
        return nullptr;
    }
    if( Character *player = world->primary_avatar() ) {
        if( player->getID() == id ) {
            return player;
        }
    }
    return world->creatures() != nullptr ? world->creatures()->find_npc( id ) : nullptr;
}

bool platform_event_contract_exists( const std::string_view name )
{
    if( name == "befor_installs_cbm" || name == "character_gender_changed" ) {
        return true;
    }
    for( int raw = 0; raw < static_cast<int>( event_type::num_event_types ); ++raw ) {
        if( io::enum_to_string( static_cast<event_type>( raw ) ) == name ) {
            return true;
        }
    }
    return false;
}

std::map<std::string, Character *> platform_event_characters(
    const ccb::sim::WorldRuntime *world,
    const cata::event &event )
{
    std::map<std::string, Character *> result;
    for( const auto &[name, value] : event.data() ) {
        if( value.type() != cata_variant_type::character_id ) {
            continue;
        }
        const character_id id = value.get<cata_variant_type::character_id>();
        if( Character *character = platform_event_character( world, id ) ) {
            result.emplace( name, character );
        }
    }
    return result;
}

const item *platform_event_item( const cata::event &event, const talker *item_actor )
{
    if( item_actor == nullptr ) {
        return nullptr;
    }
    // These native producers explicitly attach their semantic item_location as
    // the second talker.  Do not treat that position as a generic actor fallback.
    switch( event.type() ) {
        case event_type::character_wields_item:
        case event_type::character_wears_item:
        case event_type::character_takeoff_item:
        case event_type::character_armor_destroyed:
            break;
        default:
            return nullptr;
    }
    const item_location *location = item_actor->get_const_item();
    return location == nullptr ? nullptr : location->get_item();
}

sol::table event_to_lua( runtime &owner, const cata::event &event,
                         const std::map<std::string, Character *> &characters,
                         const item *event_item, const talker *speaker_actor,
                         const talker *interlocutor_actor,
                         const damage_event_participants *damage )
{
    std::optional<game_handle> damage_target;
    std::optional<game_handle> damage_source;
    bool damage_target_matches_id = false;
    if( damage ) {
        // Resolve participants before allocating Lua tables; a finalizer may
        // retire them, but the snapshots cannot bind to a new incarnation.
        if( Character *target = damage->target() ) {
            damage_target = platform_creature_handle( owner, *target );
            damage_target_matches_id = target->getID() == event.get<character_id>( "character" );
            if( Creature *source = damage->source() ) {
                damage_source = platform_creature_handle( owner, *source );
            }
        }
    }
    sol::table result = owner.lua->create_table();
    sol::table data = owner.lua->create_table();
    sol::table data_types = owner.lua->create_table();
    sol::table actors = owner.lua->create_table();
    result["type"] = io::enum_to_string( event.type() );
    result["turn"] = to_turn<std::int64_t>( event.time() );
    for( const auto &[name, value] : event.data() ) {
        switch( value.type() ) {
            case cata_variant_type::bool_:
                data[name] = value.get<cata_variant_type::bool_>();
                break;
            case cata_variant_type::int_:
                data[name] = value.get<cata_variant_type::int_>();
                break;
            case cata_variant_type::character_id: {
                const character_id id =
                    value.get<cata_variant_type::character_id>();
                data[name] = id.get_value();
                if( name == "character" && damage_target_matches_id ) {
                    actors[name] = *damage_target;
                } else {
                    const auto character = characters.find( name );
                    if( character != characters.end() ) {
                        const cata::lua_platform::game_handle handle = platform_creature_handle(
                                    owner, *character->second );
                        actors[name] = handle;
                    }
                }
            }
            break;
            case cata_variant_type::chrono_seconds:
                data[name] = value.get<cata_variant_type::chrono_seconds>().count();
                break;
            default:
                data[name] = value.get_string();
                break;
        }
        data_types[name] = io::enum_to_string( value.type() );
    }
    if( event_item != nullptr ) {
        actors["item"] = cata::lua_platform::game_handle::from_item(
        const_cast<item &>( *event_item ), {
            "platform_event_item", event_item->uid().get_value(), 0, 0, 0, {}
        }, owner.handle_runtime(), runtime_world_generation_storage() );
    }
    sol::table participants = owner.lua->create_table();
    const auto copy_participant = [&]( const char *role, const const_talker * actor ) {
        const Creature *creature = actor == nullptr ? nullptr : actor->get_const_creature();
        if( creature == nullptr ) {
            return;
        }
        sol::table snapshot = owner.lua->create_table();
        const std::optional<mtype_id> mon_type = creature->monster_type_id();
        snapshot["kind"] = cata::lua_platform::detail::creature_kind( *creature );
        snapshot["dead"] = creature->is_dead_state();
        snapshot["position"] = script_tripoint_coord::from_native(
                                   coords::origin::abs, coords::scale::map_square, creature->pos_abs().raw() );
        sol::table species = owner.lua->create_table();
        if( mon_type ) {
            for( const species_id &id : ( *mon_type )->species ) {
                species.add( id.str() );
            }
        }
        snapshot["species"] = std::move( species );
        participants[role] = std::move( snapshot );
    };
    copy_participant( "speaker", speaker_actor );
    copy_participant( "interlocutor", interlocutor_actor );
    result["participants"] = std::move( participants );
    // Some native events carry semantic participants only through the two
    // talkers supplied by the event bus.  Keep those participants under
    // explicit speaker/interlocutor names; never infer an avatar from
    // position or create compatibility aliases.
    if( speaker_actor != nullptr ) {
        actors["speaker"] = platform_talker_to_lua( owner, *speaker_actor );
        if( const Creature *creature = speaker_actor->get_const_creature() ) {
            actors["speaker"] = platform_creature_handle( owner, *creature );
        }
    }
    if( interlocutor_actor != nullptr ) {
        actors["interlocutor"] = platform_talker_to_lua( owner, *interlocutor_actor );
        if( const Creature *creature = interlocutor_actor->get_const_creature() ) {
            actors["interlocutor"] = platform_creature_handle( owner, *creature );
        }
    }
    if( damage_target ) {
        actors["speaker"] = *damage_target;
    }
    if( damage_source ) {
        actors["interlocutor"] = *damage_source;
    }
    result["data"] = std::move( data );
    result["data_types"] = std::move( data_types );
    result["actors"] = std::move( actors );
    return result;
}

bool dispatch_event_handler( runtime &owner, const std::string &name,
                             const std::string &handler_id, const sol::object &payload,
                             const bool cancellable, const bool explicit_character )
{
    if( owner.callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first event recursion limit reached for '"
                                    << owner.mod_id << ':' << name << "'";
        return true;
    }
    const auto handler = owner.handlers.find( handler_id );
    if( handler == owner.handlers.end() ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first event '" << name
                                    << "' references missing handler '"
                                    << owner.mod_id << ":" << handler_id << "'";
        return true;
    }
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( owner );
    if( explicit_character ) {
        // A missing explicit actor is not an actorless callback. Bind an
        // invalid handle so state.character fails instead of inheriting.
        owner.callback_character = game_handle{};
    }
    restore_on_out_of_scope restore_avatar_death( owner.avatar_death_callback );
    owner.avatar_death_callback = name == "avatar_death";
    if( payload.is<sol::table>() ) {
        const sol::optional<sol::table> actors = payload.as<sol::table>()["actors"];
        if( actors ) {
            const sol::optional<game_handle> character = ( *actors )["character"];
            if( character ) {
                owner.callback_character = *character;
            }
        }
    }
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( owner, handler_id, result, "event " + name );
        return true;
    }
    if( !cancellable || result.return_count() == 0 ) {
        return true;
    }
    const sol::object returned = result.get<sol::object>();
    if( returned.get_type() == sol::type::nil ) {
        return true;
    }
    if( returned.get_type() != sol::type::boolean ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first event '" << owner.mod_id << ':' << name
                                    << ':' << handler_id << "' must return boolean or nil; ignoring";
        return true;
    }
    return returned.as<bool>();
}

// Own the payload reference throughout callbacks that may mutate Lua state.
// NOLINTNEXTLINE(performance-unnecessary-value-param)
static void dispatch_event( runtime &owner, const std::string &name, sol::object payload )
{
    const auto subscription = owner.subscriptions.find( name );
    if( subscription == owner.subscriptions.end() ) {
        return;
    }
    if( owner.callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first event recursion limit reached for '"
                                    << owner.mod_id << ':' << name << "'";
        return;
    }
    const std::vector<std::string> handler_ids = subscription->second;
    for( const std::string &handler_id : handler_ids ) {
        dispatch_event_handler( owner, name, handler_id, payload );
    }
}

void dispatch_lifecycle( runtime &owner, const std::string &name,
                         const sol::optional<sol::table> &payload )
{
    sol::object argument = payload ? sol::make_object( *owner.lua, *payload ) :
                           sol::make_object( *owner.lua, sol::lua_nil );
    dispatch_event( owner, name, std::move( argument ) );
}

cata::lua_platform::game_handle platform_creature_handle( const runtime &owner,
        const Creature &creature )
{
    Creature &mutable_creature = const_cast<Creature &>( creature );
    const tripoint_abs_ms position = creature.pos_abs();
    cata::lua_platform::game_handle_locator locator;
    locator.scope = creature.script_actor_kind() == "avatar" ? "avatar" :
                    creature.script_actor_kind() == "npc" ? "npc" :
                    creature.has_multi_part_anatomy() ? "character" : "monster";
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    if( const std::optional<int> stable_id = creature.character_stable_id() ) {
        locator.stable_id = *stable_id;
    }
    return cata::lua_platform::game_handle::from_creature(
               mutable_creature, std::move( locator ), owner.handle_runtime(),
               runtime_world_generation_storage() );
}

item_locator_hint persistent_item_hint(
    const cata::lua_platform::game_handle_locator &stored )
{
    item_locator_hint result;
    const tripoint_abs_ms position( stored.x, stored.y, stored.z );
    if( stored.scope.find( "vehicle" ) != std::string::npos ) {
        vehicle_hint hint;
        hint.cargo_square = position;
        result.where = item_locator_hint::place::vehicle;
        result.location = hint;
    } else if( stored.scope.find( "map" ) != std::string::npos ) {
        result.where = item_locator_hint::place::map;
        result.location = position;
    }
    return result;
}

item_locator_hint persistent_task_item_hint( const persistent_task &task )
{
    return task.actor_item_hint ? persistent_item_hint( *task.actor_item_hint ) :
           item_locator_hint{};
}

cata::lua_platform::game_handle platform_item_handle(
    const runtime &owner, item_location &location,
    const cata::lua_platform::game_handle_locator &stored_hint )
{
    cata::lua_platform::game_handle_locator locator = stored_hint;
    const tripoint_abs_ms position = location.pos_abs();
    locator.stable_id = location->uid().get_value();
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    locator.path.clear();
    locator.owner_generation = 0;
    switch( location.where_recursive() ) {
        case item_location::type::character: {
            Character *carrier = location.carrier();
            locator.scope = carrier != nullptr && carrier->script_actor_kind() == "avatar" ?
                            "avatar_item" : "character_item";
            break;
        }
        case item_location::type::map:
            locator.scope = "map_item";
            break;
        case item_location::type::vehicle:
            locator.scope = "vehicle_item";
            break;
        case item_location::type::container:
        case item_location::type::invalid:
            locator.scope = "item";
            break;
    }
    return cata::lua_platform::game_handle::from_item(
               *location, std::move( locator ), owner.handle_runtime(),
               runtime_world_generation_storage() );
}

cata::lua_platform::game_handle platform_vehicle_handle(
    const runtime &owner, vehicle &value )
{
    const tripoint_abs_ms position = value.pos_abs();
    cata::lua_platform::game_handle_locator locator;
    locator.scope = "vehicle";
    locator.stable_id = value.uid().get_value();
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    return cata::lua_platform::game_handle::from_vehicle(
               value, std::move( locator ), owner.handle_runtime(),
               runtime_world_generation_storage() );
}

sol::object platform_talker_to_lua( runtime &owner, const const_talker &talker )
{
    constexpr std::size_t maximum_detached_participant_name_bytes = 256;
    sol::state_view lua( owner.lua->lua_state() );
    if( const Creature *creature = talker.get_const_creature() ) {
        return sol::make_object( lua, platform_creature_handle( owner, *creature ) );
    }
    if( const item_location *location = talker.get_const_item() ) {
        if( const item *value = location->get_item() ) {
            return sol::make_object( lua, cata::lua_platform::game_handle::from_item(
            const_cast<item &>( *value ), {
                "platform_callback_talker_item", value->uid().get_value(), 0, 0, 0, {}
            }, owner.handle_runtime(), runtime_world_generation_storage() ) );
        }
        return sol::make_object( lua, sol::lua_nil );
    }
    if( const vehicle *value = talker.get_const_vehicle() ) {
        const tripoint_abs_ms position = value->pos_abs();
        return sol::make_object( lua, cata::lua_platform::game_handle::from_vehicle(
        const_cast<vehicle &>( *value ), {
            "platform_callback_talker_vehicle", 0,
            position.x(), position.y(), position.z(), {}
        }, owner.handle_runtime(), runtime_world_generation_storage() ) );
    }

    sol::table snapshot = owner.lua->create_table();
    std::string kind = "talker";
    if( talker.get_const_computer() != nullptr ) {
        kind = "computer";
    } else if( talker.get_const_zone() != nullptr ) {
        kind = "zone";
    } else if( talker.disp_name().empty() ) {
        kind = "topic";
    }
    const std::string name = talker.disp_name();
    if( name.size() > maximum_detached_participant_name_bytes ||
        name.find( '\0' ) != std::string::npos ) {
        throw std::runtime_error(
            "dialogue participant snapshot name exceeds its native limit" );
    }
    snapshot["kind"] = std::move( kind );
    snapshot["name"] = name;
    const tripoint_abs_ms position = talker.pos_abs();
    sol::table position_value = owner.lua->create_table();
    position_value["coordinate_space"] = "abs_ms";
    position_value["x"] = position.x();
    position_value["y"] = position.y();
    position_value["z"] = position.z();
    snapshot["position"] = std::move( position_value );
    if( const computer *comp = talker.get_const_computer() ) {
        attach_computer_talker_handle(
            lua, snapshot, owner, const_cast<computer *>( comp ), position );
    }
    return sol::make_object( lua, std::move( snapshot ) );
}

static sol::object platform_callback_value_to_lua(
    runtime &owner, const cata::lua_platform::native_callback_value &value )
{
    sol::state_view lua( owner.lua->lua_state() );
    return std::visit( [&owner, lua]( const auto & entry ) -> sol::object {
        using value_type = std::decay_t<decltype( entry )>;
        if constexpr( std::is_same_v<value_type,
                      cata::lua_platform::native_callback_entity> )
        {
            return platform_callback_entity_to_lua( owner, entry );
        } else if constexpr( std::is_same_v<value_type,
                             cata::lua_platform::native_callback_point> )
        {
            sol::table point = owner.lua->create_table();
            point["coordinate_space"] = entry.coordinate_space;
            point["x"] = entry.pos.x();
            point["y"] = entry.pos.y();
            point["z"] = entry.pos.z();
            return sol::make_object( lua, std::move( point ) );
        } else if constexpr( std::is_same_v<value_type,
                             cata::lua_platform::native_callback_id> )
        {
            return sol::make_object( lua,
                                     cata::lua_platform::script_game_id( entry.kind, entry.value ) );
        } else if constexpr( std::is_same_v<value_type, std::vector<std::string>> )
        {
            sol::table strings = owner.lua->create_table();
            for( std::size_t index = 0; index < entry.size(); ++index ) {
                strings[index + 1] = entry[index];
            }
            return sol::make_object( lua, std::move( strings ) );
        } else if constexpr( std::is_same_v<value_type,
                             cata::lua_platform::native_callback_talker> )
        {
            return entry.present ? platform_callback_talker_to_lua( owner, entry ) :
                   sol::make_object( lua, sol::lua_nil );
        } else if constexpr( std::is_same_v<value_type,
                             cata::lua_platform::native_callback_mission> )
        {
            return sol::make_object( lua, cata::lua_platform::mission_token(
                                         entry.uid, entry.identity_generation,
                                         owner.handle_runtime(),
                                         runtime_world_generation_storage() ) );
        } else
        {
            return sol::make_object( lua, entry );
        }
    }, value.storage() );
}

sol::table platform_callback_payload(
    runtime &owner, const cata::lua_platform::native_callback_arguments &arguments )
{
    if( arguments.size() > 64 ) {
        throw std::invalid_argument( "Platform native hook payload exceeds 64 fields" );
    }
    sol::table result = owner.lua->create_table();
    std::set<std::string> names;
    for( const cata::lua_platform::native_callback_argument &argument : arguments ) {
        if( argument.name.empty() || argument.name.size() > 128 ||
            !names.insert( argument.name ).second ) {
            throw std::invalid_argument( "Platform native hook payload has an invalid field name" );
        }
        result[argument.name] = platform_callback_value_to_lua( owner, argument.value );
    }
    return result;
}

} // namespace cata::lua_platform::detail

#endif // CATA_ENABLE_LUA_PLATFORM
