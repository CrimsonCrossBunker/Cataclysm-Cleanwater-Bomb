#include <cata_scope_helpers.h>
#include <item_uid.h>
#include <ret_val.h>
#include <safe_reference.h>
#include <tool_activity_target.h>
#include <type_id.h>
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

#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "ammo.h"
#include "arc_furnace.h"
#include "autoclave.h"
#include "avatar.h"
#include "basecamp.h"
#include "bionic_activation.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "charcoal_kiln.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "deployed_furniture.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "farming.h"
#include "fermentation_vessel.h"
#include "field_type.h"
#include "finite_water.h"
#include "fireplace.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "fungal_effects.h"
#include "furniture_reload.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_consumption.h"
#include "item_location.h"
#include "item_source.h"
#include "item_unload.h"
#include "itype.h"
#include "tool_activity_target.h"
#include "terrain_examine.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "keg.h"
#include "liquid_transfer.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic_teleporter_list.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "mill.h"
#include "mission_companion.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "rng.h"
#include "safecracking.h"
#include "smoking_rack.h"
#include "sounds.h"
#include "stook.h"
#include "string_formatter.h"
#include "talker.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vertical_movement.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"

#include "domains/iexamine/iexamine_internal.h"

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
using ccb::internal::iexamine_split::popup_player_or_npc;

void iexamine::autodoc( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    enum options {
        INSTALL_CBM,
        UNINSTALL_CBM,
        BONESETTING,
        TREAT_WOUNDS,
        RAD_AWAY,
        BLOOD_ANALYSIS,
    };

    bool adjacent_couch = false;
    static avatar null_player;
    tripoint_bub_ms couch_pos;
    Character &patient = player_on_couch( you, examp, null_player, adjacent_couch, couch_pos );
    Character &Operator = operator_present( you, examp, null_player );

    static item null_cyborg;
    item &cyborg = cyborg_on_couch( couch_pos, null_cyborg );

    if( !adjacent_couch ) {
        const std::string msg = _( "No connected couches found.  Operation impossible.  Exiting." );
        if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_no_couch", msg ) ) {
            popup( msg );
        } else {
            add_msg( m_info, msg );
        }
        return;
    }
    if( &patient == &null_player ) {
        if( &cyborg != &null_cyborg ) {
            if( cyborg.typeId() == itype_corpse && !cyborg.active ) {
                const std::string msg = _( "Patient is dead.  Please remove corpse to proceed.  Exiting." );
                if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_corpse", msg ) ) {
                    popup( msg );
                } else {
                    add_msg( m_info, msg );
                }
                return;
            } else if( cyborg.typeId() == itype_bot_broken_cyborg ||
                       cyborg.typeId() == itype_corpse ) {
                const std::string msg =
                    _( "ERROR Bionic Level Assessment: FULL CYBORG.  Autodoc Mk. XI can't operate.  Please move patient to appropriate facility.  Exiting." );
                if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_full_cyborg", msg ) ) {
                    popup( msg );
                } else {
                    add_msg( m_info, msg );
                }
                return;
            }

            const std::string cyborg_title = _( "Autodoc Mk. XI.  Status: Online.  Please choose operation." );
            const std::string opt_install = _( "Choose Compact Bionic Module to install." );
            const std::string opt_uninstall = _( "Choose installed bionic to uninstall." );
            int cmenu_ret = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                const std::vector<ccb::core::ui_prompt_option> options = {
                    { 1, "install", opt_install, true },
                    { 2, "uninstall", opt_uninstall, true },
                };
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "iexamine::autodoc_cyborg", cyborg_title, options, true ) ) {
                    if( *chosen == 1 || *chosen == 2 ) {
                        cmenu_ret = *chosen;
                    }
                }
            } else {
                uilist cmenu;
                cmenu.text = cyborg_title;
                cmenu.addentry( 1, true, 'i', opt_install );
                cmenu.addentry( 2, true, 'u', opt_uninstall );
                cmenu.query();
                cmenu_ret = cmenu.ret;
            }

            switch( cmenu_ret ) {
                case 1: {
                    const std::string msg = _( "ERROR NO SPACE AVAILABLE.  Operation impossible.  Exiting." );
                    if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_cyborg_no_space", msg ) ) {
                        popup( msg );
                    } else {
                        add_msg( m_info, msg );
                    }
                    break;
                }
                case 2: {
                    std::vector<std::string> choice_names;
                    choice_names.emplace_back( _( "Personality_Override" ) );
                    for( size_t i = 0; i < 6; i++ ) {
                        choice_names.emplace_back( _( "C0RR#PTED?D#TA" ) );
                    }
                    const std::string uninstall_title = _( "Choose bionic to uninstall" );
                    int choice_index = UILIST_CANCEL;
                    if( ccb::core::has_active_ui_prompt_hook() ) {
                        std::vector<ccb::core::ui_prompt_option> options;
                        options.reserve( choice_names.size() );
                        for( size_t i = 0; i < choice_names.size(); ++i ) {
                            options.push_back( {
                                static_cast<int>( i ),
                                i == 0 ? "personality_override" : string_format( "corrupted_%zu", i ),
                                choice_names[i],
                                true
                            } );
                        }
                        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                                "iexamine::autodoc_cyborg_uninstall", uninstall_title, options, true ) ) {
                            if( *chosen >= 0 && static_cast<size_t>( *chosen ) < choice_names.size() ) {
                                choice_index = *chosen;
                            }
                        }
                    } else {
                        choice_index = uilist( uninstall_title, choice_names );
                    }
                    if( choice_index == 0 ) {
                        g->save_cyborg( &cyborg, couch_pos, you );
                    } else {
                        const std::string msg = _( "UNKNOWN COMMAND.  Autodoc Mk. XI. Crashed." );
                        if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_cyborg_unknown", msg ) ) {
                            popup( msg );
                        } else {
                            add_msg( m_info, msg );
                        }
                        return;
                    }
                    break;
                }
                default:
                    return;
            }
            return;
        } else {
            const std::string msg =
                _( "No patient found located on the connected couches.  Operation impossible.  Exiting." );
            if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_no_patient", msg ) ) {
                popup( msg );
            } else {
                add_msg( m_info, msg );
            }
            return;
        }
    } else if( patient.activity.id() == ACT_OPERATION ) {
        const std::string msg = string_format(
                                    _( "Operation underway.  Please wait until the end of the current procedure.  Estimated time remaining: %s." ),
                                    to_string( time_duration::from_moves( patient.activity.moves_left ) ) );
        if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_busy", msg ) ) {
            popup( "%s", msg );
        } else {
            add_msg( m_info, "%s", msg );
        }
        you.add_msg_if_player( m_info, _( "The Autodoc is working on %s." ), patient.disp_name() );
        return;
    }

    const bool unsafe_usage = &Operator == &null_player || ( &Operator == &you && &patient == &you );
    std::string autodoc_header = _( "Autodoc Mk. XI.  Status: Online.  Please choose operation." );
    if( unsafe_usage ) {
        const std::string &warning_sign = colorize( " /", c_yellow ) + colorize( "!",
            c_red ) + colorize( "\\", c_yellow );
        const std::string &warning = warning_sign + colorize( _( " WARNING: Operator missing" ),
            c_red ) + warning_sign;
        autodoc_header = warning +
                         _( "\n Using the Autodoc without an operator can lead to <color_light_cyan>serious injuries</color> or <color_light_cyan>death</color>.\n By continuing with the operation you accept the risks and acknowledge that you will not take any legal actions against this facility in case of an accident. " );
    }

    std::vector<item> arm_splints;
    std::vector<item> leg_splints;

    for( const item &supplies : here.i_at( examp ) ) {
        if( supplies.typeId() == itype_arm_splint ) {
            arm_splints.push_back( supplies );
        }
        if( supplies.typeId() == itype_leg_splint ) {
            leg_splints.push_back( supplies );
        }
    }

    autodoc_header +=
        string_format(
            _( "\n\n<color_white>Internal supplies:</color>\n Arm splints: %d\n Leg splints: %d" ),
            arm_splints.size(), leg_splints.size() );

    const std::string opt_install = _( "Choose Compact Bionic Module to install" );
    const std::string opt_uninstall = _( "Choose installed bionic to uninstall" );
    const std::string opt_bones = _( "Splint broken limbs" );
    const std::string opt_wounds = _( "Treat wounds" );
    const std::string opt_rad = _( "Check radiation level" );
    const std::string opt_blood = _( "Conduct blood analysis" );
    int amenu_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { INSTALL_CBM, "install_cbm", opt_install, true },
            { UNINSTALL_CBM, "uninstall_cbm", opt_uninstall, true },
            { BONESETTING, "bonesetting", opt_bones, true },
            { TREAT_WOUNDS, "treat_wounds", opt_wounds, true },
            { RAD_AWAY, "rad_away", opt_rad, true },
            { BLOOD_ANALYSIS, "blood_analysis", opt_blood, true },
        };
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::autodoc_menu", autodoc_header, options, true ) ) {
            if( *chosen >= INSTALL_CBM && *chosen <= BLOOD_ANALYSIS ) {
                amenu_ret = *chosen;
            }
        }
    } else {
        uilist amenu;
        amenu.text = autodoc_header;
        amenu.addentry( INSTALL_CBM, true, 'i', opt_install );
        amenu.addentry( UNINSTALL_CBM, true, 'u', opt_uninstall );
        amenu.addentry( BONESETTING, true, 's', opt_bones );
        amenu.addentry( TREAT_WOUNDS, true, 'w', opt_wounds );
        amenu.addentry( RAD_AWAY, true, 'r', opt_rad );
        amenu.addentry( BLOOD_ANALYSIS, true, 'b', opt_blood );

        amenu.query();
        amenu_ret = amenu.ret;
    }

    bool needs_anesthesia = true;
    std::vector<tool_comp> anesth_kit;

    if( patient.has_flag( json_flag_PAIN_IMMUNE ) || patient.has_bionic( bio_painkiller ) ||
        amenu_ret > 1 ) {
        needs_anesthesia = false;
    } else {
        const temp_crafting_inventory &crafting_inv = you.crafting_inventory();
        std::vector<const item *> a_filter = crafting_inv.items_with( []( const item & it ) {
            return it.has_quality( qual_ANESTHESIA );
        } );
        for( const item *anesthesia_item : a_filter ) {
            if( anesthesia_item->ammo_remaining( ) >= 1 ) {
                anesth_kit.emplace_back( anesthesia_item->typeId(), 1 );
            }
        }
    }

    switch( amenu_ret ) {
        case INSTALL_CBM: {
            item_location bionic = game_menus::inv::install_bionic( you, you, patient );

            if( !bionic ) {
                return;
            }

            const itype *itemtype = bionic.get_item()->type;
            const std::string bionic_name = bionic.get_item()->typeId().c_str();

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

            const int weight = units::to_kilogram( patient.bodyweight() ) / 10;
            const int surgery_duration = itemtype->bionic->difficulty * 2;
            const requirement_data req_anesth = *requirement_data_anesthetic *
                                                surgery_duration * weight;

            if( patient.can_install_bionics( ( *itemtype ), installer, true, has_install_program ? 10 : -1 ) ) {
                const time_duration duration = itemtype->bionic->difficulty * 20_minutes;
                patient.introduce_into_anesthesia( duration, installer, needs_anesthesia );
                std::optional<item> source_item = *bionic.get_item();
                bionic.remove_item();
                if( needs_anesthesia ) {
                    for( const auto &e : req_anesth.get_components() ) {
                        you.consume_items( e, 1, is_crafting_component );
                    }
                    for( const auto &e : req_anesth.get_tools() ) {
                        you.consume_tools( e );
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
            break;
        }

        case UNINSTALL_CBM: {
            const bionic_collection &installed_bionics = *patient.my_bionics;
            if( installed_bionics.empty() ) {
                popup_player_or_npc( patient, _( "You don't have any bionics installed." ),
                                     _( "<npcname> doesn't have any bionics installed." ) );
                return;
            }

            std::vector<bionic_id> bio_list;
            std::vector<std::string> bionic_names;
            std::vector<const bionic *> bionics;
            for( const bionic &bio : installed_bionics ) {
                if( item::type_is_defined( bio.info().itype() ) ) {
                    bio_list.emplace_back( bio.id );
                    bionic_names.emplace_back( bio.info().name.translated() );
                    bionics.push_back( &bio );
                }
            }
            const std::string uninstall_title = _( "Choose bionic to uninstall" );
            int bionic_index = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                std::vector<ccb::core::ui_prompt_option> options;
                options.reserve( bionic_names.size() );
                for( size_t i = 0; i < bionic_names.size(); ++i ) {
                    options.push_back( {
                        static_cast<int>( i ),
                        bio_list[i].str(),
                        bionic_names[i],
                        true
                    } );
                }
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "iexamine::autodoc_uninstall", uninstall_title, options, true ) ) {
                    if( *chosen >= 0 && static_cast<size_t>( *chosen ) < bio_list.size() ) {
                        bionic_index = *chosen;
                    }
                }
            } else {
                bionic_index = uilist( uninstall_title, bionic_names );
            }
            if( bionic_index < 0 ) {
                return;
            }

            const bionic_id &bid = bio_list[bionic_index];
            const int difficulty =  bid->itype()->bionic->difficulty;
            const float volume_anesth = difficulty * 20 * 2; // 2ml/min

            Character &installer = best_installer( you, null_player, difficulty );
            if( &installer == &null_player ) {
                return;
            }

            if( patient.can_uninstall_bionic( *bionics[bionic_index], installer, true ) ) {
                const time_duration duration = difficulty * 20_minutes;
                patient.introduce_into_anesthesia( duration, installer, needs_anesthesia );
                if( needs_anesthesia ) {
                    you.consume_tools( anesth_kit, volume_anesth );
                }
                installer.mod_moves( -to_moves<int>( 1_minutes ) );
                patient.uninstall_bionic( *bionics[bionic_index], installer, true );
            }
            break;
        }

        case BONESETTING: {
            if( arm_splints.empty() && leg_splints.empty() ) {
                const std::string msg =
                    _( "Internal supply of splints exhausted.  Operation impossible.  Exiting." );
                if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_no_splints", msg ) ) {
                    popup( msg );
                } else {
                    add_msg( m_info, msg );
                }
                return;
            }

            int broken_limbs_count = 0;
            for( const bodypart_id &part :
                 patient.get_all_body_parts( get_body_part_flags::only_main ) ) {
                const bool broken = patient.is_limb_broken( part );
                effect &existing_effect = patient.get_effect( effect_mending, part );
                // Skip part if not broken or already healed 50%
                if( !broken || ( !existing_effect.is_null() &&
                                 existing_effect.get_duration() >
                                 existing_effect.get_max_duration() - 5_days - 1_turns ) ) {
                    continue;
                }
                broken_limbs_count++;
                patient.mod_moves( -to_moves<int>( 5_seconds ) );
                // TODO: fail here if unable to perform the action, i.e. can't wear more, trait mismatch.
                int quantity = 1;
                if( part == bodypart_id( "arm_l" ) || part == bodypart_id( "arm_r" ) ) {
                    if( !arm_splints.empty() ) {
                        for( const item &it : here.use_amount( examp, 1, itype_arm_splint, quantity ) ) {
                            patient.wear_item( it, false );
                        }
                    } else {
                        const std::string msg =
                            _( "Internal supply of arm splints exhausted.  Splinting broken arms impossible.  Exiting." );
                        if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_no_arm_splints", msg ) ) {
                            popup( msg );
                        } else {
                            add_msg( m_info, msg );
                        }
                        continue;
                    }
                } else if( part == bodypart_id( "leg_l" ) || part == bodypart_id( "leg_r" ) ) {
                    if( !leg_splints.empty() ) {
                        for( const item &it : here.use_amount( examp, 1, itype_leg_splint, quantity ) ) {
                            patient.wear_item( it, false );
                        }
                    } else {
                        const std::string msg =
                            _( "Internal supply of leg splints exhausted.  Splinting broken legs impossible.  Exiting." );
                        if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_no_leg_splints", msg ) ) {
                            popup( msg );
                        } else {
                            add_msg( m_info, msg );
                        }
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
                popup_player_or_npc( patient, _( "You have no limbs that require splinting." ),
                                     _( "<npcname> doesn't have limbs that require splinting." ) );
            }
            break;
        }

        case TREAT_WOUNDS: {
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
                    patient.add_effect( effect_strong_antibiotic_visible, rng( 9_hours, 15_hours ) );
                    patient.mod_pain( 3 );
                    patient.add_msg_player_or_npc( m_good,
                                                   _( "The Autodoc detected a bacterial infection in your body and injected antibiotics to treat it." ),
                                                   _( "The Autodoc detected a bacterial infection in <npcname>'s body and injected antibiotics to treat it." ) );

                    if( patient.has_effect( effect_tetanus ) ) {
                        if( one_in( 3 ) ) {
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

                    // Fixed disinfectant intensity of 4 disinfectant_power + 10 first aid skill level of Autodoc.
                    const int disinfectant_intensity = 14;
                    patient.add_effect( effect_disinfected, 1_turns, bp_healed );
                    effect &e = patient.get_effect( effect_disinfected, bp_healed );
                    e.set_duration( e.get_int_dur_factor() * disinfectant_intensity );
                    patient.set_part_damage_disinfected( bp_healed,
                                                         patient.get_part_hp_max( bp_healed ) - patient.get_part_hp_cur( bp_healed ) );
                }
            }
            patient.mod_moves( -to_moves<int>( 5_seconds ) );
            break;
        }

        case RAD_AWAY: {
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
                    add_msg( m_good,
                             _( "The Autodoc administered an anti-radiation drug to treat radiation poisoning." ) );
                    patient.mod_pain( 3 );
                    patient.add_effect( effect_pblue, 1_hours );
                }
            }
            if( static_cast<int>( patient.get_leak_level() ) ) {
                const std::string msg = string_format(
                                            _( "Warning!  Autodoc detected a radiation leak of %d mSv from items in patient's possession.  Urgent decontamination procedures highly recommended." ),
                                            static_cast<int>( patient.get_leak_level() ) );
                if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_rad_leak", msg ) ) {
                    popup( "%s", msg );
                } else {
                    add_msg( m_warning, "%s", msg );
                }
            }
            break;
        }

        case BLOOD_ANALYSIS: {
            patient.mod_moves( -to_moves<int>( 5_seconds ) );
            patient.conduct_blood_analysis();
            patient.add_msg_player_or_npc( m_info,
                                           _( "The Autodoc analyzed your blood." ),
                                           _( "The Autodoc analyzed <npcname>'s blood." ) );
            break;
        }

        default:
            return;
    }
}
