#include "activities/activity_tracker.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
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
#include "domains/npc/npc_perception_cache.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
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
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/map/lightmap.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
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
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"


static const efftype_id effect_boomered( "boomered" );
static const efftype_id effect_contacts( "contacts" );
static const efftype_id effect_darkness( "darkness" );
static const efftype_id effect_glowing( "glowing" );
static const efftype_id effect_glowy_led( "glowy_led" );
static const efftype_id effect_in_pit( "in_pit" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_no_sight( "no_sight" );
static const efftype_id effect_transition_contacts( "transition_contacts" );
static const field_type_str_id field_fd_clairvoyant( "fd_clairvoyant" );
static const json_character_flag json_flag_CLAIRVOYANCE( "CLAIRVOYANCE" );
static const json_character_flag json_flag_CLAIRVOYANCE_PLUS( "CLAIRVOYANCE_PLUS" );
static const json_character_flag json_flag_ENHANCED_VISION( "ENHANCED_VISION" );
static const json_character_flag json_flag_EYE_MEMBRANE( "EYE_MEMBRANE" );
static const json_character_flag json_flag_INVISIBLE( "INVISIBLE" );
static const json_character_flag json_flag_MYOPIC( "MYOPIC" );
static const json_character_flag json_flag_MYOPIC_IN_LIGHT( "MYOPIC_IN_LIGHT" );
static const json_character_flag
json_flag_MYOPIC_IN_LIGHT_SUPERNATURAL( "MYOPIC_IN_LIGHT_SUPERNATURAL" );
static const json_character_flag json_flag_MYOPIC_SUPERNATURAL( "MYOPIC_SUPERNATURAL" );
static const json_character_flag json_flag_NIGHT_VISION( "NIGHT_VISION" );
static const json_character_flag json_flag_NVG_GREEN( "NVG_GREEN" );
static const json_character_flag json_flag_SEESLEEP( "SEESLEEP" );
static const json_character_flag json_flag_SUPER_CLAIRVOYANCE( "SUPER_CLAIRVOYANCE" );
static const limb_score_id limb_score_night_vis( "night_vis" );
static const trait_id trait_BIRD_EYE( "BIRD_EYE" );
static const trait_id trait_DEBUG_CLOAK( "DEBUG_CLOAK" );
static const trait_id trait_DEBUG_NIGHTVISION( "DEBUG_NIGHTVISION" );
static const trait_id trait_NIGHTVISION( "NIGHTVISION" );
static const trait_id trait_NIGHTVISION2( "NIGHTVISION2" );
static const trait_id trait_NIGHTVISION3( "NIGHTVISION3" );
static const trait_id trait_PER_SLIME( "PER_SLIME" );
static const trait_id trait_PER_SLIME_OK( "PER_SLIME_OK" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );

int Character::sight_range( float light_level ) const
{
    if( light_level == 0 ) {
        return 1;
    }
    /* Via Beer-Lambert we have:
     * light_level * (1 / exp( LIGHT_TRANSPARENCY_OPEN_AIR * distance) ) <= LIGHT_AMBIENT_LOW
     * Solving for distance:
     * 1 / exp( LIGHT_TRANSPARENCY_OPEN_AIR * distance ) <= LIGHT_AMBIENT_LOW / light_level
     * 1 <= exp( LIGHT_TRANSPARENCY_OPEN_AIR * distance ) * LIGHT_AMBIENT_LOW / light_level
     * light_level <= exp( LIGHT_TRANSPARENCY_OPEN_AIR * distance ) * LIGHT_AMBIENT_LOW
     * log(light_level) <= LIGHT_TRANSPARENCY_OPEN_AIR * distance + log(LIGHT_AMBIENT_LOW)
     * log(light_level) - log(LIGHT_AMBIENT_LOW) <= LIGHT_TRANSPARENCY_OPEN_AIR * distance
     * log(LIGHT_AMBIENT_LOW / light_level) <= LIGHT_TRANSPARENCY_OPEN_AIR * distance
     * log(LIGHT_AMBIENT_LOW / light_level) * (1 / LIGHT_TRANSPARENCY_OPEN_AIR) <= distance
     */

    const float ambient_at_pos =
        ( world() != nullptr && world()->active_map_context() != nullptr ) ?
        active_map().ambient_light_at( pos_bub() ) : light_level;
    int range = static_cast<int>( -std::log( ccb::domains::character::get_vision_threshold( *this,
                                  ambient_at_pos ) / light_level ) /
                                  LIGHT_TRANSPARENCY_OPEN_AIR );

    // Clamp to [1, sight_max].
    return clamp( range, 1, body_state_.sight_max );
}

int ccb::domains::character::unimpaired_range( const Character &char_self )
{
    return std::min( char_self.body_state().sight_max, MAX_VIEW_DISTANCE );
}

bool ccb::domains::character::overmap_los( const Character &char_self,  const tripoint_abs_omt &omt,
        int sight_points )
{
    const tripoint_abs_omt ompos = char_self.pos_abs_omt();
    const point_rel_omt offset = omt.xy() - ompos.xy();
    if( offset.x() < -sight_points || offset.x() > sight_points ||
        offset.y() < -sight_points || offset.y() > sight_points ) {
        // Outside maximum sight range
        return false;
    }

    const std::vector<tripoint_abs_omt> line = line_to( ompos, omt );
    overmapbuffer *omb = ( char_self.world() != nullptr ) ? char_self.world()->overmaps() : nullptr;
    if( !line.empty() && omb == nullptr ) {
        return false;
    }
    for( size_t i = 0; i < line.size() && sight_points >= 0; i++ ) {
        const tripoint_abs_omt &pt = line[i];
        const oter_id &ter = omb->ter( pt );
        sight_points -= static_cast<int>( ter->get_see_cost() );
        if( sight_points < 0 ) {
            return false;
        }
    }
    return true;
}

int ccb::domains::character::overmap_sight_range( const Character &char_self,  float light_level )
{
    // How many map tiles I can see given the light??
    int sight = char_self.sight_range( light_level );
    // What are these doing???
    if( sight < SEEX ) {
        sight = 0;
    }
    if( sight <= SEEX * 4 ) {
        sight /= ( SEEX / 2 );
    }

    // Clamp it for some reason?
    if( sight > 0 ) {
        sight = 6;
    }

    // enchantment modifiers
    sight += char_self.enchantment_cache->get_value_add( enchant_vals::mod::OVERMAP_SIGHT );
    float multiplier = 1 + char_self.enchantment_cache->get_value_multiply(
                           enchant_vals::mod::OVERMAP_SIGHT );

    // If sight got changed due OVERMAP_SIGHT, process the rest of the modifiers, otherwise skip them
    if( sight > 0 ) {
        // The higher your perception, the farther you can see.
        sight += static_cast<int>( char_self.get_per() / 2 );
    }

    if( sight == 0 ) {
        return 0;
    }

    return std::max<int>( std::round( sight * multiplier ), 3 );
}

int ccb::domains::character::overmap_modified_sight_range( const Character &char_self,
        float light_level )
{
    int sight = ccb::domains::character::overmap_sight_range( char_self,  light_level );

    // The higher up you are, the farther you can see.
    sight += std::max( 0, char_self.posz() ) * 2;

    // Binoculars double your sight range.
    // When adding checks here, also call ccb::domains::game::update_overmap_seen at the place they first become true
    bool has_optic = char_self.cache_has_item_with( flag_ZOOM ) ||
                     char_self.has_flag( json_flag_ENHANCED_VISION ) ||
                     ( char_self.is_mounted() &&
                       char_self.body_state().mounted_creature->has_flag( mon_flag_MECH_RECON_VISION ) );
    if( !has_optic && char_self.world() != nullptr &&
        char_self.world()->active_map_context() != nullptr ) {
        const map &here = char_self.active_map();
        has_optic = here.veh_at(
                        char_self.pos_bub() ).avail_part_with_feature( "ENHANCED_VISION" ).has_value();
    }

    const bool has_scoped_gun = char_self.cache_has_item_with( "is_gun",
    &item::is_gun, [&]( const item & gun ) {
        for( const item *mod : ccb::domains::items::gunmods( gun ) ) {
            if( mod->has_flag( flag_ZOOM ) ) {
                return true;
            }
        }
        return false;
    } );

    if( has_optic || has_scoped_gun ) {
        sight *= 2;
    }

    if( sight == 0 ) {
        return 0;
    }

    return std::max( sight, 3 );
}

int ccb::domains::character::clairvoyance( const Character &char_self )
{
    if( char_self.body_state().vision_mode_cache[VISION_CLAIRVOYANCE_SUPER] ) {
        return MAX_CLAIRVOYANCE;
    }

    if( char_self.body_state().vision_mode_cache[VISION_CLAIRVOYANCE_PLUS] ) {
        return 8;
    }

    if( char_self.body_state().vision_mode_cache[VISION_CLAIRVOYANCE] ) {
        return 3;
    }

    return 0;
}

bool ccb::domains::character::sight_impaired( const Character &char_self )
{
    const bool in_light = char_self.world() != nullptr &&
                          char_self.world()->active_map_context() != nullptr &&
                          char_self.active_map().ambient_light_at( char_self.pos_bub() ) > LIGHT_AMBIENT_LIT;
    return ( ( char_self.has_effect( effect_boomered ) || char_self.has_effect( effect_no_sight ) ||
               char_self.has_effect( effect_darkness ) ) &&
             ( !char_self.has_trait( trait_PER_SLIME_OK ) ) ) ||
           ( char_self.underwater && !char_self.has_flag( json_flag_EYE_MEMBRANE ) &&
             !char_self.worn_with_flag( flag_SWIM_GOGGLES ) ) ||
           ( ( char_self.has_flag( json_flag_MYOPIC ) || ( in_light &&
                   char_self.has_flag( json_flag_MYOPIC_IN_LIGHT ) ) ) &&
             !char_self.worn_with_flag( flag_FIX_NEARSIGHT ) &&
             !char_self.has_effect( effect_contacts ) &&
             !char_self.has_effect( effect_transition_contacts ) &&
             !char_self.has_flag( json_flag_ENHANCED_VISION ) ) ||
           ( in_light && char_self.has_flag( json_flag_MYOPIC_IN_LIGHT_SUPERNATURAL ) ) ||
           char_self.has_flag( json_flag_MYOPIC_SUPERNATURAL ) ||
           char_self.has_trait( trait_PER_SLIME ) || char_self.is_blind();
}



// This must be called when any of the following change:
// - effects
// - bionics
// - traits
// - underwater
// - clothes
// With the exception of clothes, all changes to these character attributes must
// occur through a function in this class which calls this function. Clothes are
// typically added/removed with wear() and takeoff(), but direct access to the
// 'wears' vector is still allowed due to refactor exhaustion.
void ccb::domains::character::recalc_sight_limits( Character &char_self )
{
    char_self.body_state().sight_max = 9999;
    char_self.body_state().vision_mode_cache.reset();
    const bool has_any_effects = char_self.has_any_effects();
    const bool has_any_mutations = !char_self.body_state().cached_mutations.empty();
    const bool in_light = char_self.world() != nullptr &&
                          char_self.world()->active_map_context() != nullptr &&
                          char_self.active_map().ambient_light_at( char_self.pos_bub() ) > LIGHT_AMBIENT_LIT;
    bool in_shell = has_any_mutations &&
                    ( char_self.has_active_mutation( trait_SHELL2 ) ||
                      char_self.has_active_mutation( trait_SHELL3 ) );

    // Set sight_max.
    const bool controlled = char_self.world() != nullptr && char_self.world()->controls() != nullptr ?
                            char_self.world()->controls()->controlled( char_self ) :
                            char_self.has_native_player_control();
    if( char_self.is_blind() ||
        ( controlled && char_self.in_sleep_state() && !char_self.has_flag( json_flag_SEESLEEP ) ) ||
        ( has_any_effects && char_self.has_effect( effect_narcosis ) ) ) {
        char_self.body_state().sight_max = 0;
    } else if( has_any_effects && char_self.has_effect( effect_boomered ) &&
               ( !has_any_mutations || !char_self.has_trait( trait_PER_SLIME_OK ) ) ) {
        char_self.body_state().sight_max = 1;
        char_self.body_state().vision_mode_cache.set( BOOMERED );
    } else if( ( has_any_effects &&
                 ( char_self.has_effect( effect_in_pit ) || char_self.has_effect( effect_no_sight ) ) ) ||
               ( char_self.underwater && !char_self.has_flag( json_flag_EYE_MEMBRANE ) &&
                 !char_self.worn_with_flag( flag_SWIM_GOGGLES ) ) ) {
        char_self.body_state().sight_max = 1;
    } else if( in_shell ) { // NOLINT(bugprone-branch-clone)
        // You can kinda see out a bit.
        char_self.body_state().sight_max = 2;
    } else if( has_any_mutations && char_self.has_trait( trait_PER_SLIME ) ) {
        char_self.body_state().sight_max = 8;
    } else if( ( ( char_self.has_flag( json_flag_MYOPIC ) || ( in_light &&
                   char_self.has_flag( json_flag_MYOPIC_IN_LIGHT ) ) ) &&
                 !char_self.worn_with_flag( flag_FIX_NEARSIGHT ) &&
                 ( !has_any_effects ||
                   ( !char_self.has_effect( effect_contacts ) &&
                     !char_self.has_effect( effect_transition_contacts ) ) ) ) ||
               ( in_light && char_self.has_flag( json_flag_MYOPIC_IN_LIGHT_SUPERNATURAL ) ) ||
               char_self.has_flag( json_flag_MYOPIC_SUPERNATURAL )
             ) {
        char_self.body_state().sight_max = 12;
    } else if( has_any_effects && char_self.has_effect( effect_darkness ) ) {
        char_self.body_state().vision_mode_cache.set( DARKNESS );
        char_self.body_state().sight_max = 10;
    }

    // Debug-only NV, by vache's request
    if( has_any_mutations && char_self.has_trait( trait_DEBUG_NIGHTVISION ) ) {
        char_self.body_state().vision_mode_cache.set( DEBUG_NIGHTVISION );
    }
    if( ccb::domains::character::has_nv_goggles( char_self ) ) {
        char_self.body_state().vision_mode_cache.set( NV_GOGGLES );
    }
    if( ( has_any_mutations && char_self.has_active_mutation( trait_NIGHTVISION3 ) ) ||
        ( char_self.is_mounted() &&
          char_self.body_state().mounted_creature->has_flag( mon_flag_MECH_RECON_VISION ) ) ) {
        char_self.body_state().vision_mode_cache.set( NIGHTVISION_3 );
    }
    if( has_any_mutations && char_self.has_active_mutation( trait_NIGHTVISION2 ) ) {
        char_self.body_state().vision_mode_cache.set( NIGHTVISION_2 );
    }
    if( has_any_mutations && char_self.has_active_mutation( trait_NIGHTVISION ) ) {
        char_self.body_state().vision_mode_cache.set( NIGHTVISION_1 );
    }
    if( has_any_mutations && char_self.has_trait( trait_BIRD_EYE ) ) {
        char_self.body_state().vision_mode_cache.set( BIRD_EYE );
    }

    if( char_self.has_flag( json_flag_SUPER_CLAIRVOYANCE ) ) {
        char_self.body_state().vision_mode_cache.set( VISION_CLAIRVOYANCE_SUPER );
    } else if( char_self.has_flag( json_flag_CLAIRVOYANCE_PLUS ) ) {
        char_self.body_state().vision_mode_cache.set( VISION_CLAIRVOYANCE_PLUS );
    } else if( char_self.has_flag( json_flag_CLAIRVOYANCE ) ) {
        char_self.body_state().vision_mode_cache.set( VISION_CLAIRVOYANCE );
    }
    if( ccb::domains::npcs::NpcTurnPerceptionCache *const pc =
            ccb::domains::npcs::get_active_npc_perception_cache( char_self.world() ) ) {
        pc->invalidate_character( &char_self );
    }
}

static float threshold_for_range( float range )
{
    constexpr float epsilon = 0.01f;
    return LIGHT_AMBIENT_MINIMAL / std::exp( range * LIGHT_TRANSPARENCY_OPEN_AIR ) - epsilon;
}

float ccb::domains::character::get_vision_threshold( const Character &char_self,
        float light_level )
{
    if( char_self.body_state().vision_mode_cache[DEBUG_NIGHTVISION] ) {
        // Debug vision always works with absurdly little light.
        return 0.01;
    }

    // As light_level goes from LIGHT_AMBIENT_MINIMAL to LIGHT_AMBIENT_LIT,
    // dimming goes from 1.0 to 2.0.
    const float dimming_from_light = 1.0f + ( ( light_level - LIGHT_AMBIENT_MINIMAL ) /
                                     ( LIGHT_AMBIENT_LIT - LIGHT_AMBIENT_MINIMAL ) );

    ccb::domains::npcs::NpcTurnPerceptionCache *const pc =
        ccb::domains::npcs::get_active_npc_perception_cache( char_self.world() );
    std::optional<float> *memo_slot = nullptr;
    if( pc != nullptr ) {
        if( &char_self == pc->player_ptr ) {
            memo_slot = &pc->player_base_vision_threshold;
        } else if( ccb::domains::npcs::NpcSnapshotEntry *const entry =
                       pc->find_npc( char_self.as_npc() ) ) {
            memo_slot = &entry->base_vision_threshold;
        }
        if( memo_slot != nullptr && memo_slot->has_value() ) {
            return std::min( LIGHT_AMBIENT_LOW, **memo_slot * dimming_from_light );
        }
    }

    float range = char_self.get_per() / 3.0f;
    if( char_self.body_state().vision_mode_cache[NIGHTVISION_3] ) {
        range += 10;
    } else if( char_self.body_state().vision_mode_cache[NIGHTVISION_2] ) {
        range += 4.5;
    } else if( char_self.body_state().vision_mode_cache[NIGHTVISION_1] ) {
        range += 2;
    }

    if( char_self.body_state().vision_mode_cache[BIRD_EYE] ) {
        range++;
    }

    // bionic night vision and other old night vision flagged items
    if( char_self.worn_with_flag( flag_GNV_EFFECT ) || char_self.has_flag( json_flag_NIGHT_VISION ) ) {
        range += 10;
    } else {
        range = char_self.enchantment_cache->modify_value( enchant_vals::mod::NIGHT_VIS, range );
    }

    // Clamp range to 1+, so that we can always see where we are
    range = std::max( 1.0f, range * char_self.get_limb_score( limb_score_night_vis ) );

    const float base_threshold = threshold_for_range( range );
    if( memo_slot != nullptr ) {
        *memo_slot = base_threshold;
    }
    return std::min( LIGHT_AMBIENT_LOW, base_threshold * dimming_from_light );
}



// Returned values range from 1.0 (unimpeded vision) to 11.0 (totally blind).
//  1.0 is LIGHT_AMBIENT_LIT or brighter
//  4.0 is a dark clear night, barely bright enough for reading and crafting
//  6.0 is LIGHT_AMBIENT_DIM
//  7.3 is LIGHT_AMBIENT_MINIMAL, a dark cloudy night, unlit indoors
// 11.0 is zero light or blindness
float Character::fine_detail_vision_mod( const tripoint_bub_ms &p, bool ignore_light ) const
{
    // PER_SLIME_OK implies you can get enough eyes around the bile
    // that you can generally see.  There still will be the haze, but
    // it's annoying rather than limiting.
    if( is_blind() ||
        ( ( has_effect( effect_boomered ) || has_effect( effect_darkness ) ) &&
          !has_trait( trait_PER_SLIME_OK ) ) ) {
        return 11.0;
    }
    if( ignore_light ) {
        return 1.0;
    }
    // Scale linearly as light level approaches LIGHT_AMBIENT_LIT.
    // If we're actually a source of light, assume we can direct it where we need it.
    // Therefore give a hefty bonus relative to ambient light.
    float own_light = std::max( 1.0f,
                                LIGHT_AMBIENT_LIT - ccb::domains::character::active_light( *this ) - 2.0f );

    // Same calculation as above, but with a result 3 lower.
    float ambient_light = 1.0f;
    if( world() != nullptr && world()->active_map_context() != nullptr ) {
        const tripoint_bub_ms check_p = p.is_invalid() ? pos_bub() : p;
        const bool is_u = world()->primary_character() == this;
        if( is_u || ( world()->primary_character() != nullptr &&
                      check_p.z() == world()->primary_character()->pos_bub().z() ) ) {
            const map &here = active_map();
            ambient_light = std::max( 1.0f,
                                      LIGHT_AMBIENT_LIT - here.ambient_light_at( check_p ) + 1.0f );
        }
    }

    return std::min( own_light, ambient_light );
}


bool ccb::domains::character::has_nv_goggles( Character &char_self )
{
    auto &body = char_self.body_state();
    if( !body.nv_cached ) {
        body.nv_cached = true;
        body.nv_goggles_cached_val =
            char_self.worn_with_flag( flag_GNV_EFFECT ) ||
            char_self.has_flag( json_flag_NIGHT_VISION ) ||
            char_self.worn_with_flag( json_flag_NVG_GREEN ) ||
            ccb::domains::character::has_worn_module_with_flag( char_self, json_flag_NVG_GREEN );
    }
    return body.nv_goggles_cached_val;
}


bool ccb::domains::character::is_invisible( const Character &char_self )
{
    return char_self.has_flag( json_flag_INVISIBLE ) ||
           ccb::domains::character::is_wearing_active_optcloak( char_self ) ||
           char_self.has_trait( trait_DEBUG_CLOAK );
}

int ccb::domains::character::visibility( const Character &char_self,  bool, int )
{
    // 0-100 %
    if( ccb::domains::character::is_invisible( char_self ) ) {
        return 0;
    }
    // TODO:
    // if ( dark_clothing() && light check ...
    // or add STEALTH_MODIFIER enchantment to dark clothes
    int stealth_modifier = char_self.enchantment_cache->modify_value(
                               enchant_vals::mod::STEALTH_MODIFIER, 1 );
    return clamp( 100 - stealth_modifier, 40, 160 );
}

/*
 * Calculate player brightness based on the brightest active item, as
 * per itype tag LIGHT_* and optional CHARGEDIM ( fade starting at 20% charge )
 * item.light.* is -unimplemented- for the moment, as it is a custom override for
 * applying light sources/arcs with specific angle and direction.
 */
float ccb::domains::character::active_light( const Character &char_self )
{
    float lumination = 0.0f;

    int maxlum = 0;
    const map *const here = ( char_self.world() != nullptr &&
                              char_self.world()->active_map_context() != nullptr )
                            ? &char_self.world()->current_map()
                            : nullptr;
    ccb::domains::character::cache_visit_items_with( char_self,  "is_emissive", &item::is_emissive,
    [&maxlum, here]( const item_location & it ) {
        const int lumit = here != nullptr
                          ? ccb::domains::items::getlight_emit( *it, *here )
                          : ccb::domains::items::getlight_emit( *it );
        if( maxlum < lumit ) {
            maxlum = lumit;
        }
    } );

    lumination = static_cast<float>( maxlum );

    float mut_lum = 0.0f;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        float curr_lum = 0.0f;
        for( const std::pair<const bodypart_str_id, float> &elem : mut->lumination ) {
            const float lum_coverage = char_self.inventory_state().worn.coverage_with_flags_exclude(
                                           elem.first.id(),
            { flag_ALLOWS_NATURAL_ATTACKS, flag_SEMITANGIBLE, flag_PERSONAL } ) / 100.0f;
            curr_lum += elem.second * ( 1 - lum_coverage );
        }
        mut_lum += curr_lum;
    }

    lumination = std::max( lumination, mut_lum );

    lumination = std::max( lumination,
                           static_cast<float>( char_self.enchantment_cache->modify_value( enchant_vals::mod::LUMINATION,
                                   0 ) ) );

    if( lumination < 5 && ( char_self.has_effect( effect_glowing ) ||
                            char_self.has_effect( effect_glowy_led ) ) ) {
        lumination = 5;
    }
    return lumination;
}

bool ccb::domains::character::sees_with_specials( const Character &char_self,
        const Creature &critter )
{
    const const_dialogue d( get_const_talker_for( char_self ), get_const_talker_for( critter ) );
    const enchant_cache::special_vision foo = char_self.enchantment_cache->get_vision( d );

    if( char_self.enchantment_cache->get_vision_can_see( foo ) ) {
        return true;
    }
    return false;
}


bool Character::sees( const map &here, const tripoint_bub_ms &t, bool is_avatar,
                      int range_mod ) const
{
    const int wanted_range = rl_dist( ccb::domains::maps::observer_position( here,  *this ), t );
    bool can_see = ( world() != nullptr && world()->primary_character() == this ) ?
                   here.pl_sees( t, std::min( body_state_.sight_max, wanted_range ) ) :
                   Creature::sees( here, t, is_avatar, range_mod );
    // Clairvoyance is now pretty cheap, so we can check it early
    if( wanted_range < MAX_CLAIRVOYANCE &&
        wanted_range < ccb::domains::character::clairvoyance( *this ) ) {
        return true;
    }

    return can_see;
}

bool Character::sees( const map &here, const Creature &critter ) const
{
    // This handles only the player/npc specific stuff (monsters don't have traits or bionics).
    const int dist = rl_dist( ccb::domains::maps::observer_position( here,  *this ),
                              critter.pos_bub( here ) );
    if( std::abs( ccb::domains::maps::observer_position( here,
                  *this ).z() - critter.posz() ) > ccb::domains::maps::observer_z_range( here,
                          *this ) ) {
        return false;
    }
    if( dist < MAX_CLAIRVOYANCE && dist < ccb::domains::character::clairvoyance( *this ) ) {
        return true;
    }
    // Only players can spot creatures through clairvoyance fields
    if( ( world() != nullptr && world()->controls() != nullptr ?
          world()->controls()->controlled( *this ) : has_native_player_control() ) &&
        field_fd_clairvoyant.is_valid() &&
        here.get_field( critter.pos_bub( here ), field_fd_clairvoyant ) ) {
        return true;
    }
    return Creature::sees( here, critter );
}
