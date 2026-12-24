#include "domains/movement/grappling.h"
#include "activities/activity_tracker.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
#include "sim/scripting/domain_script_port.h"
#include "activities/player_activity.h"
#include "domains/combat/ranged.h"
#include "domains/character/sleep.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"

#include "domains/character/character_action_guard.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"
#include "domains/character/player_control.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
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
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_thermal_ops.h"


static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_masked_scent( "masked_scent" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_sleep( "sleep" );
static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );
static const json_character_flag json_flag_PRED4( "PRED4" );
static const limb_score_id limb_score_breathing( "breathing" );
static const proficiency_id proficiency_prof_wound_care( "prof_wound_care" );
static const skill_id skill_driving( "driving" );
static const trait_id trait_GILLS( "GILLS" );
static const trait_id trait_GILLS_CEPH( "GILLS_CEPH" );
static const trait_id trait_NOMAD( "NOMAD" );
static const trait_id trait_NOMAD2( "NOMAD2" );
static const trait_id trait_NOMAD3( "NOMAD3" );
static const trait_id trait_PACIFIST( "PACIFIST" );
static const trait_id trait_PROF_FOODP( "PROF_FOODP" );
static const trait_id trait_SAVANT( "SAVANT" );
static const trait_id trait_SHOUT2( "SHOUT2" );
static const trait_id trait_SHOUT3( "SHOUT3" );

namespace
{

void update_character_scent_turn( Character &guy )
{
    // NPCs currently don't make any use of their scent, pointless to calculate it
    // TODO: make use of NPC scent.
    if( !( guy.world() != nullptr && guy.world()->controls() != nullptr ?
           guy.world()->controls()->controlled( guy ) : guy.has_native_player_control() ) ) {
        return;
    }
    if( !guy.has_effect( effect_masked_scent ) ) {
        ccb::domains::character::restore_scent( guy );
    }
    const int mask_intensity = guy.get_effect_int( effect_masked_scent );

    // Set our scent towards the norm
    int norm_scent = 500;
    int temp_norm_scent = INT_MIN;
    bool found_intensity = false;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( guy ) ) {
        const std::optional<int> &scent_intensity = mut->scent_intensity;
        if( scent_intensity ) {
            found_intensity = true;
            temp_norm_scent = std::max( temp_norm_scent, *scent_intensity );
        }
    }
    if( found_intensity ) {
        norm_scent = temp_norm_scent;
    }

    norm_scent = guy.enchantment_cache->modify_value( enchant_vals::mod::SCENT_MASK, norm_scent );
    //mask from scent altering items;
    norm_scent += mask_intensity;

    // Scent increases fast at first, and slows down as it approaches normal levels.
    // Estimate it will take about norm_scent * 2 turns to go from 0 - norm_scent / 2
    // Without smelly trait this is about 1.5 hrs. Slows down significantly after that.
    if( guy.body_state().scent < ccb::sim::random::range( guy.world(),  0, norm_scent ) ) {
        guy.body_state().scent++;
    }

    // Unusually high scent decreases steadily until it reaches normal levels.
    if( guy.body_state().scent > norm_scent ) {
        guy.body_state().scent--;
    }
}

void update_nomad_overmap_time( Character &guy )
{
    const bool controlled = guy.world() != nullptr && guy.world()->controls() != nullptr ?
                            guy.world()->controls()->controlled( guy ) : guy.has_native_player_control();
    // Update time spent conscious in this overmap tile for the Nomad traits.
    if( controlled &&
        ( guy.has_trait( trait_NOMAD ) || guy.has_trait( trait_NOMAD2 ) ||
          guy.has_trait( trait_NOMAD3 ) ) &&
        !guy.has_effect( effect_sleep ) && !guy.has_effect( effect_narcosis ) ) {
        const tripoint_abs_omt ompos = guy.pos_abs_omt();
        const point_abs_omt pos = ompos.xy();
        auto &overmap_time = guy.progression().overmap_time;
        if( overmap_time.find( pos ) == overmap_time.end() ) {
            overmap_time[pos] = 1_turns;
        } else {
            overmap_time[pos] += 1_turns;
        }
    }
    // Decay time spent in other overmap tiles.
    if( controlled && calendar::once_every( guy.world(), 1_hours ) ) {
        const tripoint_abs_omt ompos = guy.pos_abs_omt();
        const time_point now = calendar::now( guy.world() );
        time_duration decay_time = 0_days;
        if( guy.has_trait( trait_NOMAD ) ) {
            decay_time = 7_days;
        } else if( guy.has_trait( trait_NOMAD2 ) ) {
            decay_time = 14_days;
        } else if( guy.has_trait( trait_NOMAD3 ) ) {
            decay_time = 28_days;
        }
        overmapbuffer *const omb = guy.world() != nullptr ? guy.world()->overmaps() : nullptr;
        auto &overmap_time = guy.progression().overmap_time;
        auto it = overmap_time.begin();
        while( omb != nullptr && it != overmap_time.end() ) {
            if( it->first == ompos.xy() ) {
                ++it;
                continue;
            }
            // Find the amount of time passed since the player touched any of the overmap tile's submaps.
            const tripoint_abs_omt tpt( it->first, 0 );
            const time_point last_touched = omb->scent_at( tpt ).creation_time;
            const time_duration since_visit = now - last_touched;
            // If the player has spent little time in this overmap tile, let it decay after just an hour instead of the usual extended decay time.
            const time_duration modified_decay_time = it->second > 5_minutes ? decay_time : 1_hours;
            if( since_visit > modified_decay_time ) {
                // Reduce the tracked time spent in this overmap tile.
                const time_duration decay_amount = std::min( since_visit - modified_decay_time, 1_hours );
                const time_duration updated_value = it->second - decay_amount;
                if( updated_value <= 0_turns ) {
                    // We can stop tracking this tile if there's no longer any time recorded there.
                    it = overmap_time.erase( it );
                    continue;
                } else {
                    it->second = updated_value;
                }
            }
            ++it;
        }
    }
}

} // namespace

bool Character::process_turn()
{
    map &here = active_map();
    // Has to happen before reset_stats
    ccb::domains::character::clear_miss_reasons( *this );
    ccb::domains::character::migrate_items_to_storage( *this, false );

    for( bionic &i : *body_state_.my_bionics ) {
        if( i.incapacitated_time > 0_turns ) {
            i.incapacitated_time -= 1_turns;
            if( i.incapacitated_time == 0_turns ) {
                add_msg_if_player( m_bad, _( "Your %s bionic comes back online." ), i.info().name );
            }
        }
    }

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( *this ) ) {
        ccb::domains::character::mutation_reflex_trigger( *this, mut );
    }

    //Creature::process_turn() cannot be used directly here because Character::speed has not yet been calculated
    if( !Creature::process_turn_no_moves() ) {
        return false;
    }

    // If we're actively handling something we can't just drop it on the ground
    // in the middle of handling it
    if( mind_.activity.targets.empty() && mind_.activity.do_drop_invalid_inventory() ) {
        ccb::domains::character::drop_invalid_inventory( *this );
    }
    if( inventory_.leak_level_dirty ) {
        ccb::domains::character::calculate_leak_level( *this );
    }
    ccb::domains::character::process_items( *this, &here );
    ccb::domains::character::leak_items( *this );
    // Didn't just pick something up
    inventory_.last_item = itype_id::NULL_ID();

    ccb::domains::character::cache_visit_items_with( *this, "is_relic",
    &item::is_relic, [this]( item_location & it ) {
        ccb::domains::items::process_relic( *( it ), this, pos_bub() );
    } );

    if( !ccb::domains::character::suffer( *this ) ) {
        return false;
    }
    ccb::domains::character::recalc_speed_bonus( *this );
    //
    if( !has_effect( effect_ridden ) ) {
        moves += get_speed();
    }
    ccb::domains::grappling::maintain( *this );
    update_character_scent_turn( *this );
    update_wounds( 1_turns );

    // We can dodge again! Assuming we can actually move...
    if( in_sleep_state() ) {
        body_state_.blocks_left = 0;
        ccb::domains::character::set_dodges_left( *this, 0 );
        ccb::domains::character::set_free_dodges_left( *this, 0 );
    } else if( moves > 0 ) {
        body_state_.blocks_left = get_num_blocks();
        ccb::domains::character::set_dodges_left( *this, get_num_dodges() );
        ccb::domains::character::set_free_dodges_left( *this, get_num_free_dodges() );
    }

    // auto-learning. This is here because skill-increases happens all over the place:
    // SkillLevel::readBook (has no connection to the skill or the player),
    // player::read, player::practice, ...
    // Check for spontaneous discovery of martial art styles
    for( auto &style : autolearn_martialart_types() ) {
        const matype_id &ma( style );

        if( !progression_.martial_arts_data->has_martialart( ma ) &&
            ccb::domains::character::can_autolearn( *this, ma ) ) {
            progression_.martial_arts_data->add_martialart( ma );
            add_msg_if_player( m_info, _( "You have learned a new style: %s!" ), ma.obj().name );
        }
    }

    update_nomad_overmap_time( *this );
    ccb::domains::character::process_turn_tasks( *this );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    ccb::sim::scripting::domain_script_port( world() ).runtime_process_character_recurring( *this );
#endif
    return true;
}
