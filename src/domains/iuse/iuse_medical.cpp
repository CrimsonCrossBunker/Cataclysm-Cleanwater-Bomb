#include "domains/vehicles/radio_car_control.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_heating.h"

#include "domains/items/item_activation.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/tool_activity_target.h"

#include "domains/systems/clone_ptr.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "activities/hacksaw_activity.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/line.h"
#include "sim/behaviors/behavior_primitives.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/combat/teleport.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"

static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_antibiotic( "antibiotic" );
static const efftype_id effect_antibiotic_visible( "antibiotic_visible" );
static const efftype_id effect_antifungal( "antifungal" );
static const efftype_id effect_asthma( "asthma" );
static const efftype_id effect_blood_spiders( "blood_spiders" );
static const efftype_id effect_bloodworms( "bloodworms" );
static const efftype_id effect_boomered( "boomered" );
static const efftype_id effect_brainworms( "brainworms" );
static const efftype_id effect_conjunctivitis( "conjunctivitis" );
static const efftype_id effect_dermatik( "dermatik" );
static const efftype_id effect_flushot( "flushot" );
static const efftype_id effect_foodpoison( "foodpoison" );
static const efftype_id effect_fungus( "fungus" );
static const efftype_id effect_high( "high" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_jetinjector( "jetinjector" );
static const efftype_id effect_paincysts( "paincysts" );
static const efftype_id effect_poison( "poison" );
static const efftype_id effect_shakes( "shakes" );
static const efftype_id effect_smoke_lungs( "smoke_lungs" );
static const efftype_id effect_spores( "spores" );
static const efftype_id effect_stimpack( "stimpack" );
static const efftype_id effect_strong_antibiotic( "strong_antibiotic" );
static const efftype_id effect_strong_antibiotic_visible( "strong_antibiotic_visible" );
static const efftype_id effect_tapeworm( "tapeworm" );
static const efftype_id effect_teargas( "teargas" );
static const efftype_id effect_tetanus( "tetanus" );
static const efftype_id effect_took_antiasthmatic( "took_antiasthmatic" );
static const efftype_id effect_took_anticonvulsant_visible( "took_anticonvulsant_visible" );
static const efftype_id effect_took_flumed( "took_flumed" );
static const efftype_id effect_valium( "valium" );
static const efftype_id effect_weak_antibiotic( "weak_antibiotic" );
static const efftype_id effect_weak_antibiotic_visible( "weak_antibiotic_visible" );
static const itype_id itype_blood( "blood" );
static const itype_id itype_blood_acid( "blood_acid" );
static const itype_id itype_syringe( "syringe" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const mtype_id mon_spore( "mon_spore" );
static const species_id species_FUNGUS( "FUNGUS" );
static const trait_id trait_ACIDBLOOD( "ACIDBLOOD" );
static const trait_id trait_DHAMPIR_TRAIT( "DHAMPIR_TRAIT" );
static const trait_id trait_EATDEAD( "EATDEAD" );
static const trait_id trait_EATPOISON( "EATPOISON" );
static const trait_id trait_LIGHTWEIGHT( "LIGHTWEIGHT" );
static const trait_id trait_TOLERANCE( "TOLERANCE" );
static const trait_id trait_VAMPIRE( "VAMPIRE" );
static const vitamin_id vitamin_blood( "blood" );
static const vitamin_id vitamin_human_blood_vitamin( "human_blood_vitamin" );
static const vitamin_id vitamin_redcells( "redcells" );


std::optional<int> iuse::antibiotic( Character *p, item *, const tripoint_bub_ms & )
{
    p->add_msg_player_or_npc( m_neutral,
                              _( "You take some antibiotics." ),
                              _( "<npcname> takes some antibiotics." ) );
    if( p->has_effect( effect_tetanus ) ) {
        if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  3 ) ) {
            p->remove_effect( effect_tetanus );
            p->add_msg_if_player( m_good, _( "The muscle spasms start to go away." ) );
        } else {
            p->add_msg_if_player( m_warning, _( "The medication does nothing to help the spasms." ) );
        }
    }
    if( p->has_effect( effect_infected ) && !p->has_effect( effect_antibiotic ) ) {
        p->add_msg_if_player( m_good,
                              _( "Maybe this is just the placebo effect, but you feel a little better as the dose settles in." ) );
    }
    p->add_effect( effect_antibiotic, 12_hours );
    p->add_effect( effect_antibiotic_visible,
                   ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  9_hours, 15_hours ) );
    return 1;
}

std::optional<int> iuse::eyedrops( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }
    ccb::sim::behaviors::ConsumableUseInput in;
    in.blocked_underwater = false;
    in.has_sufficient_charges = ccb::domains::items::ammo_sufficient( *( it ), p );
    in.move_cost = to_moves<int>( 10_seconds );
    const ccb::sim::behaviors::ConsumableUsePlan plan =
        ccb::sim::behaviors::evaluate_consumable_plan( in );
    if( !plan.allowed ) {
        p->add_msg_if_player( _( "You're out of %s." ), it->tname() );
        return std::nullopt;
    }
    p->add_msg_if_player( _( "You use your %s." ), it->tname() );
    p->mod_moves( -plan.move_cost );
    if( p->has_effect( effect_boomered ) ) {
        p->remove_effect( effect_boomered );
        p->add_msg_if_player( m_good, _( "You wash the slime from your eyes." ) );
    }
    if( p->has_effect( effect_conjunctivitis, bodypart_id( "eyes" ) ) ) {
        effect &eff = p->get_effect( effect_conjunctivitis, bodypart_id( "eyes" ) );
        if( eff.get_duration() > 1_days ) {
            p->add_msg_if_player( m_good, _( "You wash some of the chemical irritant from your eyes." ) );
            eff.set_duration( 1_days );
        }
    }
    return 1;
}

std::optional<int> iuse::fungicide( Character *p, item *, const tripoint_bub_ms & )
{
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }

    const bool has_fungus = p->has_effect( effect_fungus );
    const bool has_spores = p->has_effect( effect_spores );

    ccb::sim::behaviors::ConsumableUseInput in;
    in.blocked_underwater = false;
    in.target_has_primary_condition = has_fungus || has_spores;
    in.require_condition_when_non_interactive = true;
    in.is_interactive_actor = ( p->world() != nullptr &&
                                p->world()->controls() != nullptr ? p->world()->controls()->controlled(
                                    *p ) : p->has_native_player_control() );
    if( !ccb::sim::behaviors::evaluate_consumable_plan( in ).allowed ) {
        return std::nullopt;
    }

    p->add_msg_player_or_npc( _( "You use your fungicide." ), _( "<npcname> uses some fungicide." ) );
    if( has_fungus && ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  3 ) ) {
        // this is not a medicine, the effect is shorter
        p->add_effect( effect_antifungal, 1_hours );
        if( p->has_effect( effect_fungus ) ) {
            p->add_msg_if_player( m_warning,
                                  _( "You feel a burning sensation slowly radiating throughout your skin." ) );
        }
    }
    if( p == nullptr ) {
        return std::nullopt;
    }
    ccb::sim::WorldRuntime *const world = p->world();
    if( world == nullptr || world->creatures() == nullptr || world->active_map_context() == nullptr ) {
        throw std::logic_error( "iuse::fungicide requires bound WorldRuntime context" );
    }
    creature_tracker &creatures = *world->creatures();
    if( has_spores && ccb::sim::random::chance( world, 2 ) ) {
        if( !p->has_effect( effect_fungus ) ) {
            p->add_msg_if_player( m_warning, _( "Your skin grows warm for a moment." ) );
        }
        p->remove_effect( effect_spores );
        int spore_count = ccb::sim::random::range( world, 1, 6 );
        map &here = world->current_map();
        for( const tripoint_bub_ms &dest : here.points_in_radius( p->pos_bub(), 1 ) ) {
            if( spore_count == 0 ) {
                break;
            }
            if( dest == p->pos_bub() ) {
                continue;
            }
            if( here.passable( dest ) &&
                ccb::sim::random::ratio( world, spore_count, 8 ) ) {
                if( monster *const mon_ptr = creatures.creature_at<monster>( dest ) ) {
                    monster &critter = *mon_ptr;
                    if( !critter.type->in_species( species_FUNGUS ) ) {
                        add_msg_if_player_sees( p->world(), dest, m_warning,
                                                _( "The %s is covered in tiny spores!" ),
                                                critter.name() );
                    }
                    if( !critter.make_fungus() ) {
                        critter.die( &here, p ); // counts as kill by player
                    }
                } else {
                    ccb::domains::game::place_critter_at( *world, mon_spore, dest );
                }
                spore_count--;
            }
        }
    }
    return 1;
}

std::optional<int> iuse::antifungal( Character *p, item *, const tripoint_bub_ms & )
{
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }
    p->add_effect( effect_antifungal, 4_hours );
    if( p->has_effect( effect_fungus ) ) {
        p->add_msg_if_player( m_warning,
                              _( "You feel a burning sensation slowly radiating throughout your skin." ) );
    }
    if( p->has_effect( effect_spores ) ) {
        if( !p->has_effect( effect_fungus ) ) {
            p->add_msg_if_player( m_warning, _( "Your skin grows warm for a moment." ) );
        }
    }
    return 1;
}

std::optional<int> iuse::antiparasitic( Character *p, item *, const tripoint_bub_ms & )
{
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }
    p->add_msg_if_player( _( "You take some antiparasitic medication." ) );
    if( p->has_effect( effect_dermatik ) ) {
        p->remove_effect( effect_dermatik );
        p->add_msg_if_player( m_good, _( "The itching sensation under your skin fades away." ) );
    }
    if( p->has_effect( effect_tapeworm ) ) {
        p->remove_effect( effect_tapeworm );
        p->metabolism().guts.mod_nutr( -1 ); // You just digested the tapeworm.
        if( p->has_flag( json_flag_PAIN_IMMUNE ) ) {
            p->add_msg_if_player( m_good, _( "Your bowels clench as something inside them dies." ) );
        } else {
            p->add_msg_if_player( m_mixed, _( "Your bowels spasm painfully as something inside them dies." ) );
            p->mod_pain( ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  8, 24 ) );
        }
    }
    if( p->has_effect( effect_bloodworms ) ) {
        p->remove_effect( effect_bloodworms );
        p->add_msg_if_player( _( "Your skin prickles and your veins itch for a few moments." ) );
    }
    if( p->has_effect( effect_blood_spiders ) ) {
        p->remove_effect( effect_blood_spiders );
        p->add_msg_if_player( _( "Your veins relax in a soothing wave through your body." ) );
    }
    if( p->has_effect( effect_brainworms ) ) {
        p->remove_effect( effect_brainworms );
        if( p->has_flag( json_flag_PAIN_IMMUNE ) ) {
            p->add_msg_if_player( m_good, _( "The pressure inside your head feels better already." ) );
        } else {
            p->add_msg_if_player( m_mixed,
                                  _( "Your head pounds like a sore tooth as something inside of it dies." ) );
            p->mod_pain( ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  8, 24 ) );
        }
    }
    if( p->has_effect( effect_paincysts ) ) {
        p->remove_effect( effect_paincysts );
        if( p->has_flag( json_flag_PAIN_IMMUNE ) ) {
            p->add_msg_if_player( m_good, _( "The stiffness in your joints goes away." ) );
        } else {
            p->add_msg_if_player( m_good, _( "The pain in your joints goes away." ) );
        }
    }
    return 1;
}

std::optional<int> iuse::anticonvulsant( Character *p, item *, const tripoint_bub_ms & )
{
    p->add_msg_if_player( _( "You take some anticonvulsant medication." ) );
    /** @EFFECT_STR reduces duration of anticonvulsant medication */
    time_duration duration = 8_hours - p->get_str() * ccb::sim::random::range( (
                                 p != nullptr ? p->world() : nullptr ),  0_turns, 10_minutes );
    if( p->has_trait( trait_TOLERANCE ) ) {
        duration -= 1_hours;
    }
    if( p->has_trait( trait_LIGHTWEIGHT ) ) {
        duration += 2_hours;
    }
    p->add_effect( effect_valium, duration );
    p->add_effect( effect_took_anticonvulsant_visible, duration );
    p->add_effect( effect_high, duration );
    if( p->has_effect( effect_shakes ) ) {
        p->remove_effect( effect_shakes );
        p->add_msg_if_player( m_good, _( "You stop shaking." ) );
    }
    return 1;
}

std::optional<int> iuse::flu_vaccine( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "You try to inject the vaccine, but the %s injector is stuck." ),
                              it->tname() );
        return std::nullopt;
    }

    p->add_msg_if_player( _( "You inject the vaccine." ) );
    time_point expiration_date = ccb::domains::items::birthday( *( it ) ) + 24_weeks;
    time_duration remaining_time = expiration_date - calendar::now( p->world() );
    // FIXME Removing feedback and visible status would be more realistic
    if( remaining_time > 0_turns ) {
        p->add_msg_if_player( m_good, _( "You no longer need to fear the flu, at least for some time." ) );
        p->add_effect( effect_flushot, remaining_time, false );
    } else {
        p->add_msg_if_player( m_bad,
                              _( "You notice the date on the packaging is pretty old.  It may no longer be effective." ) );
    }
    p->mod_pain( 3 );
    item syringe( itype_syringe, ccb::domains::items::birthday( *(it) ) );
    p->i_add_or_drop( syringe );
    return 1;
}

std::optional<int> iuse::poison( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p->has_trait( trait_EATDEAD ) ) {
        return 1;
    }

    // NPCs have a magical sense of what is inedible
    // Players can abuse the crafting menu instead...
    if( !it->has_flag( flag_HIDDEN_POISON ) ) {
        if( !( p != nullptr && p->world() != nullptr && p == &p->world()->player() ) ) {
            return std::nullopt;
        }
        const std::string prompt_msg = _( "Are you sure you want to eat this?  It looks poisonous…" );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            p->world(),
            ccb::protocol::ChoiceSpec::confirm( "iuse::poison", prompt_msg ) );
        if( !ans || ans->cancelled || !ans->confirmed ) {
            return std::nullopt;
        }
    }
    /** @EFFECT_STR increases EATPOISON trait effectiveness (50-90%) */
    if( p->has_trait( trait_EATPOISON ) &&
        ( !ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  p->get_str() / 2 ) ) ) {
        return 1;
    }
    p->add_effect( effect_poison, 1_hours );
    p->add_effect( effect_foodpoison, 3_hours );
    return 1;
}

std::optional<int> iuse::flumed( Character *p, item *it, const tripoint_bub_ms & )
{
    p->add_effect( effect_took_flumed, 10_hours );
    p->add_msg_if_player( _( "You take some %s." ), it->tname() );
    return 1;
}

std::optional<int> iuse::flusleep( Character *p, item *it, const tripoint_bub_ms & )
{
    p->add_effect( effect_took_flumed, 12_hours );
    p->mod_sleepiness( 30 );
    p->add_msg_if_player( _( "You take some %s." ), it->tname() );
    p->add_msg_if_player( m_warning, _( "You feel very sleepy…" ) );
    return 1;
}

std::optional<int> iuse::inhaler( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_player_or_npc( m_bad, _( "You try to take a puff from your %s, but nothing happens." ),
                                  _( "<npcname> tries to take a a puff from their %s, but nothing happens." ), it->tname(),
                                  it->tname() );
        return std::nullopt;
    }

    p->add_msg_player_or_npc( m_neutral, _( "You take a puff from your inhaler." ),
                              _( "<npcname> takes a puff from their inhaler." ) );
    if( !p->remove_effect( effect_asthma ) ) {
        p->mod_sleepiness( -3 ); // if we don't have asthma can be used as stimulant
        if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),
                                      20 ) ) {   // with a small but significant risk of adverse reaction
            p->add_effect( effect_shakes, ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),
                           2_minutes, 5_minutes ) );
        }
    }
    p->add_effect( effect_took_antiasthmatic,
                   ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  6_hours, 12_hours ) );
    p->remove_effect( effect_smoke_lungs );
    return 1;
}

std::optional<int> iuse::oxygen_bottle( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_bad,
                                  _( "You try to take a deep breath from your %s, but something blocks the flow." ),
                                  it->tname() );
        return std::nullopt;
    }

    p->mod_moves( -to_moves<int>( 10_seconds ) );
    p->add_msg_player_or_npc( m_neutral, string_format( _( "You breathe deeply from the %s." ),
            it->tname() ),
                              string_format( _( "<npcname> breathes from the %s." ),
                                      it->tname() ) );
    if( p->has_effect( effect_smoke_lungs ) ) {
        p->remove_effect( effect_smoke_lungs );
    } else if( p->has_effect( effect_teargas ) ) {
        p->remove_effect( effect_teargas );
    } else if( p->has_effect( effect_asthma ) ) {
        p->remove_effect( effect_asthma );
    } else if( p->get_stim() < 16 ) {
        p->mod_stim( 8 );
        p->mod_painkiller( 2 );
    }
    p->mod_painkiller( 2 );
    return 1;
}

std::optional<int> iuse::blood_draw( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !( p != nullptr && p->world() != nullptr && p == &p->world()->player() ) ) {
        return std::nullopt;    // No NPCs for now!
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( !it->empty() ) {
        p->add_msg_if_player( m_info, _( "That %s is full!" ), it->tname() );
        return std::nullopt;
    }

    item blood( itype_blood, calendar::now( p->world() ) );
    bool drew_blood = false;
    bool acid_blood = false;
    bool vampire = false;
    units::temperature blood_temp = units::from_kelvin( -1.0f ); //kelvins
    const std::string draw_prompt = _( "Draw your own blood?" );
    const ccb::protocol::ChoiceAnswer *const draw_ans = ccb::sim::ChoiceSession::query_active(
        p->world(),
        ccb::protocol::ChoiceSpec::confirm( "iuse::vacutainer_draw_blood", draw_prompt ) );
    if( draw_ans && !draw_ans->cancelled && draw_ans->confirmed ) {
        p->add_msg_if_player( m_info, _( "You drew your own blood…" ) );
        drew_blood = true;
        blood_temp = units::from_celsius( 37 );
        if( p->has_trait( trait_ACIDBLOOD ) ) {
            acid_blood = true;
        }
        if( p->has_trait( trait_VAMPIRE ) || p->has_trait( trait_DHAMPIR_TRAIT ) ) {
            vampire = true;
        }
        // From wikipedia,
        // "To compare, this (volume of blood loss that causes death) is five to eight times
        // as much blood as people usually give in a blood donation.[2]"
        // This is half a TU, hence I'm setting it to 1/10th of a lethal exsanguination.
        p->vitamin_mod( vitamin_redcells, vitamin_redcells->min() / 10 );
        p->vitamin_mod( vitamin_blood, vitamin_blood->min() / 10 );
        p->mod_pain( 3 );
    }

    if( acid_blood ) {
        item acid( itype_blood_acid, calendar::now( p->world() ) );
        ccb::domains::items::set_item_temperature( acid,  blood_temp );
        it->put_in( acid, pocket_type::CONTAINER );
        if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  3 ) ) {
            if( ccb::domains::items::inc_damage( *(it) ) ) {
                p->add_msg_if_player( m_info, _( "…but acidic blood melts the %s, destroying it!" ),
                                      it->tname() );
                p->i_rem( it );
                return 0;
            }
            p->add_msg_if_player( m_info, _( "…but acidic blood damages the %s!" ), it->tname() );
        }
        return 1;
    }

    if( vampire ) {
        p->vitamin_mod( vitamin_human_blood_vitamin, -500 );
    }

    if( !drew_blood ) {
        return std::nullopt;
    }

    ccb::domains::items::set_item_temperature( blood,  blood_temp );
    it->put_in( blood, pocket_type::CONTAINER );
    p->mod_moves( -to_moves<int>( 5_seconds ) );
    return 1;
}

std::optional<int> iuse::adrenaline_injector( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !( p->world() != nullptr &&
           p->world()->controls() != nullptr ? p->world()->controls()->controlled(
               *p ) : p->has_native_player_control() ) && p->get_effect_dur( effect_adrenaline ) >= 30_minutes ) {
        return std::nullopt;
    }

    p->mod_moves( -to_moves<int>( 1_seconds ) );
    p->add_msg_player_or_npc( _( "You inject yourself with adrenaline." ),
                              _( "<npcname> injects themselves with adrenaline." ) );

    item syringe( itype_syringe, ccb::domains::items::birthday( *(it) ) );
    p->i_add( syringe );
    if( p->has_effect( effect_adrenaline ) ) {
        p->add_msg_if_player( m_bad, _( "Your heart spasms!" ) );
        // Note: not the mod, the health
        p->mod_livestyle( -20 );
    }

    p->add_effect( effect_adrenaline, 20_minutes );

    return 1;
}

std::optional<int> iuse::jet_injector( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        p->add_msg_if_player( m_info, _( "The jet injector is empty." ) );
        return std::nullopt;

    } else if( !ccb::domains::items::activation_success( *( it ),
               ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "You try to inject yourself with the %s, but nothing happens." ),
                              it->tname() );
        return std::nullopt;

    } else {
        p->add_msg_if_player( _( "You inject yourself with the jet injector." ) );
        // Intensity is 2 here because intensity = 1 is the comedown
        p->add_effect( effect_jetinjector, 20_minutes, false, 2 );
        p->mod_painkiller( 20 );
        p->mod_stim( 10 );
        p->healall( 20 );
    }

    if( p->has_effect( effect_jetinjector ) ) {
        if( p->get_effect_dur( effect_jetinjector ) > 20_minutes ) {
            p->add_msg_if_player( m_warning, _( "Your heart is beating alarmingly fast!" ) );
        }
    }
    return 1;
}

std::optional<int> iuse::stimpack( Character *p, item *it, const tripoint_bub_ms & )
{
    if( ccb::domains::character::get_item_position( *(p),  it ) >= -1 ) {
        p->add_msg_if_player( m_info,
                              _( "You must wear the stimulant delivery system before you can activate it." ) );
        return std::nullopt;
    }

    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        p->add_msg_if_player( m_info, _( "The stimulant delivery system is empty." ) );
        return std::nullopt;

    } else if( !ccb::domains::items::activation_success( *( it ),
               ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad,
                              _( "You try to inject yourself with the %s, but nothing happens." ), it->tname() );
        return std::nullopt;

    } else {
        p->add_msg_if_player( _( "You inject yourself with the stimulants." ) );
        // Intensity is 2 here because intensity = 1 is the comedown
        p->add_effect( effect_stimpack, 25_minutes, false, 2 );
        p->mod_painkiller( 2 );
        p->mod_stim( 20 );
        p->mod_sleepiness( -100 );
        p->set_stamina( p->get_stamina_max() );
    }
    return 1;
}

std::optional<int> iuse::radglove( Character *p, item *it, const tripoint_bub_ms & )
{
    if( ccb::domains::character::get_item_position( *(p),  it ) >= -1 ) {
        p->add_msg_if_player( m_info,
                              _( "You must wear the radiation biomonitor before you can activate it." ) );
        return std::nullopt;
    } else if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        p->add_msg_if_player( m_info, _( "The radiation biomonitor needs batteries to function." ) );
        return std::nullopt;
    } else {
        if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
            p->add_msg_if_player( m_bad, _( "You try to activate your %s, but it won't provide any readings." ),
                                  it->tname() );
            return std::nullopt;
        }

        p->add_msg_if_player( _( "You activate your radiation biomonitor." ) );
        if( p->get_rad() >= 1 ) {
            p->add_msg_if_player( m_warning, _( "You are currently irradiated." ) );
            p->add_msg_player_or_say( m_info,
                                      _( "Your radiation level: %d mSv." ),
                                      _( "It says here that my radiation level is %d mSv." ),
                                      p->get_rad() );
        } else {
            p->add_msg_player_or_say( m_info,
                                      _( "You aren't currently irradiated." ),
                                      _( "It says I'm not irradiated." ) );
        }
        p->add_msg_if_player( _( "Have a nice day!" ) );
    }

    return 1;
}

std::optional<int> iuse::weak_antibiotic( Character *p, item *it, const tripoint_bub_ms & )
{
    p->add_msg_if_player( _( "You take some %s." ), it->tname() );
    if( p->has_effect( effect_infected ) && !p->has_effect( effect_weak_antibiotic ) ) {
        p->add_msg_if_player( m_good, _( "The throbbing of the infection diminishes.  Slightly." ) );
    }
    p->add_effect( effect_weak_antibiotic, 12_hours );
    p->add_effect( effect_weak_antibiotic_visible,
                   ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  9_hours, 15_hours ) );
    return 1;
}

std::optional<int> iuse::strong_antibiotic( Character *p, item *it, const tripoint_bub_ms & )
{
    p->add_msg_if_player( _( "You take some %s." ), it->tname() );
    if( p->has_effect( effect_infected ) && !p->has_effect( effect_strong_antibiotic ) ) {
        p->add_msg_if_player( m_good, _( "You feel much better - almost entirely." ) );
    }
    p->add_effect( effect_strong_antibiotic, 12_hours );
    p->add_effect( effect_strong_antibiotic_visible,
                   ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  9_hours, 15_hours ) );
    return 1;
}

