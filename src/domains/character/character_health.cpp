#include "domains/character/character.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_tracker.h"
#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/disease.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "sim/map/map_world_access.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/movement/move_mode.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/character/skill.h"
#include "domains/character/sleep.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/wound.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "sim/prompts/gameplay_bridge_port.h"


static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );
static const bionic_id bio_synlungs( "bio_synlungs" );
static const character_modifier_id
character_modifier_melee_stamina_cost_mod( "melee_stamina_cost_mod" );
static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_crowd_crushed( "crowd_crushed" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_sleep( "sleep" );
static const itype_id fuel_type_animal( "animal" );
static const itype_id fuel_type_muscle( "muscle" );
static const itype_id itype_beartrap( "beartrap" );
static const itype_id itype_rope_6( "rope_6" );
static const itype_id itype_snare_trigger( "snare_trigger" );
static const json_character_flag json_flag_GRAB( "GRAB" );
static const json_character_flag json_flag_NO_BODY_HEAT( "NO_BODY_HEAT" );
static const limb_score_id limb_score_breathing( "breathing" );
static const trait_id trait_GLASSJAW( "GLASSJAW" );
static const trait_id trait_HEAVYSLEEPER( "HEAVYSLEEPER" );
static const trait_id trait_HEAVYSLEEPER2( "HEAVYSLEEPER2" );
static const trait_id trait_M_SKIN3( "M_SKIN3" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );

namespace io
{

template<>
std::string enum_to_string<blood_type>( blood_type data )
{
    switch( data ) {
            // *INDENT-OFF*
        case blood_type::blood_O: return "O";
        case blood_type::blood_A: return "A";
        case blood_type::blood_B: return "B";
        case blood_type::blood_AB: return "AB";
        case blood_type::blood_acid: return "Acid";
            // *INDENT-ON*
        case blood_type::num_bt:
            break;
    }
    cata_fatal( "Invalid blood_type" );
}

} // namespace io

bool ccb::domains::character::can_recover_oxygen( const Character &char_self )
{
    return char_self.get_limb_score( limb_score_breathing ) > 0.5f && !char_self.is_underwater() &&
           !( char_self.has_effect_with_flag( json_flag_GRAB ) && char_self.has_effect( effect_crowd_crushed ) ) &&
           !( char_self.has_bionic( bio_synlungs ) &&
              !ccb::domains::character::has_active_bionic( char_self,  bio_synlungs ) );
}

bool Character::is_warm() const
{
    if( has_flag( json_flag_NO_BODY_HEAT ) ) {
        return false;
    } else {
        return true;
    }
}

int ccb::domains::character::get_fat_to_hp( const Character &char_self )
{
    int fat_to_hp = ( char_self.get_bmi_fat() - character_weight_category::normal );
    fat_to_hp = char_self.enchantment_cache->modify_value( enchant_vals::mod::FAT_TO_MAX_HP, fat_to_hp );
    return fat_to_hp;
}

void ccb::domains::character::react_to_felt_pain( Character &char_self,  int intensity )
{
    if( intensity <= 0 ) {
        return;
    }
    ccb::sim::WorldRuntime *const wr = char_self.world();
    if( wr != nullptr && wr->distractions().distraction_pain &&
        wr->primary_avatar() != nullptr && &char_self == &wr->u() && intensity >= 2 ) {
        ccb::domains::game::cancel_activity_or_ignore_query(
            *wr, distraction_type::pain, _( "Ouch, something hurts!" ) );
    }
    // Only a large pain burst will actually wake people while sleeping.
    if( char_self.has_effect( effect_sleep ) && char_self.get_effect( effect_sleep ).get_duration() > 0_turns &&
        !char_self.has_effect( effect_narcosis ) ) {
        int pain_thresh = ccb::sim::random::range( char_self.world(),  3, 5 );

        // Sensitivity shifts the pain wake-up threshold by up to ±100%.
        pain_thresh = std::max( 1, pain_thresh + ( 100 - ccb::domains::character::get_sensitive( char_self ) ) / 25 );

        if( char_self.has_bionic( bio_sleep_shutdown ) ) {
            pain_thresh += 999;
        } else if( char_self.has_trait( trait_HEAVYSLEEPER ) ) {
            pain_thresh += 2;
        } else if( char_self.has_trait( trait_HEAVYSLEEPER2 ) ) {
            pain_thresh += 5;
        }

        if( intensity >= pain_thresh ) {
            char_self.wake_up();
        }
    }
}

bool Character::is_dead_state() const
{
    if( body_state_.cached_dead_state.has_value() ) {
        return body_state_.cached_dead_state.value();
    }

    body_state_.cached_dead_state = false;
    // we want to warn the player with a debug message if they are invincible. this should be unimportant once wounds exist and bleeding is how you die.
    bool has_vitals = false;
    for( const bodypart_id &bp : get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( bp->is_vital ) {
            has_vitals = true;
            if( get_part_hp_cur( bp ) <= 0 ) {
                body_state_.cached_dead_state = true;
                return body_state_.cached_dead_state.value();
            }
        }
    }
    if( !has_vitals ) {
        debugmsg( _( "WARNING!  %s has no vital part and is invincible." ), disp_name() );
    }
    return false;
}

void Character::set_part_hp_cur( const bodypart_id &id, int set )
{
    bool is_broken_before = get_part_hp_cur( id ) <= 0;
    Creature::set_part_hp_cur( id, set );
    bool is_broken_after = get_part_hp_cur( id ) <= 0;
    // detect unbroken->broken (possible death) as well as broken->unbroken (possible revival)
    if( is_broken_before != is_broken_after ) {
        body_state_.cached_dead_state.reset();
    }
}

void Character::mod_part_hp_cur( const bodypart_id &id, int set )
{
    bool is_broken_before = get_part_hp_cur( id ) <= 0;
    Creature::mod_part_hp_cur( id, set );
    bool is_broken_after = get_part_hp_cur( id ) <= 0;
    // detect unbroken->broken (possible death) as well as broken->unbroken (possible revival)
    if( is_broken_before != is_broken_after ) {
        body_state_.cached_dead_state.reset();
    }
}

void ccb::domains::character::expose_to_disease( Character &char_self,  const diseasetype_id &dis_type )
{
    const std::optional<int> &healt_thresh = dis_type->health_threshold;
    if( healt_thresh && healt_thresh.value() < char_self.get_lifestyle() ) {
        return;
    }
    const std::set<bodypart_str_id> &bps = dis_type->affected_bodyparts;
    if( !bps.empty() ) {
        for( const bodypart_str_id &bp : bps ) {
            char_self.add_effect( dis_type->symptoms, ccb::sim::random::range( char_self.world(),
                                  dis_type->min_duration, dis_type->max_duration ), bp.id(),
                                  false,
                                  ccb::sim::random::range( char_self.world(),  dis_type->min_intensity, dis_type->max_intensity ) );
        }
    } else {
        char_self.add_effect( dis_type->symptoms, ccb::sim::random::range( char_self.world(),
                              dis_type->min_duration, dis_type->max_duration ),
                              bodypart_str_id::NULL_ID(),
                              false,
                              ccb::sim::random::range( char_self.world(),  dis_type->min_intensity, dis_type->max_intensity ) );
    }
}

void ccb::domains::character::recalc_hp( Character &char_self )
{
    // Mutated toughness stacks with starting, by design.
    float hp_mod = 1.0f + char_self.enchantment_cache->get_value_multiply( enchant_vals::mod::MAX_HP );
    float hp_adjustment = char_self.enchantment_cache->get_value_add( enchant_vals::mod::MAX_HP );
    char_self.calc_all_parts_hp( hp_mod, hp_adjustment, char_self.get_str_base(), char_self.get_dex_base(), char_self.get_per_base(),
                       char_self.get_int_base(), char_self.get_lifestyle(), ccb::domains::character::get_fat_to_hp( char_self ) );
    char_self.body_state().cached_dead_state.reset();
}

void Character::calc_all_parts_hp( float hp_mod, float hp_adjustment, int str_max, int dex_max,
                                   int per_max, int int_max, int healthy_mod, int fat_to_max_hp )
{
    for( std::pair<const bodypart_str_id, bodypart> &part : body ) {
        int new_max = ( part.first->base_hp + str_max * part.first->hp_mods.str_mod + dex_max *
                        part.first->hp_mods.dex_mod + int_max * part.first->hp_mods.int_mod + per_max *
                        part.first->hp_mods.per_mod + part.first->hp_mods.health_mod * healthy_mod + fat_to_max_hp +
                        hp_adjustment ) * hp_mod;

        if( has_trait( trait_GLASSJAW ) && part.first == body_part_head ) {
            new_max *= 0.8;
        }

        // per-bodypart max HP modifiers from enchantments
        new_max = new_max * ( 1.0f + enchantment_cache->get_max_hp_multiply( part.first ) ) +
                  enchantment_cache->get_max_hp_add( part.first );

        new_max = std::max( 1, new_max );

        float max_hp_ratio = static_cast<float>( new_max ) /
                             static_cast<float>( part.second.get_hp_max() );

        int new_cur = std::ceil( static_cast<float>( part.second.get_hp_cur() ) * max_hp_ratio );

        part.second.set_hp_max( std::max( new_max, 1 ) );
        part.second.set_hp_cur( std::max( std::min( new_cur, new_max ), 0 ) );
    }
}

void Character::conduct_blood_analysis()
{
    std::vector<std::string> effect_descriptions;
    std::vector<nc_color> colors;

    for( auto &elem : *effects ) {
        if( elem.first->get_blood_analysis_description().empty() ) {
            continue;
        }
        effect_descriptions.emplace_back( elem.first->get_blood_analysis_description() );
        colors.emplace_back( elem.first->get_rating() == m_good ? c_green : c_red );
    }

    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->primary_avatar() == nullptr || this != &wr->u() ) {
        // A controlled body reports to its owner without opening a modal on
        // the host. The player's message log keeps the full result readable.
        add_msg_if_player( m_info, _( "Blood Test Results" ) );
        if( effect_descriptions.empty() ) {
            add_msg_if_player( m_info, _( "No effects." ) );
        }
        for( size_t i = 0; i < effect_descriptions.size(); ++i ) {
            add_msg_if_player( colors[i] == c_green ? m_good : m_bad, effect_descriptions[i] );
        }
        return;
    }

    std::vector<ccb::sim::prompts::ColorAttrView> color_views;
    color_views.reserve( colors.size() );
    for( const nc_color &c : colors ) {
        color_views.push_back( { c.to_color_pair_index(), c.is_bold(), c.is_blink() } );
    }
    ccb::sim::prompts::show_blood_test_results( effect_descriptions, color_views );
}

int ccb::domains::character::get_standard_stamina_cost( const Character &char_self,  const item *thrown_item )
{
    // Previously calculated as 2_gram * std::max( 1, get_str() )
    // using 16_gram normalizes it to 8 str. Same effort expenditure
    // for each strike, regardless of weight. This is compensated
    // for by the additional move cost as weapon weight increases
    //If the item is thrown, override with the thrown item instead.

    item current_weapon = char_self.used_weapon() ? *char_self.used_weapon() : null_item_reference();

    const int weight_cost = ( thrown_item == nullptr ) ? current_weapon.weight() /
                            16_gram : thrown_item->weight() / 16_gram;
    return ( weight_cost + 50 ) * -1 * ccb::domains::character::get_modifier( char_self,  character_modifier_melee_stamina_cost_mod );
}

// Actual player death is mostly handled in game::is_game_over
void Character::die( map *here, Creature *nkiller )
{
    ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() :
                                       ( here != nullptr ? ccb::sim::map_world( *here ) : nullptr );
    if( wr != nullptr ) {
        ccb::domains::game::set_critter_died( *wr );
    }
    set_all_parts_hp_cur( 0 );
    set_killer( nkiller );
    ccb::domains::character::set_time_died( *this,  calendar::now( world() ) );

    if( has_effect( effect_heavysnare ) ) {
        inventory_.inv->add_item( item( itype_rope_6, calendar::turn_zero ) );
        inventory_.inv->add_item( item( itype_snare_trigger, calendar::turn_zero ) );
    }
    if( has_effect( effect_beartrap ) ) {
        inventory_.inv->add_item( item( itype_beartrap, calendar::turn_zero ) );
    }
    const safe_reference<Creature> self_ref = get_safe_reference();
    const bool has_killer = nkiller != nullptr;
    safe_reference<Creature> killer_ref;
    if( has_killer ) {
        killer_ref = nkiller->get_safe_reference();
    }
    if( wr != nullptr && wr->missions() != nullptr ) {
        wr->missions()->on_creature_death( *this );
    }
    if( !self_ref ) {
        return;
    }
    const Creature *live_killer = has_killer ? killer_ref.get() : nullptr;

    ccb::sim::scripting::active_domain_script_port( wr ).dispatch_native_hook(
    "on_character_death", {
        { "character", static_cast<const Character *>( this ) },
        { "killer", live_killer }
    } );
}



std::pair<int, int> Character::climate_control_strength() const
{
    // In warmth points
    const int DEFAULT_STRENGTH = 50;

    int power_heat = enchantment_cache->get_value_add( enchant_vals::mod::CLIMATE_CONTROL_HEAT );
    int power_chill = enchantment_cache->get_value_add( enchant_vals::mod::CLIMATE_CONTROL_CHILL );

    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( has_trait( trait_M_SKIN3 ) &&
        here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, pos_bub() ) &&
        in_sleep_state() ) {
        power_heat += DEFAULT_STRENGTH;
        power_chill += DEFAULT_STRENGTH;
    }

    bool regulated_area = false;
    const time_point now = calendar::now( world() );
    if( now >= body_state_.next_climate_control_check ) {
        // save CPU and simulate acclimation.
        body_state_.next_climate_control_check = now + 20_turns;
        if( const optional_vpart_position vp = here.veh_at( pos_bub() ) ) {
            // TODO: (?) Force player to scrounge together an AC unit
            regulated_area = (
                                 (
                                     vp->is_inside() && // Already checks for opened doors
                                     vp->vehicle().engine_on &&
                                     ccb::domains::vehicles::fuel::has_engine_type_not( vp->vehicle(),  fuel_type_muscle, true ) &&
                                     ccb::domains::vehicles::fuel::has_engine_type_not( vp->vehicle(),  fuel_type_animal, true )
                                 ) ||
                                 // Also check for a working alternator. Muscle or animal could be powering it.
                                 (
                                     vp->is_inside() &&
                                     ccb::domains::vehicles::power_grid::total_alternator_epower( vp->vehicle(),  here ) > 0_W
                                 )
                             );
        }
        // TODO: AC check for when building power is implemented
        body_state_.last_climate_control_ret = regulated_area;
        if( !regulated_area ) {
            // Takes longer to cool down / warm up with AC, than it does to step outside and feel cruddy.
            body_state_.next_climate_control_check += 40_turns;
        }
    } else {
        regulated_area = body_state_.last_climate_control_ret;
    }

    if( regulated_area ) {
        power_heat += DEFAULT_STRENGTH;
        power_chill += DEFAULT_STRENGTH;
    }

    return { power_heat, power_chill };
}

std::map<bodypart_id, int> ccb::domains::character::get_wind_resistance( const Character &char_self )
{
    std::map<bodypart_id, int> ret = char_self.inventory_state().worn.wind_resistance( char_self );
    const bool in_shell = char_self.has_active_mutation( trait_SHELL2 ) ||
                          char_self.has_active_mutation( trait_SHELL3 );
    // Your shell provides complete wind protection if you're inside it
    if( in_shell ) {
        for( std::pair<const bodypart_id, int> &this_bp : ret ) {
            this_bp.second = 100;
        }
    }
    return ret;
}



units::temperature ccb::domains::character::temp_corrected_by_climate_control( const Character & /*char_self*/, units::temperature temperature,
        int heat_strength, int chill_strength )
{
    const units::temperature_delta base_variation = BODYTEMP_NORM - 27_C;
    const units::temperature_delta variation_heat = base_variation * ( heat_strength / 100.0f );
    const units::temperature_delta variation_chill = -base_variation * ( chill_strength / 100.0f );

    if( temperature > BODYTEMP_NORM ) {
        return std::max( BODYTEMP_NORM, temperature + variation_chill );
    } else {
        return std::min( BODYTEMP_NORM, temperature + variation_heat );
    }
}
