#include "activities/activity_tracker.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_id.h"
#include "domains/systems/compatibility.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/global_vars.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
#include "domains/combat/kill_statistics.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/safe_reference.h"
#include "domains/character/sleep.h"
#include "domains/character/subbodypart.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/systems/weighted_list.h"

#include "domains/character/character_action_guard.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"
#include "sim/world/world_runtime.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/color.h"
#include "domains/combat/combat_training.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "sim/world/world_session_hooks.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overlay_ordering.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"


static const activity_id ACT_AUTODRIVE( "ACT_AUTODRIVE" );
static const activity_id ACT_FISH( "ACT_FISH" );
static const activity_id ACT_GAME( "ACT_GAME" );
static const activity_id ACT_HAND_CRANK( "ACT_HAND_CRANK" );
static const activity_id ACT_HEATING( "ACT_HEATING" );
static const activity_id ACT_MEDITATE( "ACT_MEDITATE" );
static const activity_id ACT_MOVE_ITEMS( "ACT_MOVE_ITEMS" );
static const activity_id ACT_OPERATION( "ACT_OPERATION" );
static const activity_id ACT_READ( "ACT_READ" );
static const activity_id ACT_SOCIALIZE( "ACT_SOCIALIZE" );
static const activity_id ACT_STUDY_SPELL( "ACT_STUDY_SPELL" );
static const activity_id ACT_TREE_COMMUNION( "ACT_TREE_COMMUNION" );
static const activity_id ACT_TRY_SLEEP( "ACT_TRY_SLEEP" );
static const activity_id ACT_VIBE( "ACT_VIBE" );
static const activity_id ACT_WAIT( "ACT_WAIT" );
static const activity_id ACT_WAIT_FOLLOWERS( "ACT_WAIT_FOLLOWERS" );
static const activity_id ACT_WAIT_NPC( "ACT_WAIT_NPC" );
static const activity_id ACT_WAIT_STAMINA( "ACT_WAIT_STAMINA" );
static const addiction_id addiction_cannabis( "cannabis" );
static const addiction_id addiction_sleeping_pill( "sleeping pill" );
static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );
static const bionic_id bio_soporific( "bio_soporific" );
static const efftype_id effect_melatonin( "melatonin" );
static const efftype_id effect_melatonin_sleep( "melatonin_sleep" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_sleep_deprived( "sleep_deprived" );
static const efftype_id effect_weed_high( "weed_high" );
static const json_character_flag json_flag_CANNOT_CHANGE_TEMPERATURE( "CANNOT_CHANGE_TEMPERATURE" );
static const json_character_flag json_flag_CANNOT_SLEEP( "CANNOT_SLEEP" );
static const trait_id trait_DOWN( "DOWN" );
static const trait_id trait_HIBERNATE( "HIBERNATE" );
static const trait_id trait_INSOMNIA( "INSOMNIA" );

void ccb::domains::character::cancel_stashed_activity( Character &char_self )
{
    char_self.mind().stashed_outbounds_activity = player_activity();
    char_self.mind().stashed_outbounds_backlog = player_activity();
}

player_activity ccb::domains::character::get_stashed_activity( const Character &char_self )
{
    return char_self.mind().stashed_outbounds_activity;
}

void ccb::domains::character::set_stashed_activity( Character &char_self,  const player_activity &act, const player_activity &act_back )
{
    char_self.mind().stashed_outbounds_activity = act;
    char_self.mind().stashed_outbounds_backlog = act_back;
}

bool ccb::domains::character::has_stashed_activity( const Character &char_self )
{
    return static_cast<bool>( char_self.mind().stashed_outbounds_activity );
}

void ccb::domains::character::assign_stashed_activity( Character &char_self )
{
    char_self.mind().activity = char_self.mind().stashed_outbounds_activity;
    char_self.mind().backlog.push_front( char_self.mind().stashed_outbounds_backlog );
    ccb::domains::character::cancel_stashed_activity( char_self );
}

bool ccb::domains::character::check_outbounds_activity( Character &char_self,  const player_activity &act, bool check_only )
{
    map &here = char_self.active_map();
    if( ( act.placement != tripoint_abs_ms() && act.placement != player_activity::invalid_place &&
          !here.inbounds( here.get_bub( act.placement ) ) ) || ( !act.coords.empty() &&
                  !here.inbounds( here.get_bub( act.coords.back() ) ) ) ) {
        if( !check_only &&
            ( char_self.world() == nullptr || char_self.world()->primary_character() != &char_self ) ) {
            // stash activity for when reloaded.
            char_self.mind().stashed_outbounds_activity = act;
            if( !char_self.mind().backlog.empty() ) {
                char_self.mind().stashed_outbounds_backlog = char_self.mind().backlog.front();
            }
            char_self.mind().activity = player_activity();
        }
        add_msg_debug( debugmode::DF_CHARACTER,
                       "npc %s at pos %s, activity target is not inbounds at %s therefore "
                       "activity was stashed",
                       char_self.disp_name(), char_self.pos_bub().to_string_writable(),
                       act.placement.to_string_writable() );
        return true;
    }
    return false;
}

void ccb::domains::character::set_destination_activity( Character &char_self,  const player_activity &new_destination_activity )
{
    char_self.mind().destination_activity = new_destination_activity;
}

void ccb::domains::character::clear_destination_activity( Character &char_self )
{
    char_self.mind().destination_activity = player_activity();
}

player_activity ccb::domains::character::get_destination_activity( const Character &char_self )
{
    return char_self.mind().destination_activity;
}

const player_activity &ccb::domains::character::peek_destination_activity( const Character &char_self )
{
    return char_self.mind().destination_activity;
}

void ccb::domains::character::temp_equalizer( Character &char_self,  const bodypart_id &bp1, const bodypart_id &bp2 )
{
    if( char_self.has_flag( json_flag_CANNOT_CHANGE_TEMPERATURE ) ) {
        return;
    }
    // Body heat is moved around.
    // Shift in one direction only, will be shifted in the other direction separately.
    const units::temperature_delta diff = ( char_self.get_part_temp_cur( bp2 ) - char_self.get_part_temp_cur( bp1 ) ) *
                                          0.0001; // If bp1 is warmer, it will lose heat
    char_self.mod_part_temp_cur( bp1, diff );
}



void Character::assign_activity( const activity_id &type, int moves, int index, int pos,
                                 const std::string &name )
{
    // This is not a perfect safety net, but I don't know of another way to get all activity actors and what activity_ids might be associated with them.
    for( const auto &actor_ptr : activity_actors::deserialize_functions ) {
        if( actor_ptr.first == type ) {
            debugmsg( "Tried to assign generic activity %s to activity that has an actor!", type.c_str() );
            return;
        }
    }
    assign_activity( player_activity( type, moves, index, pos, name ) );
}

void Character::assign_activity( const activity_actor &actor )
{
    player_activity act( actor );
    if( act.is_multi_type() ) {
        act.auto_resume = true;
    }
    assign_activity( act );
}

void Character::assign_activity( const player_activity &act )
{
    const character_action_guard lifetime( *this );
    if( !lifetime ) {
        return;
    }
    if( world() != nullptr && !world()->activity_choices().has_pending_choice() ) {
        world()->activity_choices().clear();
    }
    const bool authoritative = mind_.activity.execution() == activity_execution::authoritative ||
                               act.execution() == activity_execution::authoritative;
    bool resuming = false;
    if( !mind_.backlog.empty() && mind_.backlog.front().can_resume_with( act, *this ) ) {
        resuming = true;
        add_msg_if_player( _( "You resume your task." ) );
        mind_.activity = mind_.backlog.front();
        mind_.backlog.pop_front();
        const std::uint64_t identity = mind_.activity.identity_generation();
        mind_.activity.set_resume_values( act, *this );
        if( !lifetime || mind_.activity.identity_generation() != identity ) {
            return;
        }
    } else {
        if( mind_.activity ) {
            mind_.backlog.push_front( mind_.activity );
            if( mind_.backlog.size() > 100 ) {
                debugmsg( "activity backlog exceeded 100, likely an infinite loop" );
            }
        }

        mind_.activity = act;
    }

    if( authoritative && mind_.activity.execution() != activity_execution::presentation ) {
        mind_.activity.set_execution( activity_execution::authoritative );
    }
    const std::uint64_t identity = mind_.activity.identity_generation();
    mind_.activity.start_or_resume( *this, resuming );
    if( !lifetime || mind_.activity.identity_generation() != identity ) {
        return;
    }

    ccb::sim::WorldRuntime *const wr = world();
    if( wr != nullptr && wr->mp_hooks() != nullptr &&
        wr->mp_hooks()->is_client_mode( *wr ) &&
        wr->primary_character() == this && mind_.activity ) {
        wr->mp_hooks()->set_client_turn_activity( *wr, mind_.activity.id().str() );
        wr->mp_hooks()->client_send_activity_start( *wr, mind_.activity.id().str() );
    }

    if( mind_.activity ) {
        on_sleep_activity_reset();
    }
}

void npc::on_sleep_activity_reset()
{
    ccb::domains::character::cancel_stashed_activity( *this );
    set_attitude( NPCATT_ACTIVITY );
    set_mission( NPC_MISSION_ACTIVITY );
    current_activity_id = mind_.activity.id();
}

bool Character::has_activity( const activity_id &type ) const
{
    return mind_.activity.id() == type;
}

bool Character::has_activity( const std::vector < activity_id > &types ) const
{
    return std::find( types.begin(), types.end(), mind_.activity.id() ) != types.end();
}

void Character::cancel_activity()
{
    const character_action_guard lifetime( *this, true );
    const std::uint64_t identity = mind_.activity.identity_generation();
    mind_.activity.canceled( *this );
    if( !lifetime || ( mind_.activity && mind_.activity.identity_generation() != identity ) ) {
        return;
    }
    if( has_activity( ACT_MOVE_ITEMS ) && is_hauling() ) {
        ccb::domains::character::stop_hauling( *this );
    }
    // Clear any backlog items that aren't auto-resume.
    for( auto backlog_item = mind_.backlog.begin(); backlog_item != mind_.backlog.end(); ) {
        if( backlog_item->auto_resume ) {
            backlog_item++;
        } else {
            backlog_item = mind_.backlog.erase( backlog_item );
        }
    }

    // act wait stamina interrupts an ongoing activity.
    // and automatically puts auto_resume = true on it
    // we don't want that to persist if there is another interruption.
    // and player moves elsewhere.
    if( has_activity( ACT_WAIT_STAMINA ) && !mind_.backlog.empty() &&
        mind_.backlog.front().auto_resume ) {
        mind_.backlog.front().auto_resume = false;
    }
    if( mind_.activity && mind_.activity.can_resume() ) {
        mind_.activity.allow_distractions();
        // Don't auto-resume after explicit cancellation.  The stamina
        // "continue after a break" path uses assign_activity() (not
        // cancel_activity) to push to backlog, so this is safe.
        mind_.activity.auto_resume = false;
        mind_.backlog.push_front( mind_.activity );
    } else if( !mind_.backlog.empty() && mind_.backlog.front().auto_resume ) {
        // Activity can't resume (can_resume=false) so no guard entry
        // was pushed.  Clear auto_resume on the front backlog item to
        // prevent resume_backlog_activity() from immediately restoring
        // a parent multi-zone activity.
        mind_.backlog.front().auto_resume = false;
    }
    sfx::end_activity_sounds( world() ); // kill activity sounds when canceled
    mind_.activity = player_activity();
    if( world() != nullptr ) {
        world()->activity_choices().clear();
    }
}

void Character::resume_backlog_activity()
{
    if( !mind_.backlog.empty() && mind_.backlog.front().auto_resume ) {
        mind_.activity = mind_.backlog.front();
        if( !mind_.activity.is_multi_type() ) {
            mind_.activity.auto_resume = false;
        }
        mind_.activity.allow_distractions();
        mind_.backlog.pop_front();
    }
}

void ccb::domains::character::process_activity( Character &char_self )
{
    const character_action_guard lifetime( char_self );
    while( lifetime && char_self.get_moves() > 0 && char_self.mind().activity ) {
        char_self.mind().activity.do_turn( char_self );
    }
}

void Character::fall_asleep()
{
    // Communicate to the player that he is using items on the floor
    std::string item_name = ccb::domains::character::is_snuggling( *this );
    if( item_name == "many" ) {
        if( ccb::sim::random::chance( world(),  15 ) ) {
            add_msg_if_player( _( "You nestle into your pile of clothes for warmth." ) );
        } else {
            add_msg_if_player( _( "You use your pile of clothes for warmth." ) );
        }
    } else if( item_name != "nothing" ) {
        if( ccb::sim::random::chance( world(),  15 ) ) {
            add_msg_if_player( _( "You snuggle your %s to keep warm." ), item_name );
        } else {
            add_msg_if_player( _( "You use your %s to keep warm." ), item_name );
        }
    }

    ccb::domains::character::get_comfort_at( *this,  pos_bub() ).add_sleep_msgs( *this );

    if( has_bionic( bio_sleep_shutdown ) ) {
        add_msg_if_player( _( "Sleep Mode activated.  Disabling sensory response." ) );
    }
    if( has_active_mutation( trait_HIBERNATE ) &&
        get_kcal_percent() > 0.8f ) {
        if( world() != nullptr && world()->primary_character() == this && world()->memorial() != nullptr ) {
            world()->memorial()->add( pgettext( "memorial_male",
                    "Entered hibernation." ),
                    pgettext( "memorial_female", "Entered hibernation." ) );
        }
        // some days worth of round-the-clock Snooze.  Cata seasons default to 91 days.
        fall_asleep( 10_days );
        // If you're not sleepinessd enough for 10 days, you won't sleep the whole thing.
        // In practice, the sleepiness from filling the tank from (no msg) to Time For Bed
        // will last about 8 days.
    } else {
        /* Fall asleep for a max of 12 hours by default. This time can be longer if we have
        a mutation like Sleepy. We will automatically wake up when we're no longer tired,
        so shorter naps are already handled. */
        time_duration sleep_duration = 12_hours;
        if( has_effect( effect_melatonin ) ) {
            sleep_duration = 14_hours;  // Artificial sleep hormone boost allows you to sleep longer
        }
        fall_asleep( sleep_duration );
    }
}

void Character::fall_asleep( const time_duration &duration )
{
    const character_action_guard lifetime( *this );
    if( mind_.activity ) {
        if( mind_.activity.id() == ACT_TRY_SLEEP ) {
            mind_.activity.set_to_null();
        } else {
            cancel_activity();
        }
    }
    if( !lifetime || mind_.activity ) {
        return;
    }
    if( has_flag( json_flag_CANNOT_SLEEP ) ) {
        add_msg_if_player( m_info, _( "You cannot sleep!" ) );
        cancel_activity();
    } else {
        // Remember eligibility even if sleep debt falls below the threshold during the nap.
        if( has_effect( effect_melatonin ) &&
            ( get_sleep_deprivation() >= SLEEP_DEPRIVATION_HARMLESS ||
              has_effect( effect_sleep_deprived ) ) ) {
            add_effect( effect_melatonin_sleep, 30_minutes );
        } else if( has_effect( effect_melatonin_sleep ) ) {
            get_effect( effect_melatonin_sleep ).set_duration( 0_turns );
        }
        if( !lifetime ) {
            return;
        }
        add_effect( effect_sleep, duration );
        if( lifetime ) {
            if( !has_effect( effect_sleep ) && has_effect( effect_melatonin_sleep ) ) {
                get_effect( effect_melatonin_sleep ).set_duration( 0_turns );
            }
            if( world() != nullptr && world()->events() != nullptr ) {
                world()->events()->send<event_type::character_falls_asleep>( getID(),
                        to_seconds < int > ( duration ) );
            }
        }
    }
}

std::map < bodypart_id, int > ccb::domains::character::bonus_item_warmth(
    const Character &char_self )
{
    const int pocket_warmth = char_self.inventory_state().worn.pocket_warmth();
    const int hood_warmth = char_self.inventory_state().worn.hood_warmth();
    const int collar_warmth = char_self.inventory_state().worn.collar_warmth();

    std::map < bodypart_id, int > ret;
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        ret.emplace( bp, 0 );

        if( ( bp == body_part_hand_l || bp == body_part_hand_r ) && ccb::domains::character::can_use_pockets( char_self ) ) {
            ret[bp] += pocket_warmth;
        }

        if( bp == body_part_head && ccb::domains::character::can_use_hood( char_self ) ) {
            ret[bp] += hood_warmth;
        }

        if( bp == body_part_mouth && ccb::domains::character::can_use_collar( char_self ) ) {
            ret[bp] += collar_warmth;
        }
    }

    return ret;
}

bool ccb::domains::character::can_use_floor_warmth( const Character &char_self )
{
    return char_self.in_sleep_state() ||
           char_self.has_activity( ACT_WAIT ) ||
           char_self.has_activity( ACT_WAIT_FOLLOWERS ) ||
           char_self.has_activity( ACT_WAIT_NPC ) ||
           char_self.has_activity( ACT_WAIT_STAMINA ) ||
           char_self.has_activity( ACT_AUTODRIVE ) ||
           char_self.has_activity( ACT_READ ) ||
           char_self.has_activity( ACT_SOCIALIZE ) ||
           char_self.has_activity( ACT_MEDITATE ) ||
           char_self.has_activity( ACT_FISH ) ||
           char_self.has_activity( ACT_GAME ) ||
           char_self.has_activity( ACT_HAND_CRANK ) ||
           char_self.has_activity( ACT_HEATING ) ||
           char_self.has_activity( ACT_VIBE ) ||
           char_self.has_activity( ACT_TRY_SLEEP ) ||
           char_self.has_activity( ACT_OPERATION ) ||
           char_self.has_activity( ACT_TREE_COMMUNION ) ||
           char_self.has_activity( ACT_STUDY_SPELL );
}

units::temperature_delta ccb::domains::character::floor_bedding_warmth( map &here,
        const tripoint_bub_ms &pos )
{
    const trap &trap_at_pos = here.tr_at( pos );
    const ter_id &ter_at_pos = here.ter( pos );
    const furn_id &furn_at_pos = here.furn( pos );

    const optional_vpart_position vp = here.veh_at( pos );
    const std::optional < vpart_reference > boardable = vp.part_with_feature( "BOARDABLE", true );
    // Search the floor for bedding
    if( furn_at_pos != furn_str_id::NULL_ID() ) {
        return furn_at_pos.obj().floor_bedding_warmth;
    } else if( !trap_at_pos.is_null() ) {
        return trap_at_pos.floor_bedding_warmth;
    } else if( boardable ) {
        return boardable->info().floor_bedding_warmth;
    } else {
        return ter_at_pos.obj().floor_bedding_warmth - 4_C_delta;
    }
}

units::temperature_delta ccb::domains::character::floor_item_warmth( map &here,
        const tripoint_bub_ms &pos )
{
    units::temperature_delta item_warmth = 0_C_delta;

    const auto warm = [&item_warmth]( const auto & stack ) {
        for( const item &elem : stack ) {
            if( !elem.is_armor() ) {
                continue;
            }
            // Items that are big enough and covers the torso are used to keep warm.
            // Smaller items don't do as good a job
            if( elem.volume() > 250_ml &&
                ( ccb::domains::items::covers( elem,  body_part_torso ) || ccb::domains::items::covers( elem,  body_part_leg_l ) ||
                  ccb::domains::items::covers( elem,  body_part_leg_r ) ) ) {
                item_warmth += 0.12_C_delta * ccb::domains::items::get_warmth( elem ) * ( elem.volume() / 2500_ml );
            }
        }
    };

    if( const optional_vpart_position veh_here = here.veh_at( pos ) ) {
        if( const std::optional < vpart_reference > ovp = veh_here.cargo() ) {
            warm( ovp->items() );
        }
    } else {
        warm( here.i_at( pos ) );
    }
    return item_warmth;
}

units::temperature_delta ccb::domains::character::floor_warmth( const Character &char_self,  const tripoint_bub_ms &pos )
{
    map &here = char_self.active_map();
    const units::temperature_delta item_warmth = ccb::domains::character::floor_item_warmth( here, pos );
    units::temperature_delta bedding_warmth = ccb::domains::character::floor_bedding_warmth( here, pos );

    // If the PC has fur, etc, that will apply too
    const units::temperature_delta floor_mut_warmth = char_self.enchantment_cache->modify_value(
            enchant_vals::mod::BODYTEMP_SLEEP, units::from_kelvin_delta( 0.0f ) );
    // DOWN does not provide floor insulation, though.
    // Better-than-light fur or being in one's shell does.
    if( ( !char_self.has_trait( trait_DOWN ) ) && ( floor_mut_warmth >= 2_C_delta ) ) {
        bedding_warmth = std::max( 0_C_delta, bedding_warmth );
    }
    return item_warmth + bedding_warmth + floor_mut_warmth;
}

units::temperature_delta ccb::domains::character::bodytemp_modifier_traits( const Character &char_self,  bool overheated )
{
    units::temperature_delta mod = 0_C_delta;
    for( const trait_id &iter : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        mod += overheated ? iter->bodytemp_min : iter->bodytemp_max;
    }
    return mod;
}

bool Character::in_sleep_state() const
{
    return Creature::in_sleep_state() || mind_.activity.id() == ACT_TRY_SLEEP;
}

bool ccb::domains::character::can_sleep( Character &char_self )
{

    if( char_self.has_flag( json_flag_CANNOT_SLEEP ) ) {
        // Sleep ain't happening
        return false;
    }

    // Since there's a bit of randomness to falling asleep, we want to
    // prevent exploiting this if can_sleep() gets called over and over.
    // Only actually check if we can fall asleep no more frequently than
    // every 30 minutes.  We're assuming that if we return true, we'll
    // immediately be falling asleep after that.
    //
    // Also if player debug menu'd time backwards this breaks, just do the
    // check anyway, this will reset the timer if 'dur' is negative.
    const time_point now = calendar::now( char_self.world() );
    const time_duration dur = now - char_self.metabolism().last_sleep_check;
    if( dur >= 0_turns && dur < 30_minutes ) {
        return false;
    }
    char_self.metabolism().last_sleep_check = now;

    int sleepy = ccb::domains::character::get_comfort_at( char_self,  char_self.pos_bub() ).comfort;
    if( ccb::domains::character::has_addiction( char_self,  addiction_sleeping_pill ) ) {
        sleepy -= 4;
    }
    if( ccb::domains::character::addiction_level( char_self,  addiction_cannabis ) > 5 && !char_self.has_effect( effect_weed_high ) ) {
        sleepy -= 1;
    }
    sleepy = char_self.enchantment_cache->modify_value( enchant_vals::mod::SLEEPY, sleepy );
    int sleepiness_for_sleep = char_self.get_sleepiness();
    if( char_self.has_effect( effect_melatonin ) &&
        ( char_self.get_sleep_deprivation() >= SLEEP_DEPRIVATION_HARMLESS ||
          char_self.has_effect( effect_sleep_deprived ) ) ) {
        sleepiness_for_sleep = std::max( sleepiness_for_sleep, sleepiness_levels::TIRED + 1 );
    }
    if( sleepiness_for_sleep < sleepiness_levels::TIRED + 1 ) {
        sleepy -= int( ( sleepiness_levels::TIRED + 1 - sleepiness_for_sleep ) / 4 );
    } else {
        sleepy += int( ( sleepiness_for_sleep - sleepiness_levels::TIRED + 1 ) / 16 );
    }
    const int current_stim = char_self.get_stim();
    if( current_stim > 0 || !char_self.has_trait( trait_INSOMNIA ) ) {
        sleepy -= 2 * current_stim;
    } else {
        // Make it harder for insomniac to get around the trait
        sleepy -= current_stim;
    }

    sleepy += ccb::sim::random::range( char_self.world(),  -8, 8 );
    bool result = sleepy > 0;

    if( ccb::domains::character::has_active_bionic( char_self,  bio_soporific ) ) {
        if( char_self.metabolism().bio_soporific_powered_at_last_sleep_check && !ccb::domains::character::has_power( char_self ) ) {
            char_self.add_msg_if_player( m_bad, _( "Your soporific inducer runs out of power!" ) );
        } else if( !char_self.metabolism().bio_soporific_powered_at_last_sleep_check && ccb::domains::character::has_power( char_self ) ) {
            char_self.add_msg_if_player( m_good, _( "Your soporific inducer starts back up." ) );
        }
        char_self.metabolism().bio_soporific_powered_at_last_sleep_check = ccb::domains::character::has_power( char_self );
    }

    return result;
}

const comfort_data &ccb::domains::character::get_comfort_data_for( const Character &char_self,  const tripoint_bub_ms &p )
{
    const comfort_data *worst = nullptr;
    for( const trait_id trait : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        for( const comfort_data &data : trait->comfort ) {
            if( data.are_conditions_true( char_self, p ) ) {
                if( worst == nullptr || worst->base_comfort > data.base_comfort ) {
                    worst = &data;
                }
                break;
            }
        }
    }
    return worst == nullptr ? comfort_data::human() : *worst;
}

const comfort_data::response &ccb::domains::character::get_comfort_at( Character &char_self,
        const tripoint_bub_ms &p )
{
    if( char_self.metabolism().comfort_cache.last_time == calendar::now( char_self.world() ) &&
        char_self.metabolism().comfort_cache.last_position == p ) {
        return char_self.metabolism().comfort_cache;
    }
    return char_self.metabolism().comfort_cache = ccb::domains::character::get_comfort_data_for(
                char_self,  p ).get_comfort_at( char_self, p,
                        calendar::now( char_self.world() ) );
}
