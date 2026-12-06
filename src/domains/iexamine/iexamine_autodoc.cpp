#include "domains/systems/cata_scope_helpers.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/iexamine/autodoc_fsm.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "sim/prompts/iexamine_prompt_port.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "sim/behaviors/behavior_primitives.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"

static const activity_id ACT_OPERATION( "ACT_OPERATION" );
static const bionic_id bio_painkiller( "bio_painkiller" );
static const efftype_id effect_antibiotic( "antibiotic" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_disinfected( "disinfected" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_mending( "mending" );
static const efftype_id effect_pblue( "pblue" );
static const efftype_id effect_strong_antibiotic( "strong_antibiotic" );
static const efftype_id effect_strong_antibiotic_visible( "strong_antibiotic_visible" );
static const efftype_id effect_tetanus( "tetanus" );
static const efftype_id effect_weak_antibiotic( "weak_antibiotic" );
static const itype_id itype_arm_splint( "arm_splint" );
static const itype_id itype_bot_broken_cyborg( "bot_broken_cyborg" );
static const itype_id itype_corpse( "corpse" );
static const itype_id itype_leg_splint( "leg_splint" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const quality_id qual_ANESTHESIA( "ANESTHESIA" );
static const requirement_id requirement_data_anesthetic( "anesthetic" );

using ccb::internal::iexamine_split::best_installer;
using ccb::internal::iexamine_split::cyborg_on_couch;
using ccb::internal::iexamine_split::operator_present;
using ccb::internal::iexamine_split::player_on_couch;

namespace
{

void populate_autodoc_patient_context( map &here, Character &you, const tripoint_bub_ms &examp,
                                       Character &patient, Character &Operator,
                                       const Character &null_player,
                                       ccb::domains::iexamine::autodoc_context &ctx,
                                       std::vector<item> &arm_splints,
                                       std::vector<item> &leg_splints,
                                       std::vector<bionic_id> &bio_list,
                                       std::vector<const bionic *> &bionics )
{
    ctx.patient_busy = patient.mind().activity.id() == ACT_OPERATION;
    if( ctx.patient_busy ) {
        ctx.busy_remaining = to_string( here.world(),
                                        time_duration::from_moves( patient.mind().activity.moves_left ) );
        return;
    }
    ctx.unsafe_usage = &Operator == &null_player || ( &Operator == &you && &patient == &you );
    for( const item &supplies : here.i_at( examp ) ) {
        if( supplies.typeId() == itype_arm_splint ) {
            arm_splints.push_back( supplies );
        }
        if( supplies.typeId() == itype_leg_splint ) {
            leg_splints.push_back( supplies );
        }
    }
    ctx.arm_splint_count = static_cast<int>( arm_splints.size() );
    ctx.leg_splint_count = static_cast<int>( leg_splints.size() );
    ctx.patient_is_avatar = patient.world() != nullptr && &patient == &patient.world()->player();
    ctx.patient_disp_name = patient.disp_name();
    for( const bionic &bio : *patient.body_state().my_bionics ) {
        if( item::type_is_defined( bio.info().itype() ) ) {
            bio_list.emplace_back( bio.id );
            bionics.push_back( &bio );
            ctx.patient_bionics.push_back( { bio.id.str(), bio.info().name.translated() } );
        }
    }
}

ccb::domains::iexamine::autodoc_step_result run_autodoc_fsm_prompts(
    const ccb::domains::iexamine::autodoc_context &ctx )
{
    ccb::domains::iexamine::autodoc_state fsm_state;
    ccb::domains::iexamine::autodoc_step_result step =
        ccb::domains::iexamine::step_autodoc( fsm_state, ctx );
    while( step.kind == ccb::domains::iexamine::autodoc_step_kind::choose_menu ||
           step.kind == ccb::domains::iexamine::autodoc_step_kind::choose_label ) {
        std::optional<int> chosen;
        if( step.kind == ccb::domains::iexamine::autodoc_step_kind::choose_menu ) {
            ccb::sim::prompts::PromptMenuConfig cfg;
            cfg.text = step.text;
            std::vector<ccb::sim::prompts::PromptMenuOption> opts;
            opts.reserve( step.options.size() );
            for( const auto &opt : step.options ) {
                opts.emplace_back( opt.retval, opt.id, opt.label, opt.enabled, opt.hotkey );
            }
            const int ret = ccb::sim::prompts::choose_iexamine_menu(
                                step.source_id.c_str(), cfg, opts );
            if( ret != ccb::sim::prompts::PROMPT_CANCEL ) {
                chosen = ret;
            }
        } else {
            std::vector<std::string> labels;
            std::vector<std::string> ids;
            labels.reserve( step.options.size() );
            ids.reserve( step.options.size() );
            for( const auto &opt : step.options ) {
                labels.push_back( opt.label );
                ids.push_back( opt.id );
            }
            const int ret = ccb::sim::prompts::choose_iexamine_label(
                                step.source_id.c_str(), step.text, labels, ids );
            if( ret != ccb::sim::prompts::PROMPT_CANCEL ) {
                chosen = ret;
            }
        }
        step = ccb::domains::iexamine::step_autodoc( fsm_state, ctx, chosen );
    }
    return step;
}

void autodoc_execute_install_cbm( Character &you, Character &patient, Character &null_player,
                                  const bool needs_anesthesia )
{
    item_location bionic;
    ccb::sim::prompts::inv_install_bionic_into( you, you, patient, false, bionic );
    if( !bionic ) {
        return;
    }

    const itype *itemtype = bionic.get_item()->type;
    Character &installer = best_installer( you, null_player, itemtype->bionic->difficulty );
    if( &installer == &null_player ) {
        return;
    }

    std::vector<item_comp> progs;
    bool has_install_program = false;
    std::vector<const item *> install_programs = you.crafting_inventory().items_with( [itemtype](
            const item & it ) -> bool { return it.typeId() == itemtype->bionic->installation_data; } );
    if( !install_programs.empty() ) {
        has_install_program = true;
        progs.emplace_back( install_programs[0]->typeId(), 1 );
    }

    ccb::sim::behaviors::AnesthesiaPlanInput anesth_in;
    anesth_in.is_bionic_surgery = true;
    anesth_in.pain_immune = !needs_anesthesia;
    anesth_in.bionic_difficulty = itemtype->bionic->difficulty;
    anesth_in.patient_weight_kg = units::to_kilogram( ccb::domains::character::bodyweight( patient ) );
    const ccb::sim::behaviors::AnesthesiaPlan anesth_plan =
        ccb::sim::behaviors::evaluate_anesthesia_plan( anesth_in );
    const requirement_data req_anesth = *requirement_data_anesthetic * anesth_plan.install_req_multiplier;

    if( ccb::domains::character::can_install_bionics( patient, ( *itemtype ), installer, true,
            has_install_program ? 10 : -1 ) ) {
        const time_duration duration = time_duration::from_minutes( anesth_plan.duration_minutes );
        ccb::domains::character::introduce_into_anesthesia( patient, duration, installer,
                needs_anesthesia );
        std::optional<item> source_item = *bionic.get_item();
        bionic.remove_item();
        if( needs_anesthesia ) {
            for( const auto &e : req_anesth.get_components() ) {
                you.consume_items( e, 1, is_crafting_component );
            }
            for( const auto &e : req_anesth.get_tools() ) {
                ccb::domains::character::consume_tools( you, e );
            }
            you.invalidate_crafting_inventory();
        }
        installer.mod_moves( -to_moves<int>( 1_minutes ) );
        patient.install_bionics( ( *itemtype ), installer, true, has_install_program ? 10 : -1,
                                 source_item );
        if( has_install_program ) {
            you.consume_items( progs );
        }
    }
}

void autodoc_execute_uninstall_cbm( Character &you, Character &patient, Character &null_player,
                                    const int bionic_index,
                                    const std::vector<bionic_id> &bio_list,
                                    const std::vector<const bionic *> &bionics,
                                    const bool needs_anesthesia,
                                    const std::vector<tool_comp> &anesth_kit )
{
    if( bionic_index < 0 || static_cast<size_t>( bionic_index ) >= bio_list.size() ) {
        return;
    }

    const bionic_id &bid = bio_list[bionic_index];
    const int difficulty = bid->itype()->bionic->difficulty;
    ccb::sim::behaviors::AnesthesiaPlanInput anesth_in;
    anesth_in.is_bionic_surgery = true;
    anesth_in.pain_immune = !needs_anesthesia;
    anesth_in.bionic_difficulty = difficulty;
    const ccb::sim::behaviors::AnesthesiaPlan anesth_plan =
        ccb::sim::behaviors::evaluate_anesthesia_plan( anesth_in );

    Character &installer = best_installer( you, null_player, difficulty );
    if( &installer == &null_player ) {
        return;
    }

    if( ccb::domains::character::can_uninstall_bionic( patient, *bionics[bionic_index], installer,
            true ) ) {
        const time_duration duration = time_duration::from_minutes( anesth_plan.duration_minutes );
        ccb::domains::character::introduce_into_anesthesia( patient, duration, installer,
                needs_anesthesia );
        if( needs_anesthesia ) {
            ccb::domains::character::consume_tools( you, anesth_kit,
                                                    static_cast<float>( anesth_plan.uninstall_volume_ml ) );
        }
        installer.mod_moves( -to_moves<int>( 1_minutes ) );
        ccb::domains::character::uninstall_bionic( patient, *bionics[bionic_index], installer, true );
    }
}

void autodoc_execute_bonesetting( map &here, Character &patient, const tripoint_bub_ms &examp,
                                  const std::vector<item> &arm_splints,
                                  const std::vector<item> &leg_splints )
{
    int broken_limbs_count = 0;
    for( const bodypart_id &part :
         patient.get_all_body_parts( get_body_part_flags::only_main ) ) {
        const bool broken = patient.is_limb_broken( part );
        effect &existing_effect = patient.get_effect( effect_mending, part );
        if( !broken || ( !existing_effect.is_null() &&
                         existing_effect.get_duration() >
                         existing_effect.get_max_duration() - 5_days - 1_turns ) ) {
            continue;
        }
        broken_limbs_count++;
        patient.mod_moves( -to_moves<int>( 5_seconds ) );
        int quantity = 1;
        if( part == bodypart_id( "arm_l" ) || part == bodypart_id( "arm_r" ) ) {
            if( !arm_splints.empty() ) {
                for( const item &it : here.use_amount( examp, 1, itype_arm_splint, quantity ) ) {
                    patient.wear_item( it, false );
                }
            } else {
                ccb::sim::prompts::notify_iexamine_popup(
                    "iexamine::autodoc_no_arm_splints",
                    _( "Internal supply of arm splints exhausted.  Splinting broken arms impossible.  Exiting." ) );
                continue;
            }
        } else if( part == bodypart_id( "leg_l" ) || part == bodypart_id( "leg_r" ) ) {
            if( !leg_splints.empty() ) {
                for( const item &it : here.use_amount( examp, 1, itype_leg_splint, quantity ) ) {
                    patient.wear_item( it, false );
                }
            } else {
                ccb::sim::prompts::notify_iexamine_popup(
                    "iexamine::autodoc_no_leg_splints",
                    _( "Internal supply of leg splints exhausted.  Splinting broken legs impossible.  Exiting." ) );
                continue;
            }
        }

        if( patient.worn_with_flag( flag_SPLINT, part ) ) {
            patient.add_msg_player_or_npc( m_good, _( "The machine rapidly sets and splints your broken %s." ),
                                           _( "The machine rapidly sets and splints <npcname>'s broken %s." ),
                                           body_part_name( part ) );
            patient.add_effect( effect_mending, 0_turns, part, true );
            effect &mending_effect = patient.get_effect( effect_mending, part );
            mending_effect.set_duration( mending_effect.get_max_duration() - 5_days );
        }
    }
    if( broken_limbs_count == 0 ) {
        const std::string notice = ( patient.world() != nullptr && &patient == &patient.world()->player() )
                                   ? _( "You have no limbs that require splinting." )
                                   : patient.replace_with_npc_name( _( "<npcname> doesn't have limbs that require splinting." ) );
        ccb::sim::prompts::notify_iexamine_popup( "iexamine::autodoc_notice", notice );
    }
}

void autodoc_execute_treat_wounds( Character &you, Character &patient )
{
    if( !patient.has_effect( effect_bleed ) && !patient.has_effect( effect_infected ) &&
        !patient.has_effect( effect_bite ) ) {
        you.add_msg_player_or_npc( m_info, _( "You don't have any wounds that need treatment." ),
                                   _( "<npcname> doesn't have any wounds that need treatment." ) );
        return;
    }

    if( patient.has_effect( effect_infected ) || patient.has_effect( effect_tetanus ) ) {
        if( patient.has_effect( effect_strong_antibiotic ) ||
            patient.has_effect( effect_antibiotic ) ||
            patient.has_effect( effect_weak_antibiotic ) ) {
            patient.add_msg_player_or_npc( m_info,
                                           _( "The Autodoc detected a bacterial infection in your body, but as it also detected you've already taken antibiotics, it decided not to apply another dose right now." ),
                                           _( "The Autodoc detected a bacterial infection in <npcname>'s body, but as it also detected they've already taken antibiotics, it decided not to apply another dose right now." ) );
        } else {
            patient.add_effect( effect_strong_antibiotic, 12_hours );
            patient.add_effect( effect_strong_antibiotic_visible, ccb::sim::random::range( you.world(),
                                9_hours, 15_hours ) );
            patient.mod_pain( 3 );
            patient.add_msg_player_or_npc( m_good,
                                           _( "The Autodoc detected a bacterial infection in your body and injected antibiotics to treat it." ),
                                           _( "The Autodoc detected a bacterial infection in <npcname>'s body and injected antibiotics to treat it." ) );

            if( patient.has_effect( effect_tetanus ) ) {
                if( ccb::sim::random::chance( you.world(),  3 ) ) {
                    patient.remove_effect( effect_tetanus );
                    patient.add_msg_if_player( m_good, _( "The muscle spasms start to go away." ) );
                } else {
                    patient.add_msg_if_player( m_warning, _( "The medication does nothing to help the spasms." ) );
                }
            }
        }
    }

    for( const bodypart_id &bp_healed :
         patient.get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( patient.has_effect( effect_bleed, bp_healed.id() ) ) {
            patient.remove_effect( effect_bleed, bp_healed );
            patient.add_msg_player_or_npc( m_good,
                                           _( "The Autodoc detected ongoing blood loss from your %s and administered you hemostatic drugs to stop it." ),
                                           _( "The Autodoc detected ongoing blood loss from <npcname>'s %s and administered them hemostatic drugs to stop it." ),
                                           body_part_name( bp_healed ) );
        }

        if( patient.has_effect( effect_bite, bp_healed.id() ) ) {
            patient.remove_effect( effect_bite, bp_healed );
            patient.add_msg_player_or_npc( m_good,
                                           _( "The Autodoc detected an open wound on your %s and applied disinfectant to sterilize it." ),
                                           _( "The Autodoc detected an open wound on <npcname>'s %s and applied disinfectant to sterilize it." ),
                                           body_part_name( bp_healed ) );

            const int disinfectant_intensity = 14;
            patient.add_effect( effect_disinfected, 1_turns, bp_healed );
            effect &e = patient.get_effect( effect_disinfected, bp_healed );
            e.set_duration( e.get_int_dur_factor() * disinfectant_intensity );
            patient.set_part_damage_disinfected( bp_healed,
                                                 patient.get_part_hp_max( bp_healed ) - patient.get_part_hp_cur( bp_healed ) );
        }
    }
    patient.mod_moves( -to_moves<int>( 5_seconds ) );
}

void autodoc_execute_rad_away( Character &patient )
{
    patient.mod_moves( -to_moves<int>( 5_seconds ) );
    patient.add_msg_player_or_npc( m_info,
                                   _( "The Autodoc scanned you and detected a radiation level of %d mSv." ),
                                   _( "The Autodoc scanned <npcname> and detected a radiation level of %d mSv." ),
                                   patient.get_rad() );
    if( patient.get_rad() ) {
        if( patient.has_effect( effect_pblue ) ) {
            patient.add_msg_player_or_npc( m_info,
                                           _( "The Autodoc detected an anti-radiation drug in your bloodstream, so it decided not to administer you another dose right now." ),
                                           _( "The Autodoc detected an anti-radiation drug in <npcname>'s bloodstream, so it decided not to administer them another dose right now." ) );
        } else {
            ccb::sim::messages::push( patient.world(),  m_good,
                     _( "The Autodoc administered an anti-radiation drug to treat radiation poisoning." ) );
            patient.mod_pain( 3 );
            patient.add_effect( effect_pblue, 1_hours );
        }
    }
    if( static_cast<int>( ccb::domains::character::get_leak_level( patient ) ) ) {
        const std::string msg = string_format(
                                    _( "Warning!  Autodoc detected a radiation leak of %d mSv from items in patient's possession.  Urgent decontamination procedures highly recommended." ),
                                    static_cast<int>( ccb::domains::character::get_leak_level( patient ) ) );
        ccb::sim::prompts::notify_iexamine_popup( "iexamine::autodoc_rad_leak", msg, false, true );
    }
}

} // namespace

void iexamine::autodoc( Character &you, const tripoint_bub_ms &examp )
{
    if( you.world() == nullptr || you.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = you.world()->current_map();

    bool adjacent_couch = false;
    Character null_player;
    tripoint_bub_ms couch_pos;
    Character &patient = player_on_couch( you, examp, null_player, adjacent_couch, couch_pos );
    Character &Operator = operator_present( you, examp, null_player );

    static item null_cyborg;
    item &cyborg = cyborg_on_couch( here, couch_pos, null_cyborg );

    ccb::domains::iexamine::autodoc_context ctx;
    ctx.adjacent_couch = adjacent_couch;
    ctx.has_patient = &patient != &null_player;
    ctx.has_cyborg = &cyborg != &null_cyborg;
    if( ctx.has_cyborg ) {
        ctx.cyborg_is_dead_corpse = cyborg.typeId() == itype_corpse && !cyborg.active;
        ctx.cyborg_is_full_cyborg = !ctx.cyborg_is_dead_corpse &&
                                    ( cyborg.typeId() == itype_bot_broken_cyborg ||
                                      cyborg.typeId() == itype_corpse );
    }

    std::vector<item> arm_splints;
    std::vector<item> leg_splints;
    std::vector<bionic_id> bio_list;
    std::vector<const bionic *> bionics;
    if( ctx.has_patient ) {
        populate_autodoc_patient_context( here, you, examp, patient, Operator, null_player, ctx,
                                          arm_splints, leg_splints, bio_list, bionics );
    }

    const ccb::domains::iexamine::autodoc_step_result step = run_autodoc_fsm_prompts( ctx );
    if( step.kind == ccb::domains::iexamine::autodoc_step_kind::notify_and_exit ) {
        ccb::sim::prompts::notify_iexamine_popup( step.source_id.c_str(), step.text );
        if( step.log_busy ) {
            you.add_msg_if_player( m_info, _( "The Autodoc is working on %s." ), patient.disp_name() );
        }
        return;
    }
    if( step.kind != ccb::domains::iexamine::autodoc_step_kind::execute_action ) {
        return;
    }
    if( step.action == ccb::domains::iexamine::autodoc_action::save_cyborg ) {
        ccb::domains::game::save_cyborg( *you.world(), &cyborg, couch_pos, you );
        return;
    }

    ccb::sim::behaviors::AnesthesiaPlanInput anesth_in;
    anesth_in.pain_immune = patient.has_flag( json_flag_PAIN_IMMUNE );
    anesth_in.has_painkiller_bionic = patient.has_bionic( bio_painkiller );
    anesth_in.is_bionic_surgery =
        step.action == ccb::domains::iexamine::autodoc_action::install_cbm ||
        step.action == ccb::domains::iexamine::autodoc_action::uninstall_cbm;
    const bool needs_anesthesia =
        ccb::sim::behaviors::evaluate_anesthesia_plan( anesth_in ).needs_anesthesia;

    std::vector<tool_comp> anesth_kit;
    if( needs_anesthesia ) {
        const temp_crafting_inventory &crafting_inv = you.crafting_inventory();
        std::vector<const item *> a_filter = crafting_inv.items_with( []( const item & it ) {
            return it.has_quality( qual_ANESTHESIA );
        } );
        for( const item *anesthesia_item : a_filter ) {
            if( anesthesia_item->ammo_remaining() >= 1 ) {
                anesth_kit.emplace_back( anesthesia_item->typeId(), 1 );
            }
        }
    }

    switch( step.action ) {
        case ccb::domains::iexamine::autodoc_action::install_cbm:
            autodoc_execute_install_cbm( you, patient, null_player, needs_anesthesia );
            break;
        case ccb::domains::iexamine::autodoc_action::uninstall_cbm:
            autodoc_execute_uninstall_cbm( you, patient, null_player, step.selected_index,
                                           bio_list, bionics, needs_anesthesia, anesth_kit );
            break;
        case ccb::domains::iexamine::autodoc_action::bonesetting:
            autodoc_execute_bonesetting( here, patient, examp, arm_splints, leg_splints );
            break;
        case ccb::domains::iexamine::autodoc_action::treat_wounds:
            autodoc_execute_treat_wounds( you, patient );
            break;
        case ccb::domains::iexamine::autodoc_action::rad_away:
            autodoc_execute_rad_away( patient );
            break;
        case ccb::domains::iexamine::autodoc_action::blood_analysis:
            patient.mod_moves( -to_moves<int>( 5_seconds ) );
            patient.conduct_blood_analysis();
            patient.add_msg_player_or_npc( m_info,
                                           _( "The Autodoc analyzed your blood." ),
                                           _( "The Autodoc analyzed <npcname>'s blood." ) );
            break;
        default:
            return;
    }
}
