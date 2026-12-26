#include "domains/character/suffer_internal.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/subbodypart.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/output_text.h"
#include "domains/systems/rng.h"
#include "sim/effects/periodic_effect_engine.h"
#include "sim/stats/modifier_stack.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "sim/world/world_runtime.h"

static const json_character_flag json_flag_SUFFOCATION_IMMUNE( "SUFFOCATION_IMMUNE" );
static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_crowd_crushed( "crowd_crushed" );
static const sub_bodypart_str_id sub_body_part_head_throat( "head_throat" );
static const sub_bodypart_str_id sub_body_part_torso_neck( "torso_neck" );
static const sub_bodypart_str_id sub_body_part_torso_upper( "torso_upper" );

static bool crowd_pressure_absorbed( Character &you, float crowd_pressure )
{
    const float pressure_per_part = crowd_pressure / 3;
    bool pressure_absorbed = true;
    const auto absorb_bodypart_pressure = [&]( const bodypart_id & bp, float pressure_amount ) {
        damage_instance pressure( damage_bash, pressure_amount );
        you.absorb_hit( weakpoint_attack(), bp, pressure, weakpoint(), false );
        if( pressure.total_damage() > 0.0f ) {
            pressure_absorbed = false;
        }
    };
    const auto absorb_sub_bodypart_pressure = [&]( const sub_bodypart_id & sbp,
    float pressure_amount ) {
        damage_instance pressure( damage_bash, pressure_amount );
        you.absorb_hit( sbp, pressure, false );
        if( pressure.total_damage() > 0.0f ) {
            if( sbp == sub_body_part_head_throat.id() ) {
                you.absorb_hit( sub_body_part_torso_neck.id(), pressure, false );
                if( pressure.total_damage() > 0.0f ) {
                    pressure_absorbed = false;
                }
            } else {
                pressure_absorbed = false;
            }
        }
    };
    absorb_sub_bodypart_pressure( sub_body_part_torso_upper.id(), pressure_per_part );
    absorb_sub_bodypart_pressure( sub_body_part_head_throat.id(), pressure_per_part );
    absorb_bodypart_pressure( body_part_mouth.id(), pressure_per_part );

    if( pressure_absorbed ) {
        return true;
    }
    return false;
}

void suffer::while_grabbed( Character &you )
{
    // If you're grabbed you can't move around effectively, triggering the check
    // TODO: crowd crush without grabs
    // Count the number of monsters who can shove you
    // TODO: expand the search area - use the same logic as GROUP_BASH?
    map &here = you.active_map();
    creature_tracker *creatures = you.world() != nullptr ? you.world()->creatures() : nullptr;
    int crowd = 0;
    float crowd_pressure = 0.0f;
    int impassable_ter = 0;
    // This looks scary, but it's really just casting the enum to an integer. So medium size characters == 3.
    int your_size = static_cast<std::underlying_type_t<creature_size>>( you.get_size() );
    int crush_grabs_req = your_size - 1;
    // A crowd requires at least two grabbers.
    crush_grabs_req = std::max( 2, crush_grabs_req );

    for( auto&& dest : here.points_in_radius( you.pos_bub(), 1, 0 ) ) { // *NOPAD*
        const monster *const mon = creatures != nullptr ? creatures->creature_at<monster>( dest ) : nullptr;
        if( mon && mon->has_flag( mon_flag_GROUP_BASH ) ) {
            crowd++;
            const float bash_damage = mon->type->melee_damage.type_damage( damage_bash ) +
                                      mon->type->melee_dice * mon->type->melee_sides;
            crowd_pressure += std::max( 0.0f, bash_damage );
            add_msg_debug( debugmode::DF_CHARACTER, "Crowd pressure check: monster %s found, crowd size %d",
                           mon->name(), crowd );
        }
        if( here.impassable( dest ) ) {
            impassable_ter++;
        }
    }

    add_msg_debug( debugmode::DF_CHARACTER,
                   "Crowd pressure sum: character size requires %d grabbers, found %d ", crush_grabs_req, crowd );

    you.remove_effect( effect_crowd_crushed );

    // if we aren't near enough monsters with GROUP_BASH we won't suffocate
    if( crowd < crush_grabs_req ) {
        return;
    }

    // if you don't need to breathe, you can't suffocate from being crushed
    if( you.has_flag( json_flag_SUFFOCATION_IMMUNE ) ) {
        return;
    }

    // Getting crushed against the wall counts as a monster
    if( impassable_ter ) {
        you.add_msg_if_player( m_bad, _( "You're crushed against the walls!" ) );
        crowd += impassable_ter;
        crowd_pressure += impassable_ter * std::max( 1.0f,
                          crowd_pressure / ( crowd - impassable_ter ) );
    }

    if( crowd_pressure_absorbed( you, crowd_pressure ) ) {
        return;
    }

    int resistance = 5;
    if( ( you.has_effect( efftype_id( "downed" ) ) || you.is_prone() ) &&
        !you.has_trait( trait_id( "SLIMESPAWNER" ) ) ) {
        resistance -= 4;
    }
    if( you.weight_carried() > you.weight_capacity() * 0.75 ) {
        resistance -= 4;
    }
    if( you.has_trait( trait_id( "TRANSPIRATION" ) ) ||
        you.has_trait( trait_id( "SLIMESPAWNER" ) ) ) {
        resistance += 4;
    }
    if( you.has_active_mutation( trait_id( "SHELL2" ) ) ||
        you.has_active_mutation( trait_id( "SHELL3" ) ) ) {
        resistance += 20;
    }
    const int breathing_penalty = std::clamp( static_cast<int>(
                                      100 * ( 1 - you.get_limb_score( limb_score_id( "breathing" ) ) ) ), 0, 100 );
    if( ccb::sim::random::range( you.world(), 1, 100 + breathing_penalty ) <= resistance ) {
        return;
    }
    you.add_effect( effect_crowd_crushed, 2_turns );

    if( crowd == crush_grabs_req ) {
        // only a chance to lose breath at minimum grabs
        you.metabolism().oxygen -= ccb::sim::random::range( you.world(),  0, 1 );
    } else if( crowd <= crush_grabs_req * 2 ) {
        you.metabolism().oxygen -= 1;
    } else if( crowd <= crush_grabs_req * 3 ) {
        you.metabolism().oxygen -= ccb::sim::random::range( you.world(),  1, 2 );
    } else if( crowd <= crush_grabs_req * 4 ) {
        you.metabolism().oxygen -= 2;
    }

    // a few warnings before starting to take damage
    if( you.metabolism().oxygen <= 5 ) {
        you.add_msg_if_player( m_bad, _( "You're suffocating!" ) );
        if( you.world() != nullptr && &you == &you.world()->u() &&
            you.world()->distractions().distraction_oxygen ) {
            ccb::domains::game::cancel_activity_or_ignore_query( *you.world(), distraction_type::oxygen,
                    _( "You're suffocating!" ) );
        }
        // your characters chest is being crushed and you are dying
        you.apply_damage( nullptr, you.get_random_body_part_of_type( bp_type::torso ),
                          ccb::sim::random::range( you.world(),  1,
                                  4 ) );
    } else if( you.metabolism().oxygen <= 15 ) {
        you.add_msg_if_player( m_bad, _( "You can't breathe with all this weight!" ) );
    } else if( you.metabolism().oxygen <= 25 ) {
        you.add_msg_if_player( m_bad, _( "You're having difficulty breathing!" ) );
    }
}
