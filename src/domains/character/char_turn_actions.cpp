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
#include "sim/scripting/domain_script_port.h"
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
#include "domains/character/player_control.h"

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
#include "sim/world/world_runtime.h"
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

void ccb::domains::character::action_taken( Character &char_self )
{
    char_self.body_state().nv_cached = false;
}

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

void Character::process_turn()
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
    Creature::process_turn_no_moves();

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

    ccb::domains::character::cache_visit_items_with( *this, "is_relic", &item::is_relic, [this]( item_location & it ) {
        ccb::domains::items::process_relic( *( it ), this, pos_bub() );
    } );

    ccb::domains::character::suffer( *this );
    recalc_speed_bonus();
    //
    if( !has_effect( effect_ridden ) ) {
        moves += get_speed();
    }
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
}

bool ccb::domains::character::practice_combat( Character &char_self,  const skill_id &id, int amount, double training_level )
{
    const double multiplier = combat_training_multiplier( char_self.get_skill_level( id ),
                              training_level );
    return char_self.practice( id, roll_remainder( char_self.world(),  amount * multiplier ),
                               MAX_SKILL );
}

bool Character::practice( const skill_id &id, int amount, int cap, bool suppress_warning,
                          bool allow_multilevel )
{
    SkillLevel &level = get_skill_level_object( id );
    const Skill &skill = id.obj();
    if( !level.can_train() || in_sleep_state() ||
        ( static_cast<int>( get_skill_level( id ) ) >= MAX_SKILL ) ) {
        // Do not practice if: cannot train, asleep, or at effective skill cap
        // Leaving as a skill method rather than global for possible future skill cap setting
        return false;
    }

    // Your ability to "catch up" skill experience to knowledge is mostly a function of intelligence,
    // but perception also plays a role, representing both memory/attentiveness and catching on to how
    // the two apply to each other.
    float catchup_modifier = 1.0f + ( 2.0f * get_int() + get_per() ) / 24.0f; // 2 for an average person
    catchup_modifier = calculate_by_enchantment( catchup_modifier,
        enchant_vals::mod::THEORETICAL_SKILL_CATCHUP_BONUS );
    float knowledge_modifier = 1.0f + get_int() /
                               40.0f; // 1.2 for an average person, always a bit higher than base amount

    const auto highest_skill = [&]() {
        std::pair<skill_id, int> result( skill_id::NULL_ID(), -1 );
        for( const auto &pair : *progression_._skills ) {
            const SkillLevel &lobj = pair.second;
            if( lobj.level() > result.second ) {
                result = std::make_pair( pair.first, lobj.level() );
            }
        }
        return result.first;
    };

    const bool isSavant = has_trait( trait_SAVANT );
    const skill_id savantSkill = isSavant ? highest_skill() : skill_id::NULL_ID();

    amount = ccb::domains::character::adjust_for_focus( *this,  std::min( 1000, amount ) ) * 100.0f;

    if( has_trait( trait_PACIFIST ) && skill.is_combat_skill() ) {
        amount /= 3.0f;
    }

    catchup_modifier = enchantment_cache->modify_value( enchant_vals::mod::COMBAT_CATCHUP,
        catchup_modifier );

    if( isSavant && id != savantSkill ) {
        amount *= 0.5f;
    }

    if( amount > 0 &&
        static_cast<int>( get_skill_level( id ) ) > cap ) { //blunt grinding cap implementation for crafting
        amount = 0;
        if( !suppress_warning ) {
            ccb::domains::character::handle_skill_warning( *this,  id, false );
        }
    }
    bool level_up = false;
    // NOTE: Normally always training, this training toggle is just retained for tests
    if( amount > 0 && level.isTraining() ) {
        int old_practical_level = static_cast<int>( get_skill_level( id ) );
        int old_theoretical_level = get_knowledge_level( id );
        get_skill_level_object( id ).train( amount, catchup_modifier, knowledge_modifier,
                                            calendar::now( world() ), allow_multilevel );
        int new_practical_level = static_cast<int>( get_skill_level( id ) );
        int new_theoretical_level = get_knowledge_level( id );
        std::string skill_name = skill.name();
        if( new_practical_level > old_practical_level ) {
            if( world() != nullptr && world()->events() != nullptr ) {
                world()->events()->send<event_type::gains_skill_level>( getID(), id, new_practical_level );
            }
        }
        const bool controlled = world() != nullptr && world()->controls() != nullptr ?
                                world()->controls()->controlled( *this ) : has_native_player_control();
        if( new_practical_level > old_practical_level ) {
            add_msg_if_player( m_good, _( "Your practical skill in %s has increased to %d!" ), skill_name,
                               new_practical_level );
            if( controlled ) {
                level_up = true;
            }
        }
        if( new_theoretical_level > old_theoretical_level ) {
            add_msg_if_player( m_good, _( "Your theoretical understanding of %s has increased to %d!" ),
                               skill_name,
                               new_theoretical_level );
        }
        if( new_practical_level > cap ) {
            //inform player immediately that the current recipe can't be used to train further
            add_msg_if_player( m_info, _( "You feel that %s tasks of this level are becoming trivial." ),
                               skill_name );
        }

        // Apex Predators don't think about much other than killing.
        // They don't lose Focus when practicing combat skills.
        const bool predator_training_combat = has_flag( json_flag_PRED4 ) && skill.is_combat_skill();
        if( skill.training_consumes_focus() && !predator_training_combat ) {
            // Base reduction on the larger of 1% of total, or practice amount.
            // The latter kicks in when long actions like crafting
            // apply many turns of gains at once.
            double focus_drain = std::max( mind_.focus_pool / 100, amount );

            // Low sensitivity speeds focus burnout by up to +50%,
            // high sensitivity slows it down to -50%.
            const int s = ccb::domains::character::get_sensitive( *this );
            if( s < 50 ) {
                focus_drain *= 1.0 + std::min( 0.5, ( 50 - s ) * 0.01 );
            } else if( s > 200 ) {
                focus_drain *= 1.0 - std::min( 0.5, ( s - 200 ) * 0.001 );
            }

            // The purpose of having this squared is that it makes focus drain dramatically slower
            // as it approaches zero. As such, the square function would not be used if the drain is
            // larger or equal to 1000 to avoid the runaway, and the original drain gets applied instead.
            if( focus_drain >= 1000 ) {
                mind_.focus_pool -= static_cast<int>( focus_drain );
            } else {
                mind_.focus_pool -= static_cast<int>( ( focus_drain * focus_drain ) / 1000 );
            }
        }
        mind_.focus_pool = std::max( mind_.focus_pool, 0 );
    }

    get_skill_level_object( id ).practice( calendar::now( world() ) );
    return level_up;
}


int ccb::domains::character::get_shout_volume( const Character &char_self )
{
    int base = 10;
    int shout_multiplier = 2;
    int shout_multiplier_latter = 1;
    int str = char_self.get_str();

    base = char_self.enchantment_cache->modify_value( enchant_vals::mod::SHOUT_NOISE, base );
    shout_multiplier = char_self.enchantment_cache->modify_value( enchant_vals::mod::SHOUT_NOISE_STR_MULT,
        shout_multiplier );
    shout_multiplier_latter = char_self.enchantment_cache->modify_value( enchant_vals::mod::SHOUT_NOISE_STR_MULT,
        shout_multiplier_latter );

    // You can't shout without your face
    if( char_self.has_trait( trait_PROF_FOODP ) && !( char_self.is_wearing( itype_foodperson_mask ) ||
                                            char_self.is_wearing( itype_foodperson_mask_on ) ) ) {
        base = 0;
        shout_multiplier = 0;
        shout_multiplier_latter = 0;
    }

    // Masks and such dampen the sound
    // Balanced around whisper for wearing bondage mask
    // and noise ~= 10 (door smashing) for wearing dust mask for character with strength = 8
    /** @EFFECT_STR increases shouting volume */
    int noise = ( base + str > 8 ? 8 * shout_multiplier + ( str - 8 ) * shout_multiplier_latter : str *
                  shout_multiplier ) * char_self.get_limb_score( limb_score_breathing );

    // Minimum noise volume possible after all reductions.
    // Volume 1 can't be heard even by player
    constexpr int minimum_noise = 2;

    if( noise <= base ) {
        noise = std::max( minimum_noise, noise );
    }

    // Screaming underwater is not good for oxygen and harder to do overall
    if( char_self.underwater ) {
        noise = std::max( minimum_noise, noise / 2 );
    }
    return noise;
}

void ccb::domains::character::shout( Character &char_self,  std::string msg, bool order )
{
    int base = 10;
    std::string shout;

    // You can't shout without your face
    if( char_self.has_trait( trait_PROF_FOODP ) && !( char_self.is_wearing( itype_foodperson_mask ) ||
                                            char_self.is_wearing( itype_foodperson_mask_on ) ) ) {
        char_self.add_msg_if_player( m_warning, _( "You try to shout, but you have no face!" ) );
        return;
    }

    const bool is_u = char_self.world() != nullptr && char_self.world()->primary_character() == &char_self;
    // Mutations make shouting louder, they also define the default message
    if( char_self.has_trait( trait_SHOUT3 ) ) {
        base = 20;
        if( msg.empty() ) {
            msg = is_u ? _( "yourself let out a piercing howl!" ) : _( "a piercing howl!" );
            shout = "howl";
        }
    } else if( char_self.has_trait( trait_SHOUT2 ) ) {
        base = 15;
        if( msg.empty() ) {
            msg = is_u ? _( "yourself scream loudly!" ) : _( "a loud scream!" );
            shout = "scream";
        }
    }

    if( msg.empty() ) {
        msg = is_u ? _( "yourself shout loudly!" ) : _( "a loud shout!" );
        shout = "default";
    }
    int noise = ccb::domains::character::get_shout_volume( char_self );

    // Minimum noise volume possible after all reductions.
    // Volume 1 can't be heard even by player
    constexpr int minimum_noise = 2;

    if( noise <= base ) {
        msg = to_lower_case( msg );
    }

    // Screaming underwater is not good for oxygen and harder to do overall
    if( char_self.underwater ) {
        if( !char_self.has_trait( trait_GILLS ) && !char_self.has_trait( trait_GILLS_CEPH ) ) {
            char_self.mod_stat( "oxygen", -noise );
        }
    }

    // TODO: indistinct noise descriptions should be handled in the sounds code
    if( noise <= minimum_noise ) {
        char_self.add_msg_if_player( m_warning,
                           _( "The sound of your voice is almost completely muffled!" ) );
        msg = is_u ? _( "your muffled shout" ) : _( "an indistinct voice" );
    } else if( char_self.get_limb_score( limb_score_breathing ) < 0.5f ) {
        // The shout's volume is 1/2 or lower of what it would be without the penalty
        char_self.add_msg_if_player( m_warning, _( "The sound of your voice is significantly muffled!" ) );
    }

    sounds::sound( char_self.world(), char_self.pos_bub(), noise,
                   order ? sounds::sound_t::order : sounds::sound_t::alert, msg, false, "shout",
                   shout );
}

void ccb::domains::character::signal_nemesis( Character &char_self )
{
    if( ccb::sim::WorldRuntime *const wr = char_self.world();
        wr != nullptr && wr->mp_hooks() != nullptr &&
        wr->mp_hooks()->is_client_mode( *wr ) ) {
        return;
    }
    const tripoint_abs_omt ompos = char_self.pos_abs_omt();
    const tripoint_abs_sm smpos = project_to < coords::sm > ( ompos );
    if( char_self.world() != nullptr && char_self.world()->overmaps() != nullptr ) {
        char_self.world()->overmaps()->signal_nemesis( smpos, char_self.getID() );
    }
}


void ccb::domains::character::pause( Character &char_self )
{
    char_self.set_moves( 0 );
    char_self.body_state().recoil = MAX_RECOIL;
    map &here = char_self.active_map();

    // effects of being partially/fully underwater
    if( !char_self.body_state().in_vehicle && !here.has_flag_furn( "BRIDGE", char_self.pos_bub( ) ) ) {
        if( char_self.underwater ) {
            // TODO: gain "swimming" proficiency but not "athletics" skill
            ccb::domains::character::drench( char_self,  100, char_self.get_drenching_body_parts(), false );
        } else if( here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, char_self.pos_bub() ) ) {
            // TODO: gain "swimming" proficiency but not "athletics" skill
            // Same as above, except no head/eyes/mouth
            ccb::domains::character::drench( char_self,  100, char_self.get_drenching_body_parts( false ), false );
        } else if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, char_self.pos_bub() ) ) {
            ccb::domains::character::drench( char_self,  80, char_self.get_drenching_body_parts( false, false ),
                    false );
        }
    }

    // Try to put out clothing/hair fire
    if( char_self.has_effect( effect_onfire ) ) {
        time_duration total_removed = 0_turns;
        time_duration total_left = 0_turns;
        bool on_ground = char_self.is_prone();
        for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
            effect &eff = char_self.get_effect( effect_onfire, bp );
            if( eff.is_null() ) {
                continue;
            }

            // TODO: Tools and skills
            total_left += eff.get_duration();
            // Being on the ground will smother the fire much faster because you can roll
            const time_duration dur_removed = on_ground ? eff.get_duration() / 2 + 2_turns : 1_turns;
            eff.mod_duration( -dur_removed );
            total_removed += dur_removed;
        }

        // Don't drop on the ground when the ground is on fire
        if( total_left > 1_minutes && !char_self.is_dangerous_fields( here.field_at( char_self.pos_bub() ) ) ) {
            char_self.add_effect( effect_downed, 2_turns, false, 0, true );
            char_self.add_msg_player_or_npc( m_warning,
                                   _( "You roll on the ground, trying to smother the fire!" ),
                                   _( "<npcname> rolls on the ground!" ) );
        } else if( total_removed > 0_turns ) {
            char_self.add_msg_player_or_npc( m_warning,
                                   _( "You attempt to put out the fire on you!" ),
                                   _( "<npcname> attempts to put out the fire on them!" ) );
        }
    }

    // put pressure on bleeding wound, prioritizing most severe bleeding that you can compress
    if( !char_self.body_state().controlling_vehicle && !char_self.is_armed() && char_self.has_effect( effect_bleed ) ) {
        int max = 0;
        bodypart_id bp_id = ccb::domains::character::most_staunchable_bp( char_self,  max );

        // Don't warn about encumbrance if your arms are broken
        int num_broken_arms = char_self.get_num_broken_body_parts_of_type( bp_type::arm );
        if( num_broken_arms ) {
            char_self.add_msg_player_or_npc( m_warning,
                                   _( "Your broken limb significantly hampers your efforts to put pressure on a bleeding wound!" ),
                                   _( "<npcname>'s broken limb significantly hampers their effort to put pressure on a bleeding wound!" ) );
        } else if( max < 10 ) {
            char_self.add_msg_player_or_npc( m_warning,
                                   _( "Your hands are too encumbered to effectively put pressure on a bleeding wound!" ),
                                   _( "<npcname>'s hands are too encumbered to effectively put pressure on a bleeding wound!" ) );
        }

        if( bp_id == bodypart_str_id::NULL_ID() ) {
            // We're bleeding, but couldn't find any bp we can staunch
            char_self.add_msg_player_or_npc( m_warning,
                                   _( "Your bleeding is beyond staunching barehanded!  Bandaging it or using a tourniquet might help." ),
                                   _( "<npcname>'s bleeding is beyond staunching barehanded!" ) );
        } else {
            // 5 - 20 sec per turn (with standard hands)
            time_duration benefit = 5_turns + 1_turns * max;
            effect &e = char_self.get_effect( effect_bleed, bp_id );
            e.mod_duration( - benefit );
            char_self.add_msg_player_or_npc( m_warning,
                                   _( "You put pressure on the bleeding wound…" ),
                                   _( "<npcname> puts pressure on the bleeding wound…" ) );
            char_self.practice_proficiency( proficiency_prof_wound_care, 1_turns );
        }
    }
    // on-pause effects for martial arts
    char_self.progression().martial_arts_data->ma_onpause_effects( char_self );
    char_self.progression().magic->channel_magic( char_self );

    if( !( char_self.world() != nullptr && char_self.world()->controls() != nullptr ?
           char_self.world()->controls()->controlled( char_self ) :
           char_self.has_native_player_control() ) ) {
        // The stuff below doesn't apply to NPCs
        // search_surroundings should eventually do, though
        return;
    }

    if( char_self.body_state().in_vehicle && ccb::sim::random::chance( char_self.world(),  8 ) ) {
        VehicleList vehs = here.get_vehicles();
        vehicle *veh = nullptr;
        for( wrapped_vehicle &v : vehs ) {
            veh = v.v;
            if( veh && veh->is_moving() && veh->player_in_control( here, char_self ) ) {
                double exp_temp = 1 + veh->total_mass( here ) / 400.0_kilogram +
                                  std::abs( veh->velocity / 3200.0 );
                int experience = static_cast < int >( exp_temp );
                if( exp_temp - experience > 0 &&
                    ccb::sim::random::ratio( char_self.world(),  exp_temp - experience, 1.0 ) ) {
                    experience++;
                }
                char_self.practice( skill_driving, experience );
                break;
            }
        }
    }

    ccb::domains::character::search_surroundings( char_self );
    ccb::domains::character::wait_effects( char_self );
}
