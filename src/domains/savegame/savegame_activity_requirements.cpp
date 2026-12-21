#include "domains/savegame/savegame_internal.h"

#include <climits>
#include <set>
#include <string>
#include <vector>

#include "activities/fill_liquid_activity.h"
#include "activities/repair_item_activity.h"
#include "activities/travel_activity.h"
#include "activities/activity_actor.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/activity_type.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/type_id.h"
#include "sim/world/world_runtime.h"

static const activity_id ACT_FILL_LIQUID( "ACT_FILL_LIQUID" );
static const activity_id ACT_MIGRATION_CANCEL( "ACT_MIGRATION_CANCEL" );
static const activity_id ACT_REPAIR_ITEM( "ACT_REPAIR_ITEM" );
static const activity_id ACT_TRAVELLING( "ACT_TRAVELLING" );

// TODO: investigate serializing other members of the Creature class hierarchy
static void serialize( const weak_ptr_fast<monster> &obj, JsonOut &jsout )
{
    if( const auto monster_ptr = obj.lock() ) {
        jsout.start_object();

        jsout.member( "monster_at", monster_ptr->pos_abs() );
        // TODO: if monsters/Creatures ever get unique ids,
        // create a differently named member, e.g.
        //     jsout.member("unique_id", monster_ptr->getID());
        jsout.end_object();
    } else {
        // Monster went away. It's up the activity handler to detect this.
        jsout.write_null();
    }
}

static void deserialize( weak_ptr_fast<monster> &obj, const JsonObject &data )
{
    data.allow_omitted_members();
    tripoint_abs_ms temp_pos;

    obj.reset();
    if( data.read( "monster_at", temp_pos ) ) {
        ccb::sim::WorldRuntime *const world = data.world();
        creature_tracker *const creatures = world != nullptr ? world->creatures() : nullptr;
        const auto monp = creatures != nullptr ? creatures->find( temp_pos ) : nullptr;

        if( monp == nullptr ) {
            debugmsg( "no monster found at %s", temp_pos.to_string_writable() );
            return;
        }

        obj = monp;
    }

    // TODO: if monsters/Creatures ever get unique ids,
    // look for a differently named member, e.g.
    //     data.read( "unique_id", unique_id );
    //     obj = id_registry->from_id( unique_id );
    //    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
///// player_activity.h

void player_activity::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "type", type );

    if( !type.is_null() ) {
        json.member( "execution", static_cast<int>( execution_ ) );
        json.member( "actor", actor );
        json.member( "moves_total", moves_total );
        json.member( "moves_left", moves_left );
        json.member( "interruptable", interruptable );
        json.member( "interruptable_with_kb", interruptable_with_kb );
        json.member( "index", index );
        json.member( "position", position );
        json.member( "coords", coords );
        json.member( "coord_set", coord_set );
        json.member( "name", name );
        json.member( "targets", targets );
        json.member( "placement", placement );
        json.member( "relative_placement", relative_placement );
        json.member( "values", values );
        json.member( "str_values", str_values );
        json.member( "auto_resume", auto_resume );
        json.member( "monsters", monsters );
    }
    json.end_object();
}

void player_activity::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    const int execution = data.get_int( "execution", 0 );
    if( execution < 0 || execution > static_cast<int>( activity_execution::presentation ) ) {
        data.throw_error_at( "execution", "Invalid activity execution owner" );
    }
    execution_ = static_cast<activity_execution>( execution );
    std::string tmptype;
    int tmppos = 0;

    bool is_obsolete = false;
    std::set<std::string> obs_activities {
        "ACT_PICKUP_MENU", // Remove after 0.I
        "ACT_VIEW_RECIPE", // Remove after 0.I
        "ACT_ADV_INVENTORY", // Remove after 0.I
        "ACT_EAT_MENU", // Remove after 0.J
        "ACT_CONSUME_FOOD_MENU", // Remove after 0.J
        "ACT_CONSUME_DRINK_MENU", // Remove after 0.J
        "ACT_CONSUME_MEDS_MENU", // Remove after 0.J
        "ACT_ARMOR_LAYERS", // Remove after 0.J
        "ACT_TRAIN_TEACHER", // Remove after 0.J
        "ACT_TIDY_UP", // Remove after 0.J
        "ACT_FERTILIZE_PLOT" // Remove after 0.J
    };
    if( !data.read( "type", tmptype ) ) {
        // Then it's a legacy save.
        int tmp_type_legacy = data.get_int( "type" );
        deserialize_legacy_type( tmp_type_legacy, type );
    } else if( !obs_activities.count( tmptype ) ) {
        type = activity_id( tmptype );
    } else {
        is_obsolete = true;
    }

    if( type.is_null() ) {
        return;
    }

    const bool has_actor = activity_actors::deserialize_functions.find( type ) !=
                           activity_actors::deserialize_functions.end();
    const bool missing_actor = data.has_null( "actor" ) || !data.has_member( "actor" );
    const bool convertible_legacy = type == ACT_FILL_LIQUID || type == ACT_REPAIR_ITEM ||
                                    type == ACT_TRAVELLING;

    // Handle migration of pre-activity_actor activities
    // ACT_MIGRATION_CANCEL will clear the backlog and reset npc state
    // this may cause inconvenience but should avoid any lasting damage to npcs
    if( is_obsolete || ( has_actor && !convertible_legacy && missing_actor ) ) {
        actor = std::make_unique<migration_cancel_activity_actor>( type );
        type = ACT_MIGRATION_CANCEL;
    } else if( !missing_actor ) {
        data.read( "actor", actor );
    }

    if( !data.read( "position", tmppos ) ) {
        tmppos = INT_MIN;  // If loading a save before position existed, hope.
    }

    data.read( "moves_total", moves_total );
    data.read( "moves_left", moves_left );
    data.read( "interruptable", interruptable );
    data.read( "interruptable_with_kb", interruptable_with_kb );
    data.read( "index", index );
    position = tmppos;
    data.read( "coords", coords );
    data.read( "coord_set", coord_set );
    data.read( "name", name );
    data.read( "targets", targets );
    data.read( "placement", placement );
    data.read( "relative_placement", relative_placement );
    values = data.get_int_array( "values" );
    str_values = data.get_string_array( "str_values" );
    data.read( "auto_resume", auto_resume );
    data.read( "monsters", monsters );

    if( convertible_legacy && !actor ) {
        if( type == ACT_FILL_LIQUID ) {
            actor = fill_liquid_activity_actor::from_legacy_activity( *this );
        } else if( type == ACT_REPAIR_ITEM ) {
            actor = repair_item_activity_actor::from_legacy_activity( *this );
        } else if( type == ACT_TRAVELLING ) {
            actor = std::make_unique<travel_activity_actor>();
        }
    }

}

static void serialize( const tool_comp &value, JsonOut &jsout )
{
    jsout.start_object();

    jsout.member( "type", value.type );
    jsout.member( "count", value.count );
    jsout.member( "recoverable", value.recoverable );

    jsout.end_object();
}

static void deserialize( tool_comp &value, const JsonObject &jo )
{
    jo.allow_omitted_members();
    jo.read( "type", value.type );
    jo.read( "count", value.count );
    jo.read( "recoverable", value.recoverable );
}

static void serialize( const quality_requirement &value, JsonOut &jsout )
{
    jsout.start_object();

    jsout.member( "type", value.type );
    jsout.member( "count", value.count );
    jsout.member( "level", value.level );

    jsout.end_object();
}

static void deserialize( quality_requirement &value, const JsonObject &jo )
{
    jo.allow_omitted_members();
    jo.read( "type", value.type );
    jo.read( "count", value.count );
    jo.read( "level", value.level );
}

////////////////////////////////////////////////////////////////////////////////////////////////////
///// requirements.h
void requirement_data::serialize( JsonOut &json ) const
{
    json.start_object();

    if( !is_null() ) {
        json.member( "blacklisted", blacklisted );
        json.member( "req_comps_total", components );
        json.member( "tool_comps_total", tools );
        json.member( "quality_comps_total", qualities );
    }
    json.end_object();
}

void requirement_data::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();

    data.read( "blacklisted", blacklisted );

    data.read( "req_comps_total", components );
    data.read( "tool_comps_total", tools );
    data.read( "quality_comps_total", qualities );
}
