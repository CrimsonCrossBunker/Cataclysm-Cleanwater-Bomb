#include "avatar.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/prompts/inventory_prompt_port.h"

#include <coordinates.h>
#include <kill_statistics.h>
#include <magic_teleporter_list.h>
#include <mdarray.h>
#include <memory_fast.h>
#include <player_identity.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "action.h"
#include "avatar_action.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_path.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "color.h"
#include "creature.h"
#include "debug.h"
#include "diary.h"
#include "effect.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "input_replay.h"
#include "item_location.h"
#include "itype.h"
#include "iuse.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "level_cache.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "map.h"
#include "map_memory.h"
#include "map_scale_constants.h"
#include "martialarts.h"
#include "messages.h"
#include "mission.h"
#include "move_mode.h"
#include "mp_actor_binding.h"
#include "npc.h"
#include "npc_opinion.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "sim/world/world_runtime.h"
#include "player_control.h"
#include "point.h"
#include "ret_val.h"
#include "safe_reference.h"
#include "skill.h"
#include "stomach.h"
#include "string_formatter.h"
#include "talker.h"
#include "talker_avatar.h"
#include "timed_event.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vision_ops.h"
#include "sim/prompts/prompt_port_registry.h"

static const bionic_id bio_cloak( "bio_cloak" );

static const efftype_id effect_boomered( "boomered" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_stunned( "stunned" );

static const faction_id faction_your_followers( "your_followers" );

static const mfaction_str_id monfaction_player( "player" );

static const trait_id trait_DEBUG_CLOAK( "DEBUG_CLOAK" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );

avatar::avatar()
{
    player_map_memory = std::make_unique<map_memory>();
    calorie_diary.emplace_front( );
    a_diary = nullptr;
}

avatar::~avatar() = default;
// NOLINTNEXTLINE(performance-noexcept-move-constructor)
avatar::avatar( avatar && ) = default;
// NOLINTNEXTLINE(performance-noexcept-move-constructor)
avatar &avatar::operator=( avatar && ) = default;

void avatar::assign_new_player_id()
{
    const auto replay_identity = input_replay::next_profile_identity( get_save_id() );
    local_player_id = replay_identity ? player_id( *replay_identity ) : create_player_id();
}

void avatar::ensure_player_id()
{
    if( !local_player_id.valid() ) {
        assign_new_player_id();
    }
}

void avatar::control_npc( npc &np, const bool debug )
{
    // Ally status also covers remote players and the client's host view.
    // Their ownership survives disconnect; local takeover must not exchange
    // their identities, inventories or missions with the local avatar.
    if( cata_mp::is_player_proxy( np ) ) {
        debugmsg( "control_npc() called on multiplayer actor %s", np.identity().name );
        return;
    }
    if( !np.is_player_ally() ) {
        debugmsg( "control_npc() called on non-allied npc %s", np.identity().name );
        return;
    }
    ccb::sim::WorldRuntime *const wr = world();
    if( wr != nullptr && wr->controls() != nullptr && wr->controls()->is_claimed( np ) ) {
        debugmsg( "control_npc() called on a controlled actor %s", np.identity().name );
        return;
    }
    // move avatar character data into shadow npc
    swap_character( get_shadow_npc() );
    // swap target npc with shadow npc
    std::swap( get_shadow_npc(), np );
    // move shadow npc character data into avatar
    swap_character( get_shadow_npc() );
    // Missions travel with the Character during the swaps. This explicit local
    // takeover keeps the player's quests with the newly controlled body.
    ccb::domains::character::transfer_missions_to( np,  *this );
    // Preserve the local playthrough's collective count without adding the
    // follower's personal kills a second time.
    ccb::domains::character::get_kill_statistics( *this ).take_over( ccb::domains::character::get_kill_statistics( np ) );
    if( wr != nullptr ) {
        ccb::domains::game::bind_local_player_control( *wr );
    }
    // the avatar character is no longer a follower NPC
    follower_ids.erase( getID() );
    // the previous avatar character is now a follower
    follower_ids.insert( np.getID() );
    np.set_fac( faction_your_followers );
    // perception and mutations may have changed, so reset light level caches
    if( wr != nullptr ) {
        ccb::domains::game::reset_light_level( *wr );
    }
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
        ccb::domains::maps::set_lightmap_cache_dirty( here,  z );
    }
    // center the map on the new avatar character
    const bool z_level_changed = ccb::domains::game::vertical_shift( *wr, posz() );
    ccb::domains::game::update_map( *wr, *this, z_level_changed );
    character_mood_face( true );

    if( wr->events() != nullptr ) {
        wr->events()->send<event_type::game_avatar_new>( /*is_new_game=*/false, debug, getID(),
                identity_.name,
                identity_.custom_profession );
    }

    cata::lua_platform::dispatch_native_hook(
    "on_control_npc", {
        { "avatar", static_cast<const Character *>( this ) },
        { "npc", static_cast<const Character *>( &np ) },
        { "debug", debug }
    } );
}

void avatar::control_npc_menu( const bool debug )
{
    ccb::sim::WorldRuntime *const wr = world();
    std::vector<shared_ptr_fast<npc>> followers;
    if( wr != nullptr && wr->overmaps() != nullptr ) {
        overmapbuffer &omb = *wr->overmaps();
        for( const character_id &elem : ccb::domains::game::get_follower_list( *wr ) ) {
            shared_ptr_fast<npc> follower = omb.find_npc( elem );
            if( follower && !cata_mp::is_player_proxy( *follower ) &&
                ( wr->controls() == nullptr || !wr->controls()->is_claimed( *follower ) ) ) {
                followers.emplace_back( follower );
            }
        }
    }
    if( followers.empty() ) {
        const std::string msg = _( "There's no one to take control of!" );
        if( ccb::sim::prompts::notify_gameplay_popup( "avatar::control_npc_menu", msg ) ) {
            ccb::sim::messages::push( world(),  m_info, "%s", msg );
        }
        return;
    }
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.reserve( followers.size() );
    for( size_t i = 0; i < followers.size(); ++i ) {
        options.emplace_back(
            static_cast<int>( i ),
            std::to_string( followers[i]->getID().get_value() ),
            followers[i]->get_name(),
            true
        );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Take control of follower" );
    const int choice = ccb::sim::prompts::choose_gameplay_menu(
                           "avatar::control_npc_menu", cfg, options );
    if( choice < 0 || static_cast<size_t>( choice ) >= followers.size() ) {
        return;
    }
    if( wr != nullptr && wr->primary_avatar() != nullptr ) {
        wr->u().control_npc( *followers[choice], debug );
    }
}

bool avatar::is_map_memory_valid() const
{
    return player_map_memory->is_valid();
}

bool avatar::should_show_map_memory() const
{
    if( !you_know_where_you_are( world() ) ) {
        return false;
    }
    return true;
}

bool avatar::save_map_memory()
{
    return player_map_memory->save( pos_abs(), world() );
}

void avatar::load_map_memory()
{
    player_map_memory->load( pos_abs(), world() );
}

void avatar::clear_map_memory()
{
    player_map_memory->clear();
}

void avatar::use_guest_map_memory( const cata_path &directory )
{
    player_map_memory->set_private_store( directory );
}

void avatar::use_local_map_memory()
{
    player_map_memory->set_private_store( std::nullopt );
}

bool avatar::has_guest_map_memory() const
{
    return player_map_memory->has_private_store();
}

void avatar::prepare_map_memory_region( const tripoint_abs_ms &p1, const tripoint_abs_ms &p2 )
{
    player_map_memory->prepare_region( p1, p2, world() );
}

const memorized_tile &avatar::get_memorized_tile( const tripoint_abs_ms &p ) const
{
    if( should_show_map_memory() ) {
        return player_map_memory->get_tile( p );
    }
    return mm_submap::default_tile;
}

bool avatar::has_memory_at( const tripoint_abs_ms &p ) const
{
    const memorized_tile &mt = get_memorized_tile( p );
    return !mt.get_ter_id().empty() || !mt.get_dec_id().empty();
}

bool avatar::is_tile_memorized( const tripoint_abs_ms &p ) const
{
    return get_memorized_tile( p ) != mm_submap::default_tile;
}

bool avatar::has_map_memory_in_region( const tripoint_abs_ms &p1,
                                       const tripoint_abs_ms &p2 ) const
{
    return should_show_map_memory() && player_map_memory->has_memory_in_region( p1, p2 );
}

void avatar::memorize_terrain( const tripoint_abs_ms &p, std::string_view id,
                               int subtile, int rotation )
{
    player_map_memory->set_tile_terrain( p, id, subtile, rotation );
}

void avatar::memorize_decoration( const tripoint_abs_ms &p, std::string_view id,
                                  int subtile, int rotation )
{
    player_map_memory->set_tile_decoration( p, id, subtile, rotation );
}

void avatar::memorize_symbol( const tripoint_abs_ms &p, char32_t symbol )
{
    player_map_memory->set_tile_symbol( p, symbol );
}

void avatar::memorize_clear_decoration( const tripoint_abs_ms &p, std::string_view prefix )
{
    player_map_memory->clear_tile_decoration( p, prefix );
}




std::vector<point_of_interest> avatar::get_points_of_interest() const
{
    return points_of_interest;
}


point_of_interest avatar::get_active_point_of_interest() const
{
    return active_point_of_interest;
}


tripoint_abs_omt avatar::get_active_mission_target() const
{
    if( identity_.active_mission != nullptr ) {
        return identity_.active_mission->get_target();
    } else {
        // It's tripoint_abs_invalid if not active.
        return active_point_of_interest.pos;
    }
}

void avatar::set_active_mission( mission &cur_mission )
{
    Character::set_active_mission( cur_mission );
    if( get_active_mission() == &cur_mission ) {
        active_point_of_interest.pos = tripoint_abs_omt::invalid;
    }
}

void avatar::set_active_point_of_interest( const point_of_interest &active_point_of_interest )
{
    for( const point_of_interest &iter : points_of_interest ) {
        // It's really sufficient to only check the position as used...
        if( iter.pos == active_point_of_interest.pos &&
            iter.text == active_point_of_interest.text ) {
            this->active_point_of_interest = active_point_of_interest;
            identity_.active_mission = nullptr;
            return;
        }

    }

    debugmsg( "active point of interest %s is not in the points_of_interest list",
              active_point_of_interest.text.c_str() );
}






void avatar::add_point_of_interest( const point_of_interest &new_point_of_interest )
{
    for( point_of_interest &existing_point_of_interest : points_of_interest ) {
        if( new_point_of_interest.pos == existing_point_of_interest.pos ) {
            existing_point_of_interest.text = new_point_of_interest.text;
            identity_.active_mission = nullptr;
            active_point_of_interest = new_point_of_interest;
            return;
        }
    }

    points_of_interest.push_back( new_point_of_interest );
    identity_.active_mission = nullptr;
    active_point_of_interest = new_point_of_interest;
}

void avatar::delete_point_of_interest( tripoint_abs_omt pos )
{
    for( auto iter = points_of_interest.begin(); iter != points_of_interest.end(); iter++ ) {
        if( iter->pos == pos ) {
            points_of_interest.erase( iter );

            if( active_point_of_interest.pos == pos ) {
                active_point_of_interest.pos = tripoint_abs_omt::invalid;

                if( !identity_.active_missions.empty() ) {
                    identity_.active_mission = identity_.active_missions.front();
                }
            }

            return;
        }
    }

    debugmsg( "removed point of interest at %s was not in the points_of_interest list",
              pos.to_string().c_str() );
}

diary *avatar::get_avatar_diary()
{
    if( a_diary == nullptr ) {
        a_diary = std::make_unique<diary>( world() );
    } else if( world() != nullptr ) {
        a_diary->bind_world( world() );
    }
    return a_diary.get();
}

void avatar::grab( object_type grab_type_new, const tripoint_rel_ms &grab_point_new )
{
    refresh_grab_memory( false );
    Character::grab( grab_type_new, grab_point_new );
    refresh_grab_memory();
}

void avatar::refresh_grab_memory( bool erase )
{
    const auto update_memory =
    [this]( const object_type gtype, const tripoint_rel_ms & gpoint, const bool erase ) {
        const ccb::sim::WorldRuntime *const wr = world();
        cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
        map &m = wr->current_map();
        if( gtype == object_type::VEHICLE ) {
            if( const optional_vpart_position ovp = m.veh_at( pos_bub() + gpoint ) ) {
                for( const tripoint_abs_ms &target : ovp->vehicle().get_points() ) {
                    if( erase ) {
                        memorize_clear_decoration( target, /* prefix = */ "vp_" );
                    }
                    ccb::domains::maps::memory_cache_dec_set_dirty( m,  m.get_bub( target ), true );
                }
            }
        } else if( gtype != object_type::NONE ) {
            if( erase ) {
                memorize_clear_decoration( m.get_abs( pos_bub() + gpoint ) );
            }
            ccb::domains::maps::memory_cache_dec_set_dirty( m,  pos_bub() + gpoint, true );
        }
    };
    // Clear the map memory for the area covered by the vehicle/furniture/etc to
    // eliminate ghost vehicles/furnitures/etc.
    update_memory( get_grab_type(), body_state_.grab_point, erase );

}

void avatar::clear_nutrition()
{
    calorie_diary.clear();
    calorie_diary.emplace_front();
    Character::clear_nutrition();
}

void avatar::add_snippet( snippet_id snippet )
{
    if( has_seen_snippet( snippet ) ) {
        return;
    }

    snippets_read.emplace( snippet );
}

bool avatar::has_seen_snippet( const snippet_id &snippet ) const
{
    return snippets_read.count( snippet ) > 0;
}

const std::set<snippet_id> &avatar::get_snippets()
{
    return snippets_read;
}

nc_color avatar::basic_symbol_color() const
{
    bool in_shell = has_active_mutation( trait_SHELL2 ) ||
                    has_active_mutation( trait_SHELL3 );
    if( has_effect( effect_onfire ) ) {
        return c_red;
    }
    if( has_effect( effect_stunned ) ) {
        return c_light_blue;
    }
    if( has_effect( effect_psi_stunned ) ) {
        return c_light_blue;
    }
    if( has_effect( effect_boomered ) ) {
        return c_pink;
    }
    if( in_shell ) {
        return c_magenta;
    }
    if( underwater ) {
        return c_blue;
    }
    if( ccb::domains::character::has_active_bionic( *this,  bio_cloak ) ||
        ccb::domains::character::is_wearing_active_optcloak( *this ) || has_trait( trait_DEBUG_CLOAK ) ) {
        return c_dark_gray;
    }
    return body_state_.move_mode->symbol_color();
}

std::string avatar::display_name( bool possessive, bool capitalize_first ) const
{
    if( !possessive ) {
        return capitalize_first ? _( "You" ) : _( "you" );
    } else {
        return capitalize_first ? _( "Your" ) : _( "your" );
    }
}

mfaction_id avatar::get_monster_faction() const
{
    return monfaction_player.id();
}

faction *avatar::get_faction() const
{
    const ccb::sim::WorldRuntime *const wr = world();
    return wr != nullptr && wr->factions() != nullptr ? wr->factions()->get( faction_your_followers ) :
           nullptr;
}

bool avatar::is_ally( const Character &p ) const
{
    if( p.getID() == getID() ) {
        return true;
    }
    return p.is_ally( *this );
}

bool avatar::is_obeying( const Character &p ) const
{
    if( p.getID() == getID() ) {
        return true;
    }
    return p.is_obeying( *this );
}

bool avatar::cant_see( const tripoint_bub_ms &p ) const
{

    // calc based on recoil
    if( !mind_.last_target_pos.has_value() ) {
        return false;
    }

    if( aim_cache_dirty ) {
        rebuild_aim_cache();
    }

    return aim_cache[p.x()][p.y()];
}

void avatar::mark_aim_cache_dirty()
{
    aim_cache_dirty = true;
    aim_cache_generation = next_cache_generation();
}

void avatar::rebuild_aim_cache() const
{
    const ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();

    aim_cache_dirty =
        false; // Can trigger recursive death spiral if still set when calc_steadiness is called.

    double pi = 2 * acos( 0.0 );

    const tripoint_bub_ms local_last_target = here.get_bub(
            mind_.last_target_pos.value() );
    const tripoint_bub_ms pos = pos_bub( here );
    float base_angle = atan2f( local_last_target.y() - pos.y(),
                               local_last_target.x() - pos.x() );

    // move from -pi to pi, to 0 to 2pi for angles
    if( base_angle < 0 ) {
        base_angle = base_angle + 2 * pi;
    }

    // todo: this is not the correct weapon when aiming with fake items
    item *weapon = get_wielded_item() ? &*get_wielded_item() : &null_item_reference();
    // calc steadiness with player recoil (like they are taking a regular shot not careful etc.
    float range = 3.0f - 2.8f * calc_steadiness( *this, *weapon, local_last_target, body_state_.recoil );

    // pin between pi and negative pi
    float upper_bound = base_angle + range;
    float lower_bound = base_angle - range;

    // cap each within 0 - 2pi
    if( upper_bound > 2 * pi ) {
        upper_bound = upper_bound - 2 * pi;
    }

    if( lower_bound < 0 ) {
        lower_bound = lower_bound + 2 * pi;
    }

    for( int smx = 0; smx < MAPSIZE_X; ++smx ) {
        for( int smy = 0; smy < MAPSIZE_Y; ++smy ) {

            float current_angle = atan2f( smy - pos.y(), smx - pos.x() );

            // move from -pi to pi, to 0 to 2pi for angles
            if( current_angle < 0 ) {
                current_angle = current_angle + 2 * pi;
            }

            // some basic angle inclusion math, but also everything with 15 is still seen
            if( rl_dist( tripoint_bub_ms( smx, smy, posz() ), pos ) < 15 ) {
                aim_cache[smx][smy] = false;
            } else if( lower_bound > upper_bound ) {
                aim_cache[smx][smy] = !( current_angle >= lower_bound ||
                                         current_angle <= upper_bound );
            } else {
                aim_cache[smx][smy] = !( current_angle >= lower_bound &&
                                         current_angle <= upper_bound );
            }
        }
    }

    // set cache as no longer dirty
}

bool avatar::wield( item &it )
{
    if( !avatar_action::check_stealing( *this, it ) ) {
        return false;
    }
    return Character::wield( it );
}

bool avatar::wield( item_location loc, bool remove_old )
{
    if( !avatar_action::check_stealing( *this, *loc ) ) {
        return false;
    }
    return Character::wield( loc, remove_old );
}

namespace ccb::domains::character
{
std::optional<item::reload_option> select_unambiguous_ammo( Character &you,
        const item_location &loc, bool empty );
} // namespace ccb::domains::character

item::reload_option avatar::select_ammo( const item_location &base, bool prompt,
        bool empty )
{
    if( !base ) {
        return item::reload_option();
    }

    if( !prompt ) {
        if( std::optional<item::reload_option> unambiguous =
                ccb::domains::character::select_unambiguous_ammo( *this, base, empty ) ) {
            return *unambiguous;
        }
    }

    item::reload_option selected;
    ccb::sim::prompts::inv_select_ammo_into( *this, base, prompt, empty, selected );
    return selected;
}

bool avatar::invoke_item( item *used, const tripoint_bub_ms &pt, int pre_obtain_moves )
{
    const std::map<std::string, use_function> &use_methods = used->type->use_methods;
    const int num_methods = use_methods.size();

    const bool has_relic = ccb::domains::items::has_relic_activation( *(used) ) && ccb::domains::items::can_use_relic( *(used),  *this );
    const bool has_lua_use = cata::lua_platform::has_platform_item_use_handler(
                                 used->typeId().str() );
    const bool lua_only = use_methods.empty() && has_lua_use;
    if( use_methods.empty() && !has_relic && !has_lua_use ) {
        return false;
    } else if( lua_only && !has_relic ) {
        return Character::invoke_item( used, pt, pre_obtain_moves );
    } else if( num_methods == 1 && !has_relic ) {
        return invoke_item( used, use_methods.begin()->first, pt, pre_obtain_moves );
    } else if( num_methods == 0 && has_relic ) {
        return ccb::domains::items::use_relic( *(used),  *this, pt );
    }

    const std::string prompt_text = string_format( _( "What to do with your %s?" ), used->tname() );
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.reserve( num_methods + ( lua_only ? 1 : 0 ) + ( has_relic ? 1 : 0 ) );
    int idx = 0;
    bool any_desc = false;
    for( const auto &e : use_methods ) {
        const auto res = e.second.can_call( *this, *used, pt );
        any_desc = any_desc || !res.str().empty();
        options.emplace_back( idx++, e.first, e.second.get_name(), res.success(), -1, res.str() );
    }
    if( lua_only ) {
        any_desc = true;
        options.emplace_back(
            idx++, "lua_scripted", _( "Use scripted action" ), true, -1,
            _( "Run the Lua action registered for this item." ) );
    }
    if( has_relic ) {
        any_desc = true;
        options.emplace_back( idx++, "use_relic", _( "Use relic" ), true, -1,
                              _( "Activate this relic." ) );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = prompt_text;
    cfg.hilight_disabled = true;
    cfg.desc_enabled = any_desc;
    const int choice = ccb::sim::prompts::choose_gameplay_menu(
                           "avatar::invoke_item", cfg, options );
    // Use the relic
    if( choice == num_methods + ( lua_only ? 1 : 0 ) ) {
        return ccb::domains::items::use_relic( *(used),  *this, pt );
    }
    if( lua_only && choice == num_methods ) {
        return Character::invoke_item( used, pt, pre_obtain_moves );
    }
    if( choice < 0 || choice >= num_methods ) {
        return false;
    }

    const std::string &method = std::next( use_methods.begin(), choice )->first;

    return invoke_item( used, method, pt, pre_obtain_moves );
}

bool avatar::invoke_item( item *used )
{
    return Character::invoke_item( used );
}

bool avatar::invoke_item( item *used, const std::string &method, const tripoint_bub_ms &pt,
                          int pre_obtain_moves )
{
    if( pre_obtain_moves == -1 ) {
        pre_obtain_moves = get_moves();
    }
    return Character::invoke_item( used, method, pt, pre_obtain_moves );
}

bool avatar::invoke_item( item *used, const std::string &method )
{
    return Character::invoke_item( used, method );
}

void avatar::update_cardio_acc()
{
    // This function should be called once every 24 hours,
    // before the front of the calorie diary is reset for the next day.

    // Cardio goal is 1000 times the ratio of kcals spent versus bmr,
    // giving a default of 1000 for no extra activity.
    const int bmr = ccb::domains::character::get_bmr( *this );
    if( bmr == 0 ) {
        ccb::domains::character::set_cardio_acc( *this,  clamp( ccb::domains::character::get_cardio_acc( *this ), ccb::domains::character::get_cardio_acc_base( *this ), ccb::domains::character::get_cardio_acc_base( *this ) * 3 ) );
        return;
    }
    const int last_24h_kcal = calorie_diary.front().spent;

    const int cardio_goal = ( last_24h_kcal * ccb::domains::character::get_cardio_acc_base( *this ) ) / bmr;

    // If cardio accumulator is below cardio goal, gain some cardio.
    // Or, if cardio accumulator is above cardio goal, lose some cardio.
    const int cardio_accum = ccb::domains::character::get_cardio_acc( *this );
    int adjustment = 0;
    if( cardio_accum > cardio_goal ) {
        adjustment = -std::sqrt( cardio_accum - cardio_goal );
    } else if( cardio_goal > cardio_accum ) {
        adjustment = std::sqrt( cardio_goal - cardio_accum );
    }

    // Set a large sane upper limit to cardio fitness. This could be done
    // asymptotically instead of as a sharp cutoff, but the gradual growth
    // rate of cardio_acc should accomplish that naturally.
    ccb::domains::character::set_cardio_acc( *this,  clamp( cardio_accum + adjustment, ccb::domains::character::get_cardio_acc_base( *this ),
                           ccb::domains::character::get_cardio_acc_base( *this ) * 3 ) );
}

void avatar::advance_daily_calories()
{
    calorie_diary.emplace_front( );
    if( calorie_diary.size() > 30 ) {
        calorie_diary.pop_back();
    }
}

int avatar::get_daily_spent_kcal( bool yesterday ) const
{
    if( yesterday ) {
        if( calorie_diary.size() < 2 ) {
            return 0;
        }
        std::list<avatar::daily_calories> copy = calorie_diary;
        copy.pop_front();
        return copy.front().spent;
    }
    return calorie_diary.front().spent;
}

int avatar::get_daily_ingested_kcal( bool yesterday ) const
{
    if( yesterday ) {
        if( calorie_diary.size() < 2 ) {
            return 0;
        }
        std::list<avatar::daily_calories> copy = calorie_diary;
        copy.pop_front();
        return copy.front().ingested;
    }
    return calorie_diary.front().ingested;
}

void avatar::add_ingested_kcal( int kcal )
{
    calorie_diary.front().ingested += kcal;
}

void avatar::add_spent_calories( int cal )
{
    calorie_diary.front().spent += cal;
}

void avatar::add_gained_calories( int cal )
{
    calorie_diary.front().gained += cal;
}

int avatar::get_daily_calories( unsigned days_ago, std::string const &type ) const
{
    auto iterator = calorie_diary.begin();
    if( days_ago >= calorie_diary.size() ) {
        debugmsg(
            "trying to access calorie diary from %d days ago, but the diary only contains %d days",
            days_ago, calorie_diary.size() );
        return 0;
    }
    std::advance( iterator, days_ago );

    int result{};

    if( type == "spent" ) {
        result = iterator->spent;
    } else if( type == "gained" ) {
        result = iterator->gained;
    } else if( type == "ingested" ) {
        result = iterator->ingested;
    } else if( type == "total" ) {
        result = iterator->total();
    }

    return result;
}

void avatar::log_activity_level( float level )
{
    calorie_diary.front().activity_levels[level]++;
}

avatar::daily_calories::daily_calories()
{
    activity_levels.emplace( NO_EXERCISE, 0 );
    activity_levels.emplace( LIGHT_EXERCISE, 0 );
    activity_levels.emplace( MODERATE_EXERCISE, 0 );
    activity_levels.emplace( BRISK_EXERCISE, 0 );
    activity_levels.emplace( ACTIVE_EXERCISE, 0 );
    activity_levels.emplace( EXTRA_EXERCISE, 0 );
}

void avatar::daily_calories::serialize( JsonOut &json ) const
{
    json.start_object();

    json.member( "spent", spent );
    json.member( "gained", gained );
    json.member( "ingested", ingested );
    save_activity( json );

    json.end_object();
}

void avatar::daily_calories::deserialize( const JsonObject &data )
{
    data.read( "spent", spent );
    data.read( "gained", gained );
    data.read( "ingested", ingested );
    if( data.has_member( "activity" ) ) {
        read_activity( data );
    }
}

void avatar::daily_calories::save_activity( JsonOut &json ) const
{
    json.member( "activity" );
    json.start_array();
    for( const std::pair<const float, int> &level : activity_levels ) {
        if( level.second > 0 ) {
            json.start_array();
            json.write( level.first );
            json.write( level.second );
            json.end_array();
        }
    }
    json.end_array();
}

void avatar::daily_calories::read_activity( const JsonObject &data )
{
    if( data.has_array( "activity" ) ) {
        double act_level;
        for( JsonArray ja : data.get_array( "activity" ) ) {
            act_level = ja.next_float();
            activity_levels[ act_level ] = ja.next_int();
        }
        return;
    }
    // Fallback to legacy format for backward compatibility
    JsonObject jo = data.get_object( "activity" );
    for( const std::pair<const std::string, float> &member : activity_levels_map ) {
        int times;
        if( !jo.read( member.first, times ) ) {
            continue;
        }
        activity_levels.at( member.second ) = times;
    }
}

std::string avatar::total_daily_calories_string() const
{
    const std::string header_string =
        colorize( "       Minutes at each exercise level                  Calories per day",
                  c_white ) + "\n" +
        colorize( "  Day  Sleep None Light Moderate Brisk Active Extra    Gained  Spent  Total",
                  c_yellow ) + "\n";
    const std::string format_string =
        " %4d  %4d   %4d  %4d     %4d  %4d   %4d  %4d    %6d %6d";

    const float no_ex_thresh = ( SLEEP_EXERCISE + NO_EXERCISE ) / 2.0f;
    const float light_ex_thresh = ( NO_EXERCISE + LIGHT_EXERCISE ) / 2.0f;
    const float mod_ex_thresh = ( LIGHT_EXERCISE + MODERATE_EXERCISE ) / 2.0f;
    const float brisk_ex_thresh = ( MODERATE_EXERCISE + BRISK_EXERCISE ) / 2.0f;
    const float active_ex_thresh = ( BRISK_EXERCISE + ACTIVE_EXERCISE ) / 2.0f;
    const float extra_ex_thresh = ( ACTIVE_EXERCISE + EXTRA_EXERCISE ) / 2.0f;

    std::string ret = header_string;

    // Start with today in the first row, day number from start of the Cataclysm
    int today = day_of_season<int>( calendar::now( world() ) ) + 1;
    int day_offset = 0;
    for( const daily_calories &day : calorie_diary ) {
        // Yes, this is clunky.
        // Perhaps it should be done in log_activity_level? But that's called a lot more often.
        int sleep_exercise = 0;
        int no_exercise = 0;
        int light_exercise = 0;
        int moderate_exercise = 0;
        int brisk_exercise = 0;
        int active_exercise = 0;
        int extra_exercise = 0;
        for( const std::pair<const float, int> &level : day.activity_levels ) {
            if( level.second > 0 ) {
                if( level.first < no_ex_thresh ) {
                    sleep_exercise += level.second;
                } else if( level.first < light_ex_thresh ) {
                    no_exercise += level.second;
                } else if( level.first < mod_ex_thresh ) {
                    light_exercise += level.second;
                } else if( level.first < brisk_ex_thresh ) {
                    moderate_exercise += level.second;
                } else if( level.first < active_ex_thresh ) {
                    brisk_exercise += level.second;
                } else if( level.first < extra_ex_thresh ) {
                    active_exercise += level.second;
                } else {
                    extra_exercise += level.second;
                }
            }
        }
        std::string row_data = string_format( format_string, today + day_offset--,
                                              5 * sleep_exercise,
                                              5 * no_exercise,
                                              5 * light_exercise,
                                              5 * moderate_exercise,
                                              5 * brisk_exercise,
                                              5 * active_exercise,
                                              5 * extra_exercise,
                                              day.gained, day.spent );
        // Alternate gray and white text for row data
        if( day_offset % 2 == 0 ) {
            ret += colorize( row_data, c_white );
        } else {
            ret += colorize( row_data, c_light_gray );
        }

        // Color-code each day's net calories
        std::string total_kcals = string_format( " %6d", day.total() );
        if( day.total() > 4000 ) {
            ret += colorize( total_kcals, c_light_cyan );
        } else if( day.total() > 2000 ) {
            ret += colorize( total_kcals, c_cyan );
        } else if( day.total() > 250 ) {
            ret += colorize( total_kcals, c_light_blue );
        } else if( day.total() < -4000 ) {
            ret += colorize( total_kcals, c_pink );
        } else if( day.total() < -2000 ) {
            ret += colorize( total_kcals, c_red );
        } else if( day.total() < -250 ) {
            ret += colorize( total_kcals, c_light_red );
        } else {
            ret += colorize( total_kcals, c_light_gray );
        }
        ret += "\n";
    }
    return ret;
}

std::set<character_id> avatar::get_followers() const
{
    return follower_ids;
}

std::set<character_id> avatar::get_known_faction_representatives() const
{
    return identity_.faction_representatives;
}

ccb::sim::ActorCapabilities avatar::capabilities() const
{
    return ccb::sim::ActorCapabilities::for_humanoid_character();
}

std::unique_ptr<talker> avatar::make_talker()
{
    return std::make_unique<talker_avatar>( this );
}

std::unique_ptr<const_talker> avatar::make_const_talker() const
{
    return std::make_unique<talker_avatar_const>( this );
}

void avatar::translocate( const std::set<tripoint_bub_ms> &targets )
{
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr );
    translocators.translocate( *wr, targets );
}

std::unique_ptr<talker> talker::create( avatar &me )
{
    return std::make_unique<talker_avatar>( &me );
}
std::unique_ptr<talker> talker::create( avatar *me )
{
    return std::make_unique<talker_avatar>( me );
}

void avatar::set_pos_abs_only( const tripoint_abs_ms &loc )
{
    Creature::set_pos_abs_only( loc );
}

npc &avatar::get_shadow_npc()
{
    if( !shadow_npc ) {
        shadow_npc = std::make_unique<npc>();
        shadow_npc->op_of_u.trust = 10;
        shadow_npc->op_of_u.value = 10;
        shadow_npc->set_attitude( NPCATT_FOLLOW );
    }
    return *shadow_npc;
}

void avatar::export_as_npc( const cata_path &path )
{
    swap_character( get_shadow_npc() );
    get_shadow_npc().export_to( path );
    swap_character( get_shadow_npc() );
}

void avatar::power_bionics()
{
    ccb::sim::prompts::show_power_bionics( *this );
}

void avatar::power_mutations()
{
    ccb::sim::prompts::show_power_mutations( *this );
}

void monster_visible_info::remove_npc( npc *n )
{
    for( auto &t : unique_types ) {
        t.erase( std::remove_if( t.begin(), t.end(), [n]( const safe_reference<Creature> &entry ) {
            return !entry || entry.get() == n;
        } ), t.end() );
    }
}
