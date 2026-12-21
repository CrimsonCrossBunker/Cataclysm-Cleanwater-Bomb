#include "domains/character/player_session_state.h"
#include "domains/character/world_ui_session.h"

#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_path.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/systems/debug.h"
#include "domains/character/diary.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/flag.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "item.h"
#include "domains/items/item_reload.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "core/map_fwd.h"
#include "domains/map/map_memory.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "domains/character/player_identity.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_character.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"

static const faction_id faction_your_followers( "your_followers" );
static const mfaction_str_id monfaction_player( "player" );

namespace ccb::domains::character
{

WorldUiSessionState &world_ui_session( const ccb::sim::WorldRuntime &wr )
{
    std::shared_ptr<void> slot = wr.get_or_init_cache_slot(
                                     ccb::sim::WorldDomainSlot::ui_session,
    []() -> std::shared_ptr<void> {
        return std::make_shared<WorldUiSessionState>();
    } );
    return *static_cast<WorldUiSessionState *>( slot.get() );
}

WorldUiSessionState *world_ui_session_opt( const ccb::sim::WorldRuntime *wr )
{
    if( wr == nullptr ) {
        return nullptr;
    }
    return &world_ui_session( *wr );
}

} // namespace ccb::domains::character

namespace
{
bool is_mp_player_proxy_npc( const npc &actor )
{
    const auto *tag = actor.maybe_get_value( "mp_proxy" );
    return tag != nullptr && tag->is_str() && tag->str() == "1";
}
} // namespace

void monster_visible_info::remove_npc( npc *n )
{
    for( auto &t : unique_types ) {
        t.erase( std::remove_if( t.begin(), t.end(), [n]( const safe_reference<Creature> &entry ) {
            return !entry || entry.get() == n;
        } ), t.end() );
    }
}

namespace ccb::domains::character
{

PlayerSessionState::PlayerSessionState() :
    player_map_memory( std::make_unique<map_memory>() )
{
    active_point_of_interest.pos = tripoint_abs_omt::invalid;
    calorie_diary.emplace_front();
}

PlayerSessionState::~PlayerSessionState() = default;
PlayerSessionState::PlayerSessionState( PlayerSessionState && ) noexcept = default;
PlayerSessionState &PlayerSessionState::operator=( PlayerSessionState && ) noexcept = default;

bool has_player_session( const Character &who ) noexcept
{
    return who.mind().player_session_ptr() != nullptr;
}

PlayerSessionState *player_session_ptr( Character &who ) noexcept
{
    return who.mind().player_session_ptr();
}

const PlayerSessionState *player_session_ptr( const Character &who ) noexcept
{
    return who.mind().player_session_ptr();
}

PlayerSessionState &player_session( Character &who )
{
    return who.mind().ensure_player_session();
}

const PlayerSessionState &player_session( const Character &who )
{
    const PlayerSessionState *const ps = who.mind().player_session_ptr();
    cata_assert( ps != nullptr );
    return *ps;
}

std::string get_save_id( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    if( ps == nullptr || ps->save_id.empty() ) {
        return who.identity().name;
    }
    return ps->save_id;
}

void set_save_id( Character &who, const std::string &id )
{
    player_session( who ).save_id = id;
}

const player_id &get_player_id( const Character &who )
{
    static const player_id empty_id;
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr ? ps->local_player_id : empty_id;
}

void assign_new_player_id( Character &who )
{
    const auto replay_identity = ccb::domains::character::next_replay_profile_identity( get_save_id( who ) );
    player_session( who ).local_player_id =
        replay_identity ? player_id( *replay_identity ) : create_player_id();
}

void ensure_player_id( Character &who )
{
    if( !get_player_id( who ).valid() ) {
        assign_new_player_id( who );
    }
}

void control_npc( Character &who, npc &np, const bool debug )
{
    if( is_mp_player_proxy_npc( np ) ) {
        debugmsg( "control_npc() called on multiplayer actor %s", np.identity().name );
        return;
    }
    if( !np.is_player_ally() ) {
        debugmsg( "control_npc() called on non-allied npc %s", np.identity().name );
        return;
    }
    ccb::sim::WorldRuntime *const wr = who.world();
    if( wr != nullptr && wr->controls() != nullptr && wr->controls()->is_claimed( np ) ) {
        debugmsg( "control_npc() called on a controlled actor %s", np.identity().name );
        return;
    }
    npc &shadow = get_shadow_npc( who );
    ccb::domains::character::swap_character( who,  shadow );
    std::swap( shadow, np );
    ccb::domains::character::swap_character( who,  shadow );

    transfer_missions_to( np, who );
    get_kill_statistics( who ).take_over( get_kill_statistics( np ) );
    if( wr != nullptr ) {
        ccb::domains::game::bind_local_player_control( *wr );
    }
    PlayerSessionState &ps = player_session( who );
    ps.follower_ids.erase( who.getID() );
    ps.follower_ids.insert( np.getID() );
    np.set_fac( faction_your_followers );
    if( wr != nullptr ) {
        ccb::domains::game::reset_light_level( *wr );
    }
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
        ccb::domains::maps::set_lightmap_cache_dirty( here, z );
    }
    const bool z_level_changed = ccb::domains::game::vertical_shift( *wr, who.posz() );
    ccb::domains::game::update_map( *wr, who, z_level_changed );
    character_mood_face( who, true );

    if( wr->events() != nullptr ) {
        wr->events()->send<event_type::game_avatar_new>( /*is_new_game=*/false, debug, who.getID(),
                who.identity().name,
                who.identity().custom_profession );
    }

    ccb::sim::scripting::domain_script_port( wr ).dispatch_native_hook(
    "on_control_npc", {
        { "avatar", static_cast<const Character *>( &who ) },
        { "npc", static_cast<const Character *>( &np ) },
        { "debug", debug }
    } );
}

void control_npc_menu( Character &who, const bool debug )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    std::vector<shared_ptr_fast<npc>> followers;
    if( wr != nullptr && wr->overmaps() != nullptr ) {
        overmapbuffer &omb = *wr->overmaps();
        for( const character_id &elem : ccb::domains::game::get_follower_list( *wr ) ) {
            shared_ptr_fast<npc> follower = omb.find_npc( elem );
            if( follower && !is_mp_player_proxy_npc( *follower ) &&
                ( wr->controls() == nullptr || !wr->controls()->is_claimed( *follower ) ) ) {
                followers.emplace_back( follower );
            }
        }
    }
    if( followers.empty() ) {
        ccb::sim::messages::push( who.world(), m_info, "%s",
                                  _( "There's no one to take control of!" ) );
        return;
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( followers.size() );
    for( size_t i = 0; i < followers.size(); ++i ) {
        options.push_back( {
            std::to_string( followers[i]->getID().get_value() ),
            followers[i]->get_name(),
            true
        } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                who.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "avatar::control_npc_menu", _( "Take control of follower" ),
                    std::move( options ), true ) );
    if( ans == nullptr || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<size_t>( *ans->selected_index ) >= followers.size() ) {
        return;
    }
    control_npc( who, *followers[*ans->selected_index], debug );
}

diary *get_avatar_diary( Character &who )
{
    PlayerSessionState &ps = player_session( who );
    if( ps.a_diary == nullptr ) {
        ps.a_diary = std::make_unique<diary>( who.world() );
    } else if( who.world() != nullptr ) {
        ps.a_diary->bind_world( who.world() );
    }
    return ps.a_diary.get();
}

void set_pos_abs_only( Character &who, const tripoint_abs_ms &loc )
{
    who.Creature::set_pos_abs_only( loc );
}

monster_visible_info &get_mon_visible( Character &who )
{
    return player_session( who ).mon_visible;
}

const monster_visible_info &get_mon_visible( const Character &who )
{
    return player_session( who ).mon_visible;
}

std::set<character_id> get_followers( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr ? ps->follower_ids : std::set<character_id>{};
}

std::set<character_id> get_known_faction_representatives( const Character &who )
{
    return who.identity().faction_representatives;
}

npc &get_shadow_npc( Character &who )
{
    PlayerSessionState &ps = player_session( who );
    if( !ps.shadow_npc ) {
        ps.shadow_npc = std::make_unique<npc>();
        ps.shadow_npc->op_of_u.trust = 10;
        ps.shadow_npc->op_of_u.value = 10;
        ps.shadow_npc->set_attitude( NPCATT_FOLLOW );
    }
    return *ps.shadow_npc;
}

void export_as_npc( Character &who, const cata_path &path )
{
    npc &shadow = get_shadow_npc( who );
    ccb::domains::character::swap_character( who,  shadow );
    shadow.export_to( path );
    ccb::domains::character::swap_character( who,  shadow );
}

teleporter_list &translocators( Character &who )
{
    return player_session( who ).translocators;
}

const teleporter_list &translocators( const Character &who )
{
    return player_session( who ).translocators;
}

std::set<character_id> &follower_ids( Character &who )
{
    return player_session( who ).follower_ids;
}

const std::set<character_id> &follower_ids( const Character &who )
{
    return player_session( who ).follower_ids;
}

int &movecounter( Character &who )
{
    return player_session( who ).movecounter;
}

int movecounter( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr ? ps->movecounter : 0;
}

units::energy &power_prev_turn( Character &who )
{
    return player_session( who ).power_prev_turn;
}

units::energy power_prev_turn( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr ? ps->power_prev_turn : 0_kJ;
}

units::energy &power_balance( Character &who )
{
    return player_session( who ).power_balance;
}

units::energy power_balance( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr ? ps->power_balance : 0_kJ;
}

vproto_id &starting_vehicle( Character &who )
{
    return player_session( who ).starting_vehicle;
}

std::vector<mtype_id> &starting_pets( Character &who )
{
    return player_session( who ).starting_pets;
}

bool &dialogue_by_radio( Character &who )
{
    return player_session( who ).dialogue_by_radio;
}

std::string &dialogue_remote_name( Character &who )
{
    return player_session( who ).dialogue_remote_name;
}

bool &aim_cache_dirty( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    cata_assert( ps != nullptr );
    return ps->aim_cache_dirty;
}

std::optional<item::reload_option> select_unambiguous_ammo( Character &you,
        const item_location &loc, bool empty );
item::reload_option select_ammo_via_choice_session( Character &you,
        const item_location &loc, bool prompt, bool empty );

} // namespace ccb::domains::character

std::string_view Character::script_actor_kind() const
{
    return mind_.player_session != nullptr ? "avatar" : "character";
}

bool Character::triggers_grab_theft_prompt() const
{
    return mind_.player_session != nullptr;
}

bool Character::can_manage_basecamp() const
{
    return mind_.player_session != nullptr;
}

bool Character::matches_gun_targeting_mask( const bool players, bool, bool ) const
{
    return mind_.player_session != nullptr ? players : false;
}

mfaction_id Character::get_monster_faction() const
{
    return monfaction_player.id();
}

faction *Character::get_faction() const
{
    if( mind_.player_session == nullptr ) {
        return nullptr;
    }
    const ccb::sim::WorldRuntime *const wr = world();
    return wr != nullptr && wr->factions() != nullptr ? wr->factions()->get( faction_your_followers ) :
           nullptr;
}

bool Character::is_ally( const Character &p ) const
{
    if( p.getID() == getID() ) {
        return true;
    }
    if( p.mind().player_session_ptr() != nullptr ) {
        return get_faction() != nullptr && get_faction() == p.get_faction();
    }
    return p.is_ally( *this );
}

bool Character::is_obeying( const Character &p ) const
{
    if( p.getID() == getID() ) {
        return true;
    }
    if( p.mind().player_session_ptr() != nullptr ) {
        return false;
    }
    return p.is_obeying( *this );
}

ccb::sim::ActorCapabilities Character::capabilities() const
{
    if( mind_.player_session != nullptr ) {
        return ccb::sim::ActorCapabilities::for_humanoid_character();
    }
    return ccb::sim::ActorCapabilities::for_autonomous_npc();
}

std::unique_ptr<talker> Character::make_talker()
{
    return std::make_unique<talker_character>( this );
}

std::unique_ptr<const_talker> Character::make_const_talker() const
{
    return std::make_unique<talker_character_const>( this );
}

void Character::translocate( const std::set<tripoint_bub_ms> &targets )
{
    auto *const ps = mind_.player_session_ptr();
    if( ps == nullptr ) {
        return;
    }
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr );
    ps->translocators.translocate( *wr, targets );
}

void Character::register_follower( const character_id &id )
{
    if( auto *const ps = mind_.player_session_ptr() ) {
        ps->follower_ids.insert( id );
    }
}

monster_visible_info *Character::get_mon_visible_ptr()
{
    auto *const ps = mind_.player_session_ptr();
    return ps != nullptr ? &ps->mon_visible : nullptr;
}

const monster_visible_info *Character::get_mon_visible_ptr() const
{
    const auto *const ps = mind_.player_session_ptr();
    return ps != nullptr ? &ps->mon_visible : nullptr;
}

ccb::domains::character::zone_sort_viewport_t *Character::zone_sort_viewport_ptr()
{
    auto *const ps = mind_.player_session_ptr();
    return ps != nullptr ? &ps->zone_sort_viewport : nullptr;
}

const ccb::domains::character::zone_sort_viewport_t *Character::zone_sort_viewport_ptr() const
{
    const auto *const ps = mind_.player_session_ptr();
    return ps != nullptr ? &ps->zone_sort_viewport : nullptr;
}

const std::string &Character::get_preferred_aiming_mode() const
{
    static const std::string empty;
    const auto *const ps = mind_.player_session_ptr();
    return ps != nullptr ? ps->preferred_aiming_mode : empty;
}

void Character::set_preferred_aiming_mode( const std::string &mode )
{
    if( auto *const ps = mind_.player_session_ptr() ) {
        ps->preferred_aiming_mode = mode;
    }
}

void Character::reset_for_chargen()
{
    ccb::sim::WorldRuntime *const saved_world = world();
    const character_id saved_id = identity_.id;
    const auto saved_player_control = identity_.player_control_;
    const bool has_session = static_cast<bool>( mind_.player_session );
    *this = has_session ? Character() : Character( no_player_session_tag{} );
    identity_.id = saved_id;
    identity_.player_control_ = saved_player_control;
    if( saved_world != nullptr ) {
        bind_world( saved_world );
        last_updated = calendar::now( saved_world );
    }
}

item::reload_option Character::select_ammo( const item_location &base, bool prompt,
        bool empty )
{
    if( mind_.player_session == nullptr || !base ) {
        return item::reload_option();
    }
    if( !prompt ) {
        if( std::optional<item::reload_option> unambiguous =
                ccb::domains::character::select_unambiguous_ammo( *this, base, empty ) ) {
            return *unambiguous;
        }
    }
    return ccb::domains::character::select_ammo_via_choice_session( *this, base, prompt, empty );
}

namespace
{
bool invoke_lua_item_use( Character &who, item *used, const tripoint_bub_ms &pt,
                          int pre_obtain_moves )
{
    const character_action_guard lifetime( who );
    if( !lifetime || used == nullptr ||
        !ccb::sim::scripting::domain_script_port( who.world() ).has_platform_item_use_handler(
            used->typeId().str() ) ) {
        return false;
    }
    if( used->is_broken() ) {
        who.add_msg_if_player( m_bad, _( "Your %s was broken and won't turn on." ), used->tname() );
        if( pre_obtain_moves >= 0 ) {
            who.set_moves( pre_obtain_moves );
        }
        return false;
    }
    if( !ccb::domains::items::ammo_sufficient( *used, &who ) ) {
        if( pre_obtain_moves >= 0 ) {
            who.set_moves( pre_obtain_moves );
        }
        return false;
    }
    map &here = who.active_map();
    const auto context = here.get_context_reference();
    const auto used_reference = used->get_safe_reference();
    const std::uint64_t activity_generation = who.mind().activity.identity_generation();
    const std::optional<int> result =
        ccb::sim::scripting::domain_script_port( who.world() ).invoke_platform_item_use_handler(
            &who, *used, &here, ccb::sim::scripting::to_domain_point3( pt ) );
    if( !lifetime || !context ) {
        return false;
    }
    if( !result ) {
        if( who.mind().activity.identity_generation() == activity_generation &&
            pre_obtain_moves >= 0 ) {
            who.set_moves( pre_obtain_moves );
        }
        return false;
    }
    item *actually_used = used_reference.get();
    if( result.value() <= 0 || actually_used == nullptr ) {
        return false;
    }
    ccb::domains::items::activation_consume( *actually_used, result.value(), pt, &who );
    actually_used = used_reference.get();
    if( actually_used != nullptr &&
        ( actually_used->has_flag( flag_SINGLE_USE ) ||
          ccb::domains::items::is_bionic( *actually_used ) ) ) {
        if( actually_used->count_by_charges() && actually_used->charges > 1 ) {
            actually_used->charges -= 1;
        } else {
            who.i_rem( actually_used );
        }
        return true;
    }
    return false;
}
} // namespace

bool Character::invoke_item( item *used )
{
    return invoke_item( used, pos_bub() );
}

bool Character::invoke_item( item *used, const tripoint_bub_ms &pt,
                             int pre_obtain_moves )
{
    if( used == nullptr ) {
        return false;
    }
    const std::map<std::string, use_function> &use_methods = used->type->use_methods;
    const int num_methods = use_methods.size();

    const bool has_relic = ccb::domains::items::has_relic_activation( *used ) &&
                           ccb::domains::items::can_use_relic( *used, *this );
    const bool has_lua_use =
        ccb::sim::scripting::domain_script_port( world() ).has_platform_item_use_handler(
            used->typeId().str() );
    const bool lua_only = use_methods.empty() && has_lua_use;
    if( use_methods.empty() && !has_relic && !has_lua_use ) {
        return false;
    } else if( lua_only && !has_relic ) {
        return invoke_lua_item_use( *this, used, pt, pre_obtain_moves );
    } else if( num_methods == 1 && !has_relic ) {
        return invoke_item( used, use_methods.begin()->first, pt, pre_obtain_moves );
    } else if( num_methods == 0 && has_relic ) {
        return ccb::domains::items::use_relic( *used, *this, pt );
    }
    if( mind_.player_session == nullptr ) {
        for( const auto &e : use_methods ) {
            if( e.second.can_call( *this, *used, pt ).success() ) {
                return invoke_item( used, e.first, pt, pre_obtain_moves );
            }
        }
        return false;
    }

    const std::string prompt_text = string_format( _( "What to do with your %s?" ), used->tname() );
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( num_methods + ( lua_only ? 1 : 0 ) + ( has_relic ? 1 : 0 ) );
    for( const auto &e : use_methods ) {
        const auto res = e.second.can_call( *this, *used, pt );
        options.push_back( { e.first, e.second.get_name(), res.success() } );
    }
    if( lua_only ) {
        options.push_back( { "lua_scripted", _( "Use scripted action" ), true } );
    }
    if( has_relic ) {
        options.push_back( { "use_relic", _( "Use relic" ), true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "Character::invoke_item", prompt_text, std::move( options ), true ) );
    if( ans == nullptr || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ) {
        if( pre_obtain_moves >= 0 ) {
            set_moves( pre_obtain_moves );
        }
        return false;
    }
    const int choice = *ans->selected_index;
    if( has_relic && choice == num_methods + ( lua_only ? 1 : 0 ) ) {
        return ccb::domains::items::use_relic( *used, *this, pt );
    }
    if( lua_only && choice == num_methods ) {
        return invoke_lua_item_use( *this, used, pt, pre_obtain_moves );
    }
    if( choice >= num_methods ) {
        return false;
    }

    const std::string &method = std::next( use_methods.begin(), choice )->first;
    return invoke_item( used, method, pt, pre_obtain_moves );
}
