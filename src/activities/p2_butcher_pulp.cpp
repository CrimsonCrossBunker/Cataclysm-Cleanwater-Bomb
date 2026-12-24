#include "activities/activity_actor.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_wait_service.h"
#include "activities/actor_defs_zone_multi.h"

#include "domains/systems/cata_scope_helpers.h"
#include <stdexcept>

#include "activities/activity_liquid_handling.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/butchery_requirements.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/crafting/craft_command.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/items/harvest.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"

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

static const activity_id ACT_BLEED( "ACT_BLEED" );
static const activity_id ACT_BUTCHER( "ACT_BUTCHER" );
static const activity_id ACT_BUTCHER_FULL( "ACT_BUTCHER_FULL" );
static const activity_id ACT_DISMEMBER( "ACT_DISMEMBER" );
static const activity_id ACT_DISSECT( "ACT_DISSECT" );
static const activity_id ACT_FIELD_DRESS( "ACT_FIELD_DRESS" );
static const activity_id ACT_QUARTER( "ACT_QUARTER" );
static const activity_id ACT_SKIN( "ACT_SKIN" );
static const skill_id skill_survival( "survival" );
static const skill_id skill_swimming( "swimming" );

void pulp_activity_actor::start( player_activity &act, Character &you )
{
    // indefinitely long so activity won't end until we pulp all the corpses
    // we then end the activity manually
    act.moves_total = calendar::INDEFINITELY_LONG;
    act.moves_left = calendar::INDEFINITELY_LONG;
    you.body_state().recoil = MAX_RECOIL;

    map &here = target_map( you );
    if( act.execution() == activity_execution::authoritative && placement.size() == 1 ) {
        operator_id = you.getID();
        origin = you.pos_abs();
        owned_target = *placement.begin();
    }

    if( !placement.empty() ) {
        for( const tripoint_abs_ms &pos_abs : placement ) {
            tripoint_bub_ms pos = here.get_bub( pos_abs );
            map_stack corpse_pile = here.i_at( pos );
            for( item &corpse : corpse_pile ) {
                if( !corpse.is_corpse() || !ccb::domains::items::can_revive( corpse ) ) {
                    // Don't smash non-rezing corpses or random items
                    continue;
                }
                if( ccb::domains::items::can_revive( corpse ) ) {
                    item_location corpse_loc( map_cursor( here, here.get_bub( pos_abs ) ), &corpse );
                    corpses.push_back( corpse_loc );
                }
            }
        }
    }
    pd = ccb::domains::game::calculate_character_ability_to_pulp( *you.world(), you );
}

void pulp_activity_actor::do_turn( player_activity &act, Character &you )
{
    map &here = target_map( you );
    if( owned_target && ( you.getID() != operator_id || you.pos_abs() != origin ||
                          !here.inbounds( *owned_target ) || you.is_dead_state() ) ) {
        act.set_to_null();
        return;
    }
    if( awaiting_confirmation ) {
        return;
    }

    // inverse loop, so we can pop the last element cheaply
    for( int i = corpses.size() - 1; i >= 0; --i ) {
        item *corpse = corpses[i].get_item();
        if( corpse && corpse->damage() < corpse->max_damage() &&
            ( !owned_target || ( corpses[i].where() == item_location::type::map &&
                                 corpses[i].pos_abs() == *owned_target ) ) ) {
            bool can_pulp = punch_corpse_once( *corpse, you, corpses[i].pos_bub( here ), here );
            if( awaiting_confirmation ) {
                return;
            }
            if( !can_pulp ) {
                ++unpulped_corpses_qty;
                corpses.pop_back();
                continue;
            }
            return; // pulp at most one corpse per turn
        } else {
            corpses.pop_back();
            if( !corpses.empty() ) {
                continue;
            }
        }
    }

    // If nothing to pulp, stop the activity.
    if( corpses.empty() ) {
        act.moves_total = 0;
        act.moves_left = 0;
    }
}

bool pulp_activity_actor::can_pulp( item &corpse, Character &you )
{

    if( !ccb::domains::items::can_revive( corpse ) ) {
        return false;
    }

    const mtype *corpse_mtype = ccb::domains::items::get_mtype( corpse );
    if( corpse_mtype == nullptr ) {
        debugmsg( string_format( "Tried to pulp not-a-corpse (id %s)", corpse.typeId().c_str() ) );
        return false;
    }

    if( you.world() == nullptr ) {
        return false;
    }

    if( !ccb::domains::game::can_pulp_acid_corpse( *you.world(), you, *corpse_mtype ) ) {
        acid_corpse = true;
        return false;
    }

    pd = ccb::domains::game::calculate_pulpability( *you.world(), you, *corpse_mtype, pd );

    if( !ccb::domains::game::can_pulp_corpse( *you.world(), pd ) ) {
        way_too_long_to_pulp = true;
        return false;
    }

    add_msg_debug( debugmode::DF_ACTIVITY, "corpse: %s\ntime to pulp: %s",
                   ccb::domains::items::get_corpse_name( corpse ),
                   to_string_writable( time_duration::from_seconds( pd.time_to_pulp ) ) );

    // 10 minutes
    if( pd.time_to_pulp > 600 && !too_long_to_pulp ) {
        if( owned_target ) {
            awaiting_confirmation = true;
            return false;
        }
        const std::string prompt_msg =
            _( "Pulping one or more corpses in this pile would take too much time.  Continue?" );
        if( ccb::sim::prompts::confirm_actor_item_yn(
                you, "p2_butcher_pulp::can_pulp", prompt_msg ) ) {
            too_long_to_pulp = true;
        } else {
            too_long_to_pulp_interrupted = true;
            return false;
        }
    }
    return true;
}

void pulp_activity_actor::confirm_long_pulp( bool accepted )
{
    if( !awaiting_confirmation ) {
        return;
    }
    awaiting_confirmation = false;
    if( accepted ) {
        too_long_to_pulp = true;
    } else if( !corpses.empty() ) {
        too_long_to_pulp_interrupted = true;
        ++unpulped_corpses_qty;
        corpses.pop_back();
    }
}

bool pulp_activity_actor::punch_corpse_once( item &corpse, Character &you,
        tripoint_bub_ms pos, map &here )
{
    if( !can_pulp( corpse, you ) ) {
        return false;
    }

    // how much damage you need to deal each second to match expected pulp time
    const float corpse_damage = 4000.0 / pd.time_to_pulp + float_corpse_damage_accum;
    float_corpse_damage_accum = corpse_damage - static_cast<int>( corpse_damage ) ;

    // Increase damage as we keep smashing ensuring we eventually smash the target.
    ccb::domains::items::mod_damage( corpse,  static_cast<int>( corpse_damage ) );
    if( corpse.damage() == corpse.max_damage() ) {
        ++num_corpses;
        corpse.set_flag( flag_PULPED );
    }

    // Magic number to adjust splatter density to subjective balance.
    if( ccb::sim::random::chance( you.world(),  15000 / pd.pulp_power ) ) {
        // Splatter some blood around
        // Splatter a bit more randomly, so that it looks cooler
        const int radius = pd.mess_radius + ccb::sim::random::ratio( you.world(),  pd.pulp_power,
                           500 ) + ccb::sim::random::ratio( you.world(),  pd.pulp_power, 1000 );
        const tripoint_bub_ms dest( pos + point( ccb::sim::random::range( you.world(),  -radius, radius ),
                                    ccb::sim::random::range( you.world(),  -radius, radius ) ) );
        const field_type_id type_blood = ( pd.mess_radius > 1 &&
                                           ccb::sim::random::ratio( you.world(),  pd.pulp_power, 10000 ) ) ?
                                         ccb::domains::items::get_mtype( corpse )->gibType() :
                                         ccb::domains::items::get_mtype( corpse )->bloodType();
        ccb::domains::maps::add_splatter_trail( here,  type_blood, pos, dest );
    }

    if( pd.stomps_only ) {
        ccb::domains::character::burn_energy_legs( you,  -pd.pulp_effort );
    } else if( pd.weapon_only ) {
        ccb::domains::character::burn_energy_arms( you,  -pd.pulp_effort );
    } else {
        ccb::domains::character::burn_energy_all( you,  -pd.pulp_effort );
    }

    if( ccb::sim::random::chance( you.world(),  128 ) ) {
        you.practice( skill_survival, 1, 2, true );
        you.practice( skill_swimming, 1, 5, true );
        if( pd.unknown_prof.has_value() ) {
            you.practice_proficiency( pd.unknown_prof.value(), 5_seconds );
        }
    }

    return true;
}

void pulp_activity_actor::finish( player_activity &act, Character &you )
{
    act.moves_left = 0;

    send_final_message( you );

    if( npc *you_npc = you.as_npc(); you_npc != nullptr && !owned_target ) {
        you_npc->revert_after_activity();
        you_npc->pulp_location.reset();
    } else {
        act.set_to_null();
    }
}

void pulp_activity_actor::send_final_message( Character &you ) const
{

    if( acid_corpse ) {
        you.add_msg_if_player( m_bad,
                               _( "You cannot pulp acid-filled corpses, they need to be slowly dismembered to prevent acid spraying on your skin." ) );
        return;
    }

    if( way_too_long_to_pulp && num_corpses == 0 ) {
        you.add_msg_player_or_npc( n_gettext(
                                       "You cannot pulp this corpse, for you have no tool heavy enough to deal with it quickly.",
                                       "You cannot pulp these corpses, for you have no tool heavy enough to deal with it quickly.",
                                       unpulped_corpses_qty ),
                                   n_gettext(
                                       "<npcname> cannot pulp this corpse without a heavier tool.",
                                       "<npcname> cannot pulp these corpses without a heavier tool.",
                                       unpulped_corpses_qty ) );
        return;
    }

    if( too_long_to_pulp_interrupted && num_corpses == 0 ) {
        you.add_msg_if_player( n_gettext(
                                   "You interrupted pulping of this corpse, for you have no tool heavy enough to deal with it quickly.",
                                   "You interrupted pulping of these corpses, for you have no tool heavy enough to deal with it quickly.",
                                   unpulped_corpses_qty ) );
        return;
    }

    if( !( you.world() != nullptr && you.world()->controls() != nullptr ?
           you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ) {
        you.add_msg_if_npc( n_gettext( "<npcname> finished pulping the corpse.",
                                       "<npcname> finished pulping the corpses.",
                                       unpulped_corpses_qty ) );
        if( way_too_long_to_pulp ) {
            you.add_msg_if_npc(
                n_gettext( "<npcname> left one corpse unpulped, for %1$s has no tool heavy enough to deal with it.",
                           "<npcname> left some corpses unpulped, for %1$s has no tool heavy enough to deal with it.",
                           unpulped_corpses_qty ),
                you.get_gender() ? pgettext( "npc", "he" ) : pgettext( "npc", "she" )
            );
        }
        return;
    }

    std::string msg = _( n_gettext( "You finished pulping the corpse.",
                                    "You finished pulping the corpses.",
                                    unpulped_corpses_qty ) );

    std::string tools;
    if( pd.can_cut_precisely ) {
        if( pd.cut_tool == pd.bash_tool ) {
            tools = string_format( _( "It took you some time, messing corpses with your trusty %1$s." ),
                                   pd.bash_tool );
        } else if( pd.stomps_only ) {
            tools = string_format(
                        _( "It took you some time, stomping corpses with nothing but your %1$s, and occasionally cutting it with a %2$s." ),
                        you.get_random_body_part_of_type( bp_type::leg )->accusative_multiple, pd.cut_tool );
        } else if( pd.weapon_only ) {
            tools = string_format(
                        _( "It took you some time, bashing corpses with your %1$s, with occasional cuts with a %2$s." ),
                        pd.bash_tool, pd.cut_tool );
        } else {
            tools = string_format(
                        _( "It took you some time, mixing your %1$s with powerful stomps, and occasional cuts with a %2$s." ),
                        pd.bash_tool, pd.cut_tool );
        }
    } else {
        if( pd.stomps_only ) {
            tools = string_format( _( "It took you some time, stomping corpses with nothing but your %1$s." ),
                                   you.get_random_body_part_of_type( bp_type::leg )->accusative_multiple );
        } else if( pd.weapon_only ) {
            tools = string_format( _( "It took you some time, bashing corpses with just your %1$s." ),
                                   pd.bash_tool );
        }
    }

    std::string skill;
    if( you.get_skill_level( skill_swimming ) < 2 ) {
        skill = _( "Heavy breathing, you think your form is far from perfect for such activities." );
    }

    std::string pry;
    if( pd.pry_tool == pd.bash_tool ) {
        // bail out
    } else if( pd.used_pry ) {
        pry = string_format(
                  _( "You praise yourself for bringing %1$s, it helped a lot with more armoured bits." ),
                  pd.pry_tool );
    } else if( pd.couldnt_use_pry ) {
        pry = _( "You also consider finding something like a crowbar, you had a really hard time without it." );
    }

    std::string final_message;

    final_message += msg;
    final_message += tools.empty() ? "" : "  " + tools;
    final_message += skill.empty() ? "" : "  " + skill;
    final_message += pry.empty() ? "" : "  " + pry;

    you.add_msg_if_player( final_message );

    if( way_too_long_to_pulp ) {
        you.add_msg_if_player(
            n_gettext( "You left one corpse unpulped, for you have no tool heavy enough to deal with it.",
                       "You left some corpses unpulped, for you have no tool heavy enough to deal with it.",
                       unpulped_corpses_qty )
        );
    }
}

void pulp_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "num_corpses", num_corpses );
    jsout.member( "corpses", corpses );
    jsout.member( "nominal_pulp_power", pd.nominal_pulp_power );
    jsout.member( "pulp_power", pd.pulp_power );
    jsout.member( "pulp_effort", pd.pulp_effort );
    jsout.member( "mess_radius", pd.mess_radius );
    jsout.member( "unpulped_corpses_qty", unpulped_corpses_qty );
    jsout.member( "can_pry_armor", pd.can_pry_armor );
    jsout.member( "too_long_to_pulp", too_long_to_pulp );
    jsout.member( "too_long_to_pulp_interrupted", too_long_to_pulp_interrupted );
    jsout.member( "way_too_long_to_pulp", way_too_long_to_pulp );
    jsout.member( "acid_corpse", acid_corpse );
    jsout.member( "stomps_only", pd.stomps_only );
    jsout.member( "weapon_only", pd.weapon_only );
    jsout.member( "can_cut_precisely", pd.can_cut_precisely );
    jsout.member( "used_pry", pd.used_pry );
    jsout.member( "couldnt_use_pry", pd.couldnt_use_pry );
    jsout.member( "bash_tool", pd.bash_tool );
    jsout.member( "cut_tool", pd.cut_tool );
    jsout.member( "pry_tool", pd.pry_tool );

    if( owned_target ) {
        jsout.member( "owned_target", *owned_target );
        jsout.member( "origin", origin );
        jsout.member( "operator_id", operator_id );
        jsout.member( "awaiting_confirmation", awaiting_confirmation );
        jsout.member( "float_corpse_damage_accum", float_corpse_damage_accum );
    }

    jsout.end_object();
}

std::unique_ptr<activity_actor> pulp_activity_actor::deserialize( JsonValue &jsin )
{
    pulp_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "num_corpses", actor.num_corpses );
    data.read( "corpses", actor.corpses );
    data.read( "pulp_power", actor.pd.pulp_power );
    // Backward compatibility introduced 2025-04-09
    if( !data.read( "nominal_pulp_power", actor.pd.nominal_pulp_power ) ) {
        actor.pd.nominal_pulp_power = actor.pd.pulp_power;
    }
    data.read( "pulp_effort", actor.pd.pulp_effort );
    data.read( "mess_radius", actor.pd.mess_radius );
    data.read( "unpulped_corpses_qty", actor.unpulped_corpses_qty );
    data.read( "can_pry_armor", actor.pd.can_pry_armor );
    data.read( "too_long_to_pulp", actor.too_long_to_pulp );
    data.read( "too_long_to_pulp_interrupted", actor.too_long_to_pulp_interrupted );
    data.read( "way_too_long_to_pulp", actor.way_too_long_to_pulp );
    data.read( "acid_corpse", actor.acid_corpse );
    data.read( "stomps_only", actor.pd.stomps_only );
    data.read( "weapon_only", actor.pd.weapon_only );
    data.read( "can_cut_precisely", actor.pd.can_cut_precisely );
    data.read( "used_pry", actor.pd.used_pry );
    data.read( "couldnt_use_pry", actor.pd.couldnt_use_pry );
    data.read( "bash_tool", actor.pd.bash_tool );
    data.read( "cut_tool", actor.pd.cut_tool );
    data.read( "pry_tool", actor.pd.pry_tool );

    if( data.has_member( "owned_target" ) ) {
        actor.owned_target.emplace();
        data.read( "owned_target", *actor.owned_target, true );
        data.read( "origin", actor.origin, true );
        data.read( "operator_id", actor.operator_id, true );
        data.read( "awaiting_confirmation", actor.awaiting_confirmation, true );
        data.read( "float_corpse_damage_accum", actor.float_corpse_damage_accum, true );
    }
    return actor.clone();
}

bool butchery_activity_actor::owns_work( Character &who )
{
    if( !operator_id.is_valid() ) {
        operator_id = who.getID();
        origin = who.pos_abs();
    }
    return operator_id == who.getID() && origin == who.pos_abs();
}

void butchery_activity_actor::release_corpses( Character &who )
{
    if( operator_id != who.getID() ) {
        return;
    }
    for( butchery_data &work : bd ) {
        if( work.corpse && activity_helpers::activity_item_owned_by( *work.corpse, who ) ) {
            activity_helpers::clear_activity_item( *work.corpse );
        }
    }
}

void butchery_activity_actor::start( player_activity &act, Character &who )
{
    if( !owns_work( who ) ) {
        act.set_to_null();
        return;
    }
    for( butchery_data &work : bd ) {
        if( accessible_butchery_corpse( who, work.corpse ) ) {
            if( !work.corpse_type ) {
                work.corpse_type = ccb::domains::items::get_mtype( *( work.corpse ) )->id;
            }
        }
    }
    if( !bd.empty() && accessible_butchery_corpse( who, bd.back().corpse ) ) {
        activity_helpers::reserve_activity_item( who, bd.back().corpse );
    }
}

void butchery_activity_actor::calculate_butchery_data( Character &you, butchery_data &this_bd )
{
    item_location &target = this_bd.corpse;
    item &corpse_item = *target;
    const mtype &corpse = *ccb::domains::items::get_mtype( *( target.get_item() ) );

    std::pair<float, requirement_id> butchery_reqs =
        corpse.harvest->get_butchery_requirements().get_fastest_requirements( &you,
                you.crafting_inventory(),
                corpse.size, this_bd.b_type );
    this_bd.req_speed_bonus = butchery_reqs.first;
    this_bd.req = butchery_reqs.second;
    this_bd.time_to_butcher = time_duration::from_moves( butcher_time_to_cut( you,
                              *this_bd.corpse.get_item(),
                              this_bd.b_type ) * this_bd.req_speed_bonus );
    this_bd.progress = time_duration::from_seconds(
                           corpse_item.get_var( butcher_progress_var( this_bd.b_type ), 0 ) * this_bd.time_to_butcher );

}

bool butchery_activity_actor::initiate_butchery( player_activity &act, Character &you,
        butchery_data &this_bd )
{
    const character_action_guard lifetime( you );
    map &here = target_map( you );
    const auto context = here.get_context_reference();
    const std::uint64_t generation = act.identity_generation();
    const auto unchanged = [&]() {
        return lifetime && context && act.identity_generation() == generation && act.actor.get() == this;
    };
    if( !accessible_butchery_corpse( you, this_bd.corpse ) ||
        !butcher_action_applicable( you, *this_bd.corpse, this_bd.b_type ) ||
        ( this_bd.allow_desecration && !this_bd.allow_theft &&
          !this_bd.corpse->is_owned_by( you, true ) ) ) {
        return false;
    }
    if( this_bd.allow_theft && !this_bd.corpse->is_owned_by( you, true ) &&
        this_bd.corpse->get_owner() ) {
        ccb::domains::game::on_witness_theft( *you.world(), *this_bd.corpse, you );
        if( !unchanged() || !accessible_butchery_corpse( you, this_bd.corpse ) ||
            ( this_bd.corpse_type &&
              ccb::domains::items::get_mtype( *( this_bd.corpse ) )->id != *this_bd.corpse_type ) ) {
            return false;
        }
    }
    calculate_butchery_data( you, this_bd );
    if( !unchanged() ) {
        return false;
    }
    const bool ready = set_up_butchery( you, this_bd );
    if( !unchanged() || !ready || !accessible_butchery_corpse( you, this_bd.corpse ) ||
        ( this_bd.corpse_type &&
          ccb::domains::items::get_mtype( *( this_bd.corpse ) )->id != *this_bd.corpse_type ) ) {
        return false;
    }
    // Requirements and consent precede any corpse mutation.
    activity_helpers::reserve_activity_item( you, this_bd.corpse );
    ccb::domains::items::spill_contents( *( this_bd.corpse ),  &here, this_bd.corpse.pos_bub( here ) );
    if( !unchanged() || !accessible_butchery_corpse( you, this_bd.corpse ) ||
        ( this_bd.corpse_type &&
          ccb::domains::items::get_mtype( *( this_bd.corpse ) )->id != *this_bd.corpse_type ) ) {
        return false;
    }
    act.moves_total = to_moves<int>( this_bd.time_to_butcher );
    act.moves_left = to_moves<int>( this_bd.time_to_butcher - this_bd.progress );
    return true;
}

const activity_id &butchery_activity_actor::get_type() const
{
    if( bd.empty() ) {
        return ACT_BUTCHER;
    }
    switch( bd.back().b_type ) {
        case butcher_type::BLEED: {
            return ACT_BLEED;
            break;
        }
        case butcher_type::QUICK: {
            return ACT_BUTCHER;
            break;
        }
        case butcher_type::FULL: {
            return ACT_BUTCHER_FULL;
            break;
        }
        case butcher_type::FIELD_DRESS: {
            return ACT_FIELD_DRESS;
            break;
        }
        case butcher_type::SKIN: {
            return ACT_SKIN;
            break;
        }
        case butcher_type::QUARTER: {
            return ACT_QUARTER;
            break;
        }
        case butcher_type::DISMEMBER: {
            return ACT_DISMEMBER;
            break;
        }
        case butcher_type::DISSECT: {
            return ACT_DISSECT;
            break;
        }
        default : {
            return ACT_BUTCHER;
            break;
        }
    }
}

const item *butchery_activity_actor::pending_liquid( Character &who ) const
{
    return who.getID() == operator_id && who.pos_abs() == origin ?
           activity_liquid_handling::pending_activity_liquid( who, pending_blood ) : nullptr;
}

bool butchery_activity_actor::apply_liquid_choice( Character &who,
        const unload_liquid_choice &choice, bool allow_consequences )
{
    return pending_liquid( who ) &&
           activity_liquid_handling::apply_activity_liquid_choice( who, pending_blood, choice,
                   allow_consequences );
}

void butchery_activity_actor::do_turn( player_activity &act, Character &you )
{
    const character_action_guard lifetime( you );
    const auto context = target_map( you ).get_context_reference();
    const std::uint64_t generation = act.identity_generation();
    if( !owns_work( you ) ) {
        canceled( act, you );
        act.set_to_null();
        return;
    }
    if( !pending_blood.empty() ) {
        act.moves_left = 1;
        if( activity_liquid_handling::process_activity_liquids( you, pending_blood ) ) {
            return;
        }
    }
    if( bd.empty() ) {
        act.moves_left = 0;
        return;
    }
    butchery_data *this_bd = &bd.back();
    const auto discard_current = [&]() {
        if( this_bd->corpse && activity_helpers::activity_item_owned_by( *this_bd->corpse, you ) ) {
            activity_helpers::clear_activity_item( *this_bd->corpse );
        }
        bd.pop_back();
        act.moves_left = bd.empty() ? 0 : 1;
    };
    if( !accessible_butchery_corpse( you, this_bd->corpse ) ||
        !butcher_action_applicable( you, *this_bd->corpse, this_bd->b_type ) ||
        ( this_bd->corpse_type &&
          ccb::domains::items::get_mtype( *( this_bd->corpse ) )->id != *this_bd->corpse_type ) ) {
        you.add_msg_if_player( m_info, _( "There's no corpse to butcher!" ) );
        discard_current();
        return;
    }
    activity_helpers::reserve_activity_item( you, this_bd->corpse );
    if( !this_bd->corpse_type ) {
        this_bd->corpse_type = ccb::domains::items::get_mtype( *( this_bd->corpse ) )->id;
    }
    if( this_bd->progress == 0_seconds ) {
        const bool ready = initiate_butchery( act, you, *this_bd );
        if( !lifetime || !context || act.identity_generation() != generation || act.actor.get() != this ) {
            return;
        }
        if( !ready ) {
            const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( you.world() );
            if( cs != nullptr && cs->has_pending_choice() ) {
                return;
            }
            discard_current();
            return;
        }
    }
    if( this_bd->progress >= this_bd->time_to_butcher ) {
        butchery_data completed = *this_bd;
        const character_id owner = operator_id;
        bd.pop_back();
        act.moves_left = bd.empty() ? 0 : 1;
        // Keep the claim through all yield callbacks, even if the operator or
        // activity is retired. A partial operation leaves its corpse reusable.
        const on_out_of_scope release( [&]() {
            if( completed.corpse && activity_helpers::activity_item_owned_by( *completed.corpse, owner ) ) {
                activity_helpers::clear_activity_item( *completed.corpse );
            }
        } );
        const auto blood = destroy_the_carcass( completed, you );
        if( lifetime && context && act.identity_generation() == generation && act.actor.get() == this ) {
            pending_blood = blood;
            if( !pending_blood.empty() ) {
                act.moves_left = 1;
            }
        }
    } else {
        this_bd->progress += 1_seconds;
        act.moves_left = std::max( 1, to_moves<int>( this_bd->time_to_butcher - this_bd->progress ) );
        this_bd->corpse->set_var( butcher_progress_time_var(),
                                  to_turns<double>( calendar::now( you.world() ) -
                                          calendar::start_of_cataclysm_for( you.world() ) ) );
    }
}

void butchery_activity_actor::finish( player_activity &act, Character &you )
{
    release_corpses( you );
    act.set_to_null();
}

void butchery_activity_actor::canceled( player_activity &, Character &who )
{
    if( operator_id != who.getID() ) {
        return;
    }
    if( !bd.empty() ) {
        butchery_data &work = bd.back();
        if( work.corpse && work.corpse->is_corpse() &&
            ( !work.corpse_type ||
              ccb::domains::items::get_mtype( *( work.corpse ) )->id == *work.corpse_type ) &&
            activity_helpers::activity_item_owned_by( *work.corpse, who ) &&
            work.time_to_butcher > 0_seconds ) {
            work.corpse->set_var( butcher_progress_var( work.b_type ),
                                  work.progress / work.time_to_butcher );
        }
    }
    release_corpses( who );
}

void butchery_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "operator_id", operator_id );
    jsout.member( "origin", origin );
    jsout.member( "pending_blood", pending_blood );
    // activity de/serialization is not designed to store raw vectors, so we store vector in it's own key
    jsout.member( "butchery_vector" );
    jsout.start_array();
    for( const butchery_data &bd_instance : bd ) {
        jsout.start_object();
        jsout.member( "b_type", bd_instance.b_type );
        jsout.member( "allow_desecration", bd_instance.allow_desecration );
        jsout.member( "allow_theft", bd_instance.allow_theft );
        jsout.member( "corpse_type", bd_instance.corpse_type );
        jsout.member( "corpse", bd_instance.corpse );
        jsout.member( "progress", bd_instance.progress );
        jsout.member( "req", bd_instance.req );
        jsout.member( "req_speed_bonus", bd_instance.req_speed_bonus );
        jsout.member( "time_to_butcher", bd_instance.time_to_butcher );
        jsout.end_object();
    }
    jsout.end_array();
    jsout.end_object();
}

std::unique_ptr<activity_actor> butchery_activity_actor::deserialize( JsonValue &jsin )
{
    butchery_activity_actor actor;
    std::vector<butchery_data> new_bd;
    JsonObject data = jsin.get_object();
    data.read( "operator_id", actor.operator_id );
    data.read( "origin", actor.origin );
    data.read( "pending_blood", actor.pending_blood );

    const JsonArray jo_vector = data.get_array( "butchery_vector" );
    for( const JsonObject jo : jo_vector ) {
        butchery_data bd_instance;
        bd_instance.b_type = static_cast<butcher_type>( jo.get_int( "b_type" ) );
        jo.read( "allow_desecration", bd_instance.allow_desecration );
        jo.read( "allow_theft", bd_instance.allow_theft );
        jo.read( "corpse_type", bd_instance.corpse_type );
        bd_instance.corpse.deserialize( jo.get_object( "corpse" ) );
        bd_instance.progress = time_duration::from_seconds<int>( jo.get_int( "progress" ) );
        bd_instance.req = requirement_id( jo.get_string( "req" ) );
        bd_instance.req_speed_bonus = jo.get_float( "req_speed_bonus" );
        bd_instance.time_to_butcher = time_duration::from_seconds<int>( jo.get_int( "time_to_butcher" ) );
        new_bd.emplace_back( bd_instance );
    }

    actor.bd = new_bd;
    return actor.clone();
}

std::unique_ptr<activity_actor> multi_butchery_activity_actor::deserialize( JsonValue &jsin )
{
    multi_butchery_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

