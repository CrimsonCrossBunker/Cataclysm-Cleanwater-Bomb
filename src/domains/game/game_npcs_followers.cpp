#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_session_state.h"

#include <algorithm>
#include <cmath>
#include <list>
#include <numeric>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/combat/kill_tracker.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "protocol/command.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/map/power_network.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/scenario.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/systems/zzip.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/game/sim_world.h"

static const efftype_id effect_fake_common_cold( "fake_common_cold" );
static const efftype_id effect_fake_flu( "fake_flu" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_riding( "riding" );
static const faction_id faction_no_faction( "no_faction" );
static const faction_id faction_your_followers( "your_followers" );
static const npc_class_id NC_DOCTOR( "NC_DOCTOR" );
static const trait_id trait_NPC_STARTING_NPC( "NPC_STARTING_NPC" );
static const trait_id trait_NPC_STATIC_NPC( "NPC_STATIC_NPC" );

namespace ccb::domains::game
{

//Make any nearby overmap npcs active, and put them in the right location.
void load_npcs( ccb::sim::WorldRuntime &wr )
{
    map &here = wr.current_map();
    activate_npcs( wr, here, wr.overmaps()->get_npcs_near_player( HALF_MAPSIZE - 1 ) );
    ccb::internal::game_split::sim_world_ref( wr ).npcs_dirty = false;
}

void load_npcs( ccb::sim::WorldRuntime &wr, map *here )
{
    const int radius = here->getmapsize() / 2;
    const tripoint_abs_sm center = here->get_abs_sub() + point_rel_sm( radius, radius );
    const swap_map context( *here );
    overmapbuffer &omb = ( here != nullptr && here->world() && here->world()->overmaps() ) ?
                         *here->world()->overmaps() : *wr.overmaps();
    activate_npcs( wr, *here, omb.get_npcs_near( center, radius ) );
    if( here != nullptr && here->is_reality_bubble() ) {
        ccb::internal::game_split::sim_world_ref( wr ).npcs_dirty = false;
    }
}

void unload_creatures_outside_resident_maps( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &primary = sw.m;
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    if( hooks == nullptr ) {
        return;
    }
    const auto is_loaded = [&]( const tripoint_abs_sm &sm_pos ) {
        return hooks->loaded_map_at_sm(
                   wr, primary,
                   ccb::protocol::world_coord{ sm_pos.x(), sm_pos.y(), sm_pos.z() } ) != nullptr;
    };
    for( auto it = sw.critter_tracker->active_npc.begin(); it != sw.critter_tracker->active_npc.end(); ) {
        npc &actor = **it;
        if( actor.has_native_player_control() || is_loaded( actor.pos_abs_sm() ) ) {
            ++it;
        } else {
            actor.on_unload();
            it = sw.critter_tracker->active_npc.erase( it );
        }
    }
    for( monster &actor : all_monsters( wr ) ) {
        if( !is_loaded( actor.pos_abs_sm() ) ) {
            despawn_monster( wr, actor );
        }
    }
    sw.critter_tracker->invalidate_reachability_cache();
}

void activate_npcs( ccb::sim::WorldRuntime &wr, map &here,
                    const std::vector<shared_ptr_fast<npc>> &nearby )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    std::vector<shared_ptr_fast<npc>> just_added;
    for( const auto &temp : nearby ) {
        const tripoint_abs_sm sm_loc = temp->pos_abs_sm();
        // Placement may find a nearby alternative. Only start it in a
        // loaded submap of the view that activated this NPC.
        if( !here.has_loaded_submap( sm_loc ) || temp->has_companion_mission() ) {
            continue;
        }
        const character_id &id = temp->getID();
        const auto found = std::find_if( sw.critter_tracker->active_npc.begin(),
                                         sw.critter_tracker->active_npc.end(),
        [id]( const shared_ptr_fast<npc> &n ) {
            return n->getID() == id;
        } );
        if( found != sw.critter_tracker->active_npc.end() || temp->is_active() ) {
            continue;
        }

        add_msg_debug( debugmode::DF_NPC, "game::load_npcs: Spawning static NPC, %s %s",
                       here.get_abs_sub().to_string_writable(), sm_loc.to_string_writable() );
        temp->place_on_map( &here );
        if( !here.has_loaded_submap( temp->pos_abs_sm() ) ) {
            continue;
        }
        // In the rare case the npc was marked for death while
        // it was on the overmap. Kill it.
        if( temp->marked_for_death ) {
            temp->die( &here, nullptr );
        } else {
            sw.critter_tracker->active_npc.push_back( temp );
            just_added.push_back( temp );
        }
    }

    for( const auto &npc : just_added ) {
        npc->on_load( &here );
    }
}

void on_witness_theft( ccb::sim::WorldRuntime &wr, const item &target )
{
    on_witness_theft( wr, target, ccb::internal::game_split::sim_world_ref( wr ).u );
}

void on_witness_theft( ccb::sim::WorldRuntime &wr, const item &target, Character &p )
{
    const map &here = wr.current_map();
    std::vector<npc *> witnesses;
    for( npc &elem : all_npcs( wr ) ) {
        if( rl_dist( elem.pos_bub(), p.pos_bub() ) < MAX_VIEW_DISTANCE &&
            elem.sees( here, p ) &&
            target.is_owned_by( elem ) ) {
            witnesses.push_back( &elem );
        }
    }
    for( npc *elem : witnesses ) {
        elem->say( "<witnessed_thievery>", 7 );
    }
    if( !witnesses.empty() ) {
        if( ccb::domains::character::add_faction_warning( p,  target.get_owner() ) ||
            target.get_owner() == faction_no_faction ) {
            for( npc *elem : witnesses ) {
                elem->make_angry();
            }
        }
    }
}

void unload_npcs( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    for( const auto &npc : sw.critter_tracker->active_npc ) {
        npc->on_unload();
    }

    sw.critter_tracker->clear_npcs();
}

void remove_npc( ccb::sim::WorldRuntime &wr, character_id const &id )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    std::list<shared_ptr_fast<npc>> &active_npc = sw.critter_tracker->active_npc;
    auto const it = std::find_if( active_npc.begin(), active_npc.end(),
    [id]( shared_ptr_fast<npc> const & n ) {
        return n->getID() == id;
    } );
    if( it != active_npc.end() ) {
        ccb::domains::character::get_mon_visible( sw.u ).remove_npc( it->get() );
        retire_npc_lifetime( **it );
        active_npc.erase( it );
    }
}

void reload_npcs( ccb::sim::WorldRuntime &wr )
{
    // TODO: Make it not invoke the "on_unload" command for the NPCs that will be loaded anyway
    // and not invoke "on_load" for those NPCs that avoided unloading this way.
    unload_npcs( wr );
    load_npcs( wr );
}

const kill_statistics &get_kill_tracker( const ccb::sim::WorldRuntime &wr )
{
    return ccb::domains::character::get_kill_statistics(
               ccb::internal::game_split::sim_world_ref( wr ).u );
}

void create_starting_npcs( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    //We don't want more than one starting npc per starting location
    const int radius = 1;
    overmapbuffer &omb = *wr.overmaps();
    if( !omb.get_npcs_near_player( radius ).empty() ) {
        return; //There is already an NPC in this starting location
    }

    shared_ptr_fast<npc> tmp = make_shared_fast<npc>();
    tmp->bind_world( &wr );
    tmp->normalize();
    tmp->randomize( ccb::sim::random::chance( omb.world(),  2 ) ? NC_DOCTOR : npc_class_id::NULL_ID() );
    // hardcoded, consistent NPC position
    // start_loc::place_player relies on this and must be updated if this is changed
    tmp->spawn_at_precise( sw.u.pos_abs() + point::north_west );
    omb.insert_npc( tmp );
    tmp->form_opinion( sw.u );
    tmp->set_attitude( NPCATT_NULL );
    //This sets the NPC mission. This NPC remains in the starting location.
    tmp->mission = NPC_MISSION_SHELTER;
    tmp->chatbin.first_topic = "TALK_SHELTER";
    tmp->toggle_trait( trait_NPC_STARTING_NPC );
    tmp->set_fac( faction_no_faction );
    //One random starting NPC mission
    tmp->add_new_mission( wr.missions()->reserve_random( ORIGIN_OPENER_NPC, tmp->pos_abs_omt(),
            tmp->getID() ) );
    ccb::sim::scripting::domain_script_port( &wr ).dispatch_native_npc_spawn( *tmp, "starting" );
}
npc *find_npc( ccb::sim::WorldRuntime &wr, character_id id )
{
    return wr.overmaps()->find_npc( id ).get();
}

npc *find_npc_by_unique_id( ccb::sim::WorldRuntime &wr, const std::string &unique_id )
{
    return wr.overmaps()->find_npc_by_unique_id( unique_id ).get();
}

void add_npc_follower( ccb::sim::WorldRuntime &wr, const character_id &id )
{
    ccb::domains::character::follower_ids(
        ccb::internal::game_split::sim_world_ref( wr ).u ).insert( id );
}

void remove_npc_follower( ccb::sim::WorldRuntime &wr, const character_id &id )
{
    ccb::domains::character::follower_ids(
        ccb::internal::game_split::sim_world_ref( wr ).u ).erase( id );
}

} // namespace ccb::domains::game

static void update_faction_api( npc *guy )
{
    if( guy->get_faction_ver() < 2 ) {
        guy->set_fac( faction_your_followers );
        guy->set_faction_ver( 2 );
    }
}

namespace ccb::domains::game
{

void validate_linked_vehicles( ccb::sim::WorldRuntime &wr )
{
    map &here = wr.current_map();

    for( wrapped_vehicle &veh : here.get_vehicles() ) {
        vehicle *v = veh.v;
        if( v->tow_data.other_towing_point != tripoint_bub_ms::zero ) {
            vehicle *other_v = veh_pointer_or_null( here.veh_at( v->tow_data.other_towing_point ) );
            if( other_v ) {
                // the other vehicle is towing us.
                v->tow_data.set_towing( other_v, v );
                v->tow_data.other_towing_point = tripoint_bub_ms::zero;
            }
        }
    }
}

void validate_mounted_npcs( ccb::sim::WorldRuntime &wr )
{
    for( monster &m : all_monsters( wr ) ) {
        if( m.has_effect( effect_ridden ) && m.mounted_player_id.is_valid() ) {
            Character *mounted_pl = critter_by_id<Character>( wr, m.mounted_player_id );
            if( !mounted_pl ) {
                // Target no longer valid.
                m.mounted_player_id = character_id();
                m.remove_effect( effect_ridden );
                continue;
            }
            mounted_pl->body_state().mounted_creature = shared_from( wr, m );
            mounted_pl->setpos( m.pos_abs() );
            mounted_pl->add_effect( effect_riding, 1_turns, true );
            m.mounted_player = mounted_pl;
        }
    }
}

void validate_npc_followers( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    // Make sure visible followers are in the list.
    const std::vector<npc *> visible_followers = get_npcs_if( wr, [&]( const npc & guy ) {
        return guy.is_player_ally();
    } );
    for( npc *guy : visible_followers ) {
        update_faction_api( guy );
        add_npc_follower( wr, guy->getID() );
    }
    // Make sure overmapbuffered NPC followers are in the list.
    for( const auto &temp_guy : wr.overmaps()->get_npcs_near_player( 300 ) ) {
        npc *guy = temp_guy.get();
        if( guy->is_player_ally() ) {
            update_faction_api( guy );
            add_npc_follower( wr, guy->getID() );
        }
    }
    // Make sure that serialized player followers sync up with game list
    for( const character_id &temp_id : ccb::domains::character::follower_ids( sw.u ) ) {
        add_npc_follower( wr, temp_id );
    }
}

void validate_camps( ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    overmapbuffer &omb = *wr.overmaps();

    basecamp camp = ccb::domains::maps::hoist_submap_camp( here,  sw.u.pos_bub() );
    if( camp.is_valid() ) {
        omb.add_camp( camp );
        ccb::domains::maps::remove_submap_camp( here,  sw.u.pos_bub() );
    } else if( camp.camp_omt_pos() != tripoint_abs_omt() ) {
        std::string camp_name = _( "Faction Camp" );
        camp.set_name( camp_name );
        omb.add_camp( camp );
        ccb::domains::maps::remove_submap_camp( here,  sw.u.pos_bub() );
    }
}

std::set<character_id> get_follower_list( ccb::sim::WorldRuntime &wr )
{
    return ccb::domains::character::get_followers(
               ccb::internal::game_split::sim_world_ref( wr ).u );
}
void reset_npc_dispositions( ccb::sim::WorldRuntime &wr )
{
    overmapbuffer &omb = *wr.overmaps();
    for( character_id elem : get_follower_list( wr ) ) {
        shared_ptr_fast<npc> npc_to_get = omb.find_npc( elem );
        if( !npc_to_get )  {
            continue;
        }
        npc *npc_to_add = npc_to_get.get();
        npc_to_add->chatbin.clear_all();
        npc_to_add->mission = NPC_MISSION_NULL;
        npc_to_add->set_attitude( NPCATT_NULL );
        npc_to_add->op_of_u = npc_opinion();
        npc_to_add->set_fac( faction_no_faction );
        npc_to_add->add_new_mission( wr.missions()->reserve_random( ORIGIN_ANY_NPC,
                npc_to_add->pos_abs_omt(),
                npc_to_add->getID() ) );

    }

}
void disp_NPC_epilogues( ccb::sim::WorldRuntime &wr )
{
    // TODO: This search needs to be expanded to all NPCs
    overmapbuffer &omb = *wr.overmaps();
    for( character_id elem : get_follower_list( wr ) ) {
        shared_ptr_fast<npc> guy = omb.find_npc( elem );
        if( !guy ) {
            continue;
        }
        ccb::sim::prompts::show_gameplay_scrollable_text(
            guy->disp_name(), guy->get_epilogue() );
    }
}

void display_faction_epilogues( ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    for( const auto &elem : sw.faction_manager_ptr->all() ) {
        if( elem.second.known_by_u ) {
            const std::vector<std::string> epilogue = elem.second.epilogue();
            if( !epilogue.empty() ) {
                ccb::sim::prompts::show_gameplay_scrollable_text(
                    elem.second.get_name(),
                    std::accumulate( epilogue.begin() + 1, epilogue.end(), epilogue.front(),
                []( std::string lhs, const std::string & rhs ) -> std::string {
                    return std::move( lhs ) + "\n" + rhs;
                } ) );
            }
        }
    }
}
bool spawn_npc( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                const string_id<npc_template> &npc_class, std::string &unique_id,
                std::vector<trait_id> &traits, std::optional<time_duration> lifespan )
{
    if( !unique_id.empty() && unique_npc_exists( wr, unique_id ) ) {
        add_msg_debug( debugmode::DF_NPC, "NPC with unique id %s already exists.", unique_id );
        return false;
    }
    shared_ptr_fast<npc> tmp = make_shared_fast<npc>();
    tmp->bind_world( &wr );
    tmp->normalize();
    tmp->load_npc_template( npc_class );
    tmp->spawn_at_precise( wr.current_map().get_abs( p ) );
    if( !wr.creatures()->creature_at( p, true ) ) {
        wr.overmaps()->insert_npc( tmp );
        for( const trait_id &new_trait : traits ) {
            tmp->set_mutation( new_trait );
        }
        if( !unique_id.empty() ) {
            tmp->set_unique_id( unique_id );
        }
        if( lifespan.has_value() ) {
            tmp->set_summon_time( lifespan.value() );
        }
        load_npcs( wr );
        ccb::sim::scripting::domain_script_port( &wr ).dispatch_native_npc_spawn(
            *tmp, "summon" );
        return true;
    } else {
        return false;
    }
}

} // namespace ccb::domains::game

namespace
{
faction *forbidden_local_faction( const ccb::sim::WorldRuntime &wr, Character &who,
                                  bool public_goods )
{
    if( !options_manager::get_option<bool>( wr.options(), "FACTION_TERRITORY_CHECKS" ) ) {
        return nullptr;
    }
    overmapbuffer &omb = ( who.world() && who.world()->overmaps() ) ? *who.world()->overmaps() :
                         *wr.overmaps();
    const auto camp = omb.find_camp( who.pos_abs_omt().xy() );
    if( !camp ) {
        return nullptr;
    }
    basecamp &base = **camp;
    faction *owner = ccb::internal::game_split::sim_world_ref( wr ).faction_manager_ptr->get(
                         base.get_owner() );
    if( owner == nullptr ||
        ( owner->limited_area_claim && who.pos_abs_omt() != base.camp_omt_pos() ) ||
        base.allowed_access_by( who, public_goods ) || owner->likes_u < -10 ) {
        return nullptr;
    }
    return owner;
}
} // namespace

namespace ccb::domains::game
{

std::string local_faction_action_warning( const ccb::sim::WorldRuntime &wr, Character &who,
        bool public_goods )
{
    const faction *owner = forbidden_local_faction( wr, who, public_goods );
    return owner ? string_format(
               _( "You're in the territory of %s, they probably won't appreciate your actions.  Continue anyway?" ),
               owner->get_name() ) : std::string();
}

bool warn_character_maybe_anger_local_faction( const ccb::sim::WorldRuntime &wr, Character &who,
        bool really_bad_offense, bool public_goods, std::optional<bool> consent )
{
    faction *owner = forbidden_local_faction( wr, who, public_goods );
    if( !owner ) {
        return true;
    }
    bool confirmed = false;
    if( consent ) {
        confirmed = *consent;
    } else if( wr.primary_character() == &who ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                who.world(),
                ccb::protocol::ChoiceSpec::confirm(
                    "game::warn_local_faction",
                    local_faction_action_warning( wr, who, public_goods ), false ) );
        confirmed = ans != nullptr && !ans->cancelled && ans->confirmed;
    }
    if( !confirmed ) {
        return false;
    }
    owner->likes_u -= really_bad_offense ? 20 : 5;
    owner->trusts_u -= really_bad_offense ? 20 : 5;
    owner->respects_u -= really_bad_offense ? 20 : 5;
    return true;
}

bool warn_player_maybe_anger_local_faction( const ccb::sim::WorldRuntime &wr,
        bool really_bad_offense, bool asking_for_public_goods )
{
    Character &u = const_cast<Character &>( ccb::internal::game_split::sim_world_ref( wr ).u );
    return warn_character_maybe_anger_local_faction( wr, u, really_bad_offense,
            asking_for_public_goods, std::nullopt );
}
void perhaps_add_random_npc( ccb::sim::WorldRuntime &wr, bool ignore_spawn_timers_and_rates )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( !ignore_spawn_timers_and_rates && !calendar::once_every( wr, 1_hours ) ) {
        return;
    }
    // Create a new NPC?

    overmapbuffer &omb = *wr.overmaps();
    const double spawn_time = omb.get_settings( sw.u.pos_abs_omt() ).npc_spawn_time *
                              options_manager::get_option<float>( wr.options(), "NPC_SPAWNTIME" ) / 4.0;
    if( !ignore_spawn_timers_and_rates && spawn_time == 0.0 ) {
        return;
    }

    // spawn algorithm is a chance per hour, but the config is specified in average days
    // actual chance per hour is (100 / 24 ) / days
    static constexpr double days_to_rate_factor = 100.0 / 24;
    double spawn_rate = days_to_rate_factor / spawn_time;
    static constexpr int radius_spawn_range = 90;
    std::vector<shared_ptr_fast<npc>> npcs = omb.get_npcs_near_player( radius_spawn_range );
    size_t npc_num = npcs.size();
    for( auto &npc : npcs ) {
        if( npc->has_trait( trait_NPC_STATIC_NPC ) || npc->has_trait( trait_NPC_STARTING_NPC ) ) {
            npc_num--;
        }
    }

    if( npc_num > 0 ) {
        // 100%, 80%, 64%, 52%, 41%, 33%...
        spawn_rate *= std::pow( 0.8f, npc_num );
    }

    if( !ignore_spawn_timers_and_rates && !ccb::sim::random::ratio( omb.world(),  spawn_rate, 100 ) ) {
        return;
    }
    bool spawn_allowed = false;
    tripoint_abs_omt spawn_point;
    int counter = 0;
    while( !spawn_allowed ) {
        if( counter >= 10 ) {
            return;
        }
        const tripoint_abs_omt u_omt = sw.u.pos_abs_omt();
        spawn_point = u_omt + point( ccb::sim::random::range( omb.world(),  -radius_spawn_range,
                                     radius_spawn_range ),
                                     ccb::sim::random::range( omb.world(),  -radius_spawn_range, radius_spawn_range ) );
        // Only spawn random NPCs on z-level 0
        spawn_point.z() = 0;
        const oter_id oter = omb.ter( spawn_point );
        // shouldn't spawn on bodies of water.
        if( !is_water_body( oter ) ) {
            spawn_allowed = true;
        }
        counter += 1;
    }
    shared_ptr_fast<npc> tmp = make_shared_fast<npc>();
    tmp->bind_world( &wr );
    tmp->normalize();
    tmp->randomize();

    if( ccb::sim::random::chance( omb.world(),  100 ) ) {
        // Same chances and duration of flu vs. cold as for the player.
        if( ccb::sim::random::chance( omb.world(),  6 ) ) {
            tmp->add_effect( effect_fake_flu, ccb::sim::random::range( omb.world(),  3_days, 10_days ) );
        } else {
            tmp->add_effect( effect_fake_common_cold, ccb::sim::random::range( omb.world(),  1_days,
                             14_days ) );
        }
    }

    std::string new_fac_id = "solo_";
    new_fac_id += tmp->identity().name;
    new_fac_id += std::to_string( tmp->getID().get_value() );
    // create a new "lone wolf" faction for this one NPC
    faction *new_solo_fac = sw.faction_manager_ptr->add_new_faction( tmp->identity().name, faction_id( new_fac_id ),
        faction_no_faction );
    tmp->set_fac( new_solo_fac ? new_solo_fac->id : faction_no_faction );
    // adds the npc to the correct overmap.
    tmp->spawn_at_omt( spawn_point );
    omb.insert_npc( tmp );
    tmp->form_opinion( sw.u );
    tmp->mission = NPC_MISSION_NULL;
    tmp->long_term_goal_action();
    tmp->add_new_mission( wr.missions()->reserve_random( ORIGIN_ANY_NPC, tmp->pos_abs_omt(),
            tmp->getID() ) );
    // This will make the new NPC active- if its nearby to the player
    load_npcs( wr );
    ccb::sim::scripting::domain_script_port( &wr ).dispatch_native_npc_spawn( *tmp, "random" );
}

} // namespace ccb::domains::game
