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
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"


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

bool ccb::domains::character::practice_combat( Character &char_self,  const skill_id &id,
        int amount, double training_level )
{
    const double multiplier = combat_training_multiplier( char_self.get_skill_level( id ),
                              training_level );
    return char_self.practice( id, roll_remainder( char_self.world(),  amount * multiplier ),
                               MAX_SKILL );
}

static int calc_practice_focus_drain( int focus_pool, int amount, int sensitivity )
{
    double focus_drain = std::max( focus_pool / 100, amount );
    if( sensitivity < 50 ) {
        focus_drain *= 1.0 + std::min( 0.5, ( 50 - sensitivity ) * 0.01 );
    } else if( sensitivity > 200 ) {
        focus_drain *= 1.0 - std::min( 0.5, ( sensitivity - 200 ) * 0.001 );
    }
    if( focus_drain >= 1000 ) {
        return static_cast<int>( focus_drain );
    }
    return static_cast<int>( ( focus_drain * focus_drain ) / 1000 );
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

        const bool predator_training_combat = has_flag( json_flag_PRED4 ) && skill.is_combat_skill();
        if( skill.training_consumes_focus() && !predator_training_combat ) {
            mind_.focus_pool -= calc_practice_focus_drain(
                                    mind_.focus_pool, amount,
                                    ccb::domains::character::get_sensitive( *this ) );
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
    shout_multiplier = char_self.enchantment_cache->modify_value(
                           enchant_vals::mod::SHOUT_NOISE_STR_MULT,
                           shout_multiplier );
    shout_multiplier_latter = char_self.enchantment_cache->modify_value(
                                  enchant_vals::mod::SHOUT_NOISE_STR_MULT,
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

    const bool is_u = char_self.world() != nullptr &&
                      char_self.world()->primary_character() == &char_self;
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


static void pause_smother_fire( Character &char_self, map &here )
{
    time_duration total_removed = 0_turns;
    time_duration total_left = 0_turns;
    const bool on_ground = char_self.is_prone();
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        effect &eff = char_self.get_effect( effect_onfire, bp );
        if( eff.is_null() ) {
            continue;
        }
        total_left += eff.get_duration();
        const time_duration dur_removed = on_ground ? eff.get_duration() / 2 + 2_turns : 1_turns;
        eff.mod_duration( -dur_removed );
        total_removed += dur_removed;
    }
    if( total_left > 1_minutes &&
        !char_self.is_dangerous_fields( here.field_at( char_self.pos_bub() ) ) ) {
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
            ccb::domains::character::drench( char_self,  100, char_self.get_drenching_body_parts( false ),
                                             false );
        } else if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, char_self.pos_bub() ) ) {
            ccb::domains::character::drench( char_self,  80, char_self.get_drenching_body_parts( false, false ),
                                             false );
        }
    }

    // Try to put out clothing/hair fire
    if( char_self.has_effect( effect_onfire ) ) {
        pause_smother_fire( char_self, here );
    }

    // put pressure on bleeding wound, prioritizing most severe bleeding that you can compress
    if( !char_self.body_state().controlling_vehicle && !char_self.is_armed() &&
        char_self.has_effect( effect_bleed ) ) {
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
