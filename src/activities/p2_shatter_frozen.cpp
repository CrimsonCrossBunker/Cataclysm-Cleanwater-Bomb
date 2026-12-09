#include "activities/p2_shatter_frozen.h"

#include <algorithm>
#include <climits>
#include <cmath>

#include "activities/player_activity.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/combat/damage.h"
#include "domains/character/bodypart.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_reload.h"
#include "domains/map/map.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "item.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const activity_id ACT_SHATTER_FROZEN( "ACT_SHATTER_FROZEN" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_stab( "stab" );
static const flag_id json_flag_DIG_TOOL( "DIG_TOOL" );
static const quality_id qual_HAMMER( "HAMMER" );

const activity_id &shatter_frozen_activity_actor::get_type() const
{
    return ACT_SHATTER_FROZEN;
}

bool shatter_frozen_activity_actor::has_tool( const Character &who )
{
    const item_location tool = who.get_wielded_item();
    if( !tool ) {
        return false;
    }
    const int bash_dmg = ccb::domains::items::damage_melee( *tool, damage_bash );
    const int stab_dmg = ccb::domains::items::damage_melee( *tool, damage_stab );
    return bash_dmg >= 12 ||
           ( ccb::domains::items::get_quality( *tool, qual_HAMMER ) >= 1 && bash_dmg >= 4 ) ||
           ( stab_dmg >= 10 &&
             ( ccb::domains::items::get_quality( *tool, qual_HAMMER ) >= 2 ||
               tool->has_flag( json_flag_DIG_TOOL ) ) );
}

int shatter_frozen_activity_actor::strike_damage( const Character &who )
{
    const item_location tool = who.get_wielded_item();
    if( !tool || !has_tool( who ) ) {
        return 0;
    }
    const int bash_dmg = ccb::domains::items::damage_melee( *tool, damage_bash );
    const int stab_dmg = ccb::domains::items::damage_melee( *tool, damage_stab );
    const bool pick = stab_dmg >= 10 &&
                      ( ccb::domains::items::get_quality( *tool, qual_HAMMER ) >= 2 ||
                        tool->has_flag( json_flag_DIG_TOOL ) );
    const double skill = who.get_skill_level( damage_bash->skill );
    const double force = bash_dmg + who.get_str() + ( pick ? stab_dmg : 0 );
    return std::max( 1, static_cast<int>( std::lround( force * ( 1.0 + 0.05 * skill ) ) ) );
}

int shatter_frozen_activity_actor::strike_moves( const Character &who )
{
    const item_location tool = who.get_wielded_item();
    return tool ? std::max( 25, who.attack_speed( *tool ) ) : 0;
}

int shatter_frozen_activity_actor::estimated_moves( const Character &who, const monster &target )
{
    if( target.is_dead() || !target.is_weather_frozen() ) {
        return 0;
    }
    const int force = strike_damage( who );
    const int damage = static_cast<int>(
                           ( force - target.get_armor_type( damage_bash, bodypart_id( "torso" ) ) ) *
                           ( target.is_deep_frozen() ? 1.5 : 1.2 ) );
    if( force <= 0 || damage <= 0 ) {
        return 0;
    }
    const int hits = std::max( 1, ( target.get_hp() + damage - 1 ) / damage );
    return hits * strike_moves( who );
}

void shatter_frozen_activity_actor::start( player_activity &act, Character &who )
{
    if( !has_tool( who ) ) {
        ccb::activities::shatter_frozen::report_tool_failure( who );
        act.set_to_null();
        return;
    }
    act.moves_total = INT_MAX;
    act.moves_left = INT_MAX;
}

void shatter_frozen_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !has_tool( who ) ) {
        ccb::activities::shatter_frozen::report_tool_failure( who );
        act.set_to_null();
        return;
    }
    const ccb::sim::WorldRuntime *const rt = who.world();
    if( rt == nullptr || rt->creatures() == nullptr || rt->active_map_context() == nullptr ) {
        act.set_to_null();
        return;
    }
    const shared_ptr_fast<monster> target = rt->creatures()->find_by_uid( target_uid );
    map &here = rt->current_map();
    if( !target || target->is_dead() || !target->is_weather_frozen() ||
        target->posz() != who.posz() || rl_dist( who.pos_bub( here ), target->pos_bub( here ) ) > 1 ||
        !who.sees( here, *target ) ||
        !here.clear_path( who.pos_bub( here ), target->pos_bub( here ), 1, 1, 100 ) ) {
        who.add_msg_if_player( m_info, _( "You can no longer smash that frozen creature." ) );
        act.set_to_null();
        return;
    }
    const int force = strike_damage( who );
    const damage_instance impact( damage_bash, force );
    const character_action_guard lifetime( who );
    const safe_reference<map> context = here.get_context_reference();
    const std::uint64_t generation = act.identity_generation();
    const diag_value previous_shatter = target->get_value( "frozen_shattered" );
    target->set_value( "frozen_shattered", "yes" );
    who.mod_moves( -strike_moves( who ) );
    who.mod_stamina( -100 );
    const dealt_damage_instance dealt = target->deal_damage( &who, bodypart_id( "torso" ), impact );
    if( !target->is_dead_state() ) {
        target->set_value( "frozen_shattered", previous_shatter );
    }
    if( !lifetime || !context || act.identity_generation() != generation || act.actor.get() != this ) {
        return;
    }
    sounds::sound( here.world(), target->pos_bub( here ), 12, sounds::sound_t::combat, _( "crunch!" ), true );
    if( dealt.total_damage() == 0 ) {
        who.add_msg_if_player( m_info, _( "Your tool cannot break through its frozen armor." ) );
        act.set_to_null();
        return;
    }
    if( target->is_dead_state() ) {
        target->check_dead_state( &here );
        if( !lifetime || !context || act.identity_generation() != generation || act.actor.get() != this ) {
            return;
        }
        who.add_msg_if_player( m_good, _( "You smash the frozen %s apart." ), target->name() );
        act.set_to_null();
    }
}

void shatter_frozen_activity_actor::finish( player_activity &act, Character & )
{
    act.set_to_null();
}

void shatter_frozen_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "target_uid", target_uid );
    jsout.end_object();
}

std::unique_ptr<activity_actor> shatter_frozen_activity_actor::deserialize( JsonValue &jsin )
{
    const JsonObject data = jsin.get_object();
    std::int64_t target_uid = 0;
    data.read( "target_uid", target_uid );
    return std::make_unique<shatter_frozen_activity_actor>( target_uid );
}

namespace ccb::activities::shatter_frozen
{
std::vector<std::pair<std::int64_t, std::string>> collect_targets( const Character &who, const map &here )
{
    std::vector<std::pair<std::int64_t, std::string>> targets;
    const ccb::sim::WorldRuntime *const rt = who.world();
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return targets;
    }
    for( const monster &mon : rt->creatures()->all_monsters() ) {
        if( mon.is_weather_frozen() && !mon.is_dead() && mon.posz() == who.posz() &&
            rl_dist( mon.pos_bub( here ), who.pos_bub( here ) ) <= 1 && who.sees( here, mon ) &&
            here.clear_path( who.pos_bub( here ), mon.pos_bub( here ), 1, 1, 100 ) ) {
            targets.emplace_back( mon.uid().get_value(), mon.name() );
        }
    }
    return targets;
}

void report_tool_failure( const Character &who )
{
    if( const item_location tool = who.get_wielded_item() ) {
        who.add_msg_if_player( m_info, _( "That frozen creature looks too hard to smash with your %s." ),
                               tool->tname() );
    } else {
        who.add_msg_if_player( m_info,
                               _( "That frozen creature looks too hard to smash with your bare hands." ) );
    }
}

void prompt_and_start( Character &who, const std::vector<std::pair<std::int64_t, std::string>> &targets )
{
    if( !shatter_frozen_activity_actor::has_tool( who ) ) {
        report_tool_failure( who );
        return;
    }
    const ccb::sim::WorldRuntime *const rt = who.world();
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return;
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( targets.size() );
    for( std::size_t index = 0; index < targets.size(); ++index ) {
        const shared_ptr_fast<monster> target = rt->creatures()->find_by_uid( targets[index].first );
        const int moves = target ? shatter_frozen_activity_actor::estimated_moves( who, *target ) : 0;
        const std::string label = moves > 0 ?
                                  string_format( _( "%1$s (about %2$d action points)" ), targets[index].second, moves ) :
                                  string_format( _( "%s (your tool cannot break through its frozen armor)" ),
                                          targets[index].second );
        options.push_back( { std::to_string( index ), label, moves > 0 } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                who.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "game::shatter_frozen", _( "Smash which frozen creature?" ), std::move( options ) ) );
    if( ans == nullptr || ans->cancelled ) {
        return;
    }
    std::optional<std::size_t> selected_idx;
    if( ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<std::size_t>( *ans->selected_index ) < targets.size() ) {
        selected_idx = static_cast<std::size_t>( *ans->selected_index );
    } else if( !ans->selected_id.empty() ) {
        for( std::size_t index = 0; index < targets.size(); ++index ) {
            if( std::to_string( index ) == ans->selected_id ) {
                selected_idx = index;
                break;
            }
        }
    }
    if( !selected_idx ) {
        return;
    }
    const std::int64_t uid = targets[*selected_idx].first;
    const shared_ptr_fast<monster> target = rt->creatures()->find_by_uid( uid );
    if( target && shatter_frozen_activity_actor::estimated_moves( who, *target ) > 0 ) {
        who.assign_activity( shatter_frozen_activity_actor( uid ) );
    }
}
} // namespace ccb::activities::shatter_frozen
