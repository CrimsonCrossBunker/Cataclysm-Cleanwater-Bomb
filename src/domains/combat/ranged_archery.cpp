#include "domains/combat/ranged.h"

#include "combat_internal.h"

#include "domains/map/map_viewpoint.h"
#include "domains/combat/ranged_actions.h"
#include "domains/combat/sling.h"
#include "domains/items/fault.h"

#include <algorithm>
#include <cmath>
#include "domains/systems/coordinates.h"
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/combat/dispersion.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/combat/projectile.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/combat/vfx_emit.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"

static const ammo_effect_str_id ammo_effect_ACT_ON_RANGED_HIT( "ACT_ON_RANGED_HIT" );
static const ammo_effect_str_id ammo_effect_BURST( "BURST" );
static const ammo_effect_str_id ammo_effect_HEAVY_HIT( "HEAVY_HIT" );
static const ammo_effect_str_id ammo_effect_LIGHTNING( "LIGHTNING" );
static const ammo_effect_str_id ammo_effect_NO_EMBED( "NO_EMBED" );
static const ammo_effect_str_id ammo_effect_NO_ITEM_DAMAGE( "NO_ITEM_DAMAGE" );
static const ammo_effect_str_id ammo_effect_SHATTER_SELF( "SHATTER_SELF" );
static const ammo_effect_str_id ammo_effect_TANGLE( "TANGLE" );
static const ammo_effect_str_id ammo_effect_WIDE( "WIDE" );
static const bionic_id fcl_bio_railgun( "fcl_bio_railgun" );
static const character_modifier_id character_modifier_limb_str_mod( "limb_str_mod" );
static const character_modifier_id
character_modifier_melee_thrown_move_balance_mod( "melee_thrown_move_balance_mod" );
static const character_modifier_id
character_modifier_melee_thrown_move_lift_mod( "melee_thrown_move_lift_mod" );
static const character_modifier_id character_modifier_thrown_dex_mod( "thrown_dex_mod" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_downed( "downed" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const material_id material_glass( "glass" );
static const proficiency_id proficiency_prof_bow_basic( "prof_bow_basic" );
static const proficiency_id proficiency_prof_bow_expert( "prof_bow_expert" );
static const proficiency_id proficiency_prof_bow_master( "prof_bow_master" );
static const skill_id skill_archery( "archery" );
static const skill_id skill_swimming( "swimming" );
static const skill_id skill_throw( "throw" );

using ccb::internal::combat_split::do_aim;

void practice_archery_proficiency( Character &p, const item &relevant )
{
    // Do nothing, we are not doing archery
    if( ccb::domains::items::gun_skill( relevant ) != skill_archery ) {
        return;
    }

    // We are already a master, practice has no effect
    if( p.has_proficiency( proficiency_prof_bow_master ) ) {
        return;
    }

    // Only train archery in multiples of 100 moves (or 1 turn) for performance, focus, and simplifying calculations
    p.archery_aim_counter++;
    if( p.archery_aim_counter > 100 ) {
        // Reset our counter
        p.archery_aim_counter = 0;

        // Intended to train prof_bow_basic from 0 to 100% in ~200 arrows in 5 hours from max aim, or 90s/arrow.
        // Additionally, a shortbow is used as the basis for number of moves per max aim shot at ~250 moves.
        // 90s/arrow / 2.5turns/arrow = 36s/turn. It is important to note, this is 200 arrows pre-focus.
        time_duration prof_exp = 36_seconds;

        // We don't know how to handle a bow yet
        if( !p.has_proficiency( proficiency_prof_bow_basic ) ) {
            p.practice_proficiency( proficiency_prof_bow_basic, prof_exp );
            return;
        }
        // We know how to handle a bow, but we are not an expert yet
        else if( !p.has_proficiency( proficiency_prof_bow_expert ) ) {
            p.practice_proficiency( proficiency_prof_bow_expert, prof_exp );
            return;
        }
        // We are an expert, lets practice to become a master
        else {
            p.practice_proficiency( proficiency_prof_bow_master, prof_exp );
            return;
        }
    }
}

// Apply stamina cost to archery which decreases due to proficiency
static void mod_stamina_archery( Character &you, const item &relevant )
{
    // Set activity level to 12 * str_ratio, with 12 being max (EXPLOSIVE_EXERCISE)
    // This ratio should never be below 0 and above 1
    const float str_ratio = static_cast<float>( ccb::domains::items::get_min_str( relevant,
                            you ) ) / std::max( 1, you.get_str() );
    ccb::domains::character::set_activity_level( you,
            EXPLOSIVE_EXERCISE * std::clamp( str_ratio, 0.0f, 1.0f ) );

    // Calculate stamina drain based on archery, athletics skill, and effective bow strength ratio
    const float archery_skill = you.get_skill_level( skill_archery );
    const float athletics_skill = you.get_skill_level( skill_swimming );
    const float skill_modifier = ( 2.0f * archery_skill + athletics_skill ) / 3.0f;
    const int stamina_cost = pow( 10.0f * str_ratio + 10 - skill_modifier, 2 );

    you.mod_stamina( -stamina_cost );
    add_msg_debug( debugmode::DF_RANGED,
                   "-%i stamina: %.1f str ratio, %.1f skill mod",
                   stamina_cost, str_ratio, skill_modifier );
}


namespace ccb::internal::combat_split
{
void do_aim( Character &you, const item &relevant, const Target_attributes &target,
             const double min_recoil )
{
    const aim_mods_cache aim_cache = ccb::domains::character::gen_aim_mods_cache( you,  relevant );
    const double aim_amount = ccb::domains::character::aim_per_move( you,  relevant,
                              you.body_state().recoil, target, aim_cache );
    if( aim_amount > 0 && you.body_state().recoil > min_recoil ) {
        // Increase aim at the cost of moves
        you.mod_moves( -1 );
        you.body_state().recoil = std::max( min_recoil, you.body_state().recoil - aim_amount );

        // Train archery proficiencies if we are doing archery
        if( ccb::domains::items::gun_skill( relevant ) == skill_archery ) {
            practice_archery_proficiency( you, relevant );

            // Only drain stamina on initial draw
            if( you.get_moves() == 1 ) {
                mod_stamina_archery( you, relevant );
            }
        }
    } else {
        // If aim is already maxed, we're just waiting, so pass the turn.
        you.set_moves( 0 );
    }
}
} // namespace ccb::internal::combat_split

void aim_gun_for_moves( Character &you, const item &weapon,
                        const tripoint_bub_ms &target_pos, int moves )
{
    const Target_attributes target( you.world(), you.pos_bub(), target_pos );
    const double minimum = calculate_aim_cap( you, target_pos );
    for( int i = 0; i < moves; ++i ) {
        do_aim( you, weapon, target, minimum );
    }
}
