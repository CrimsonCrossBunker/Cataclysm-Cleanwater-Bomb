#include "iuse_actor.h"

#include <cstdint>

#include "item_activation.h"
#include "item_source.h"
#include "inventory_ui.h"

#include <color.h>
#include <imgui/imgui.h>
#include <iuse.h>
#include <ret_val.h>
#include <translation.h>
#include <units.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "avatar.h" // IWYU pragma: keep
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_imgui.h"
#include "character.h"
#include "character_action_guard.h"
#include "charcoal_kiln.h"
#include "smoking_rack.h"
#include "repair_activity.h"
#include "character_id.h"
#include "clothing_mod.h"
#include "clzones.h"
#include "condition.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "crafting.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "effect_source.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion.h"
#include "explosion_light.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_inventory.h"
#include "generic_factory.h"
#include "hsv_color.h"
#include "iexamine.h"
#include "input_popup.h"
#include "item.h"
#include "item_healing.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "north_america.h"
#include "mp_gamestate.h"
#include "mp_client_conn.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "material.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "popup.h"
#include "projectile.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "uilist.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vfx_emit.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"

static const material_id material_bone( "bone" );
static const material_id material_chitin( "chitin" );
static const material_id material_clay( "clay" );
static const material_id material_glass( "glass" );
static const material_id material_iron( "iron" );
static const material_id material_plastic( "plastic" );
static const material_id material_porcelain( "porcelain" );
static const material_id material_silver( "silver" );
static const material_id material_steel( "steel" );
static const material_id material_wood( "wood" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );
static const trait_id trait_SORCERER( "SORCERER" );

void inscribe_actor::load( const JsonObject &obj, const std::string & )
{
    static const std::set<material_id> default_material_whitelist = {
        material_wood,
        material_clay,
        material_porcelain,
        material_plastic,
        material_glass,
        material_chitin,
        material_iron,
        material_steel,
        material_silver,
        material_bone
    };

    optional( obj, false, "cost", cost );
    optional( obj, false, "on_items", on_items, true );
    optional( obj, false, "on_terrain", on_terrain, false );
    optional( obj, false, "material_restricted", material_restricted, true );

    optional( obj, false, "material_whitelist", material_whitelist, default_material_whitelist );

    optional( obj, false, "verb", verb, to_translation( "Carve" ) );
    optional( obj, false, "gerund", gerund, to_translation( "Carved" ) );

    if( !on_items && !on_terrain ) {
        obj.throw_error(
            R"(Tried to create an useless inscribe_actor, at least on of "on_items" or "on_terrain" should be true)" );
    }
}

std::unique_ptr<iuse_actor> inscribe_actor::clone() const
{
    return std::make_unique<inscribe_actor>( *this );
}

bool inscribe_actor::item_inscription( item &tool, item &cut ) const
{
    if( !cut.made_of( phase_id::SOLID ) ) {
        add_msg( m_info, _( "You can't inscribe an item that isn't solid!" ) );
        return false;
    }

    if( material_restricted && !cut.made_of_any( material_whitelist ) ) {
        add_msg( m_info, _( "You can't %1$s %2$s because of the material it is made of." ),
                 to_lower_case( verb.translated() ), cut.display_name() );
        return false;
    }

    enum inscription_type {
        INSCRIPTION_LABEL,
        INSCRIPTION_NOTE,
    };

    int inscription_ret = UILIST_CANCEL;
    const std::string meaning_title = string_format( _( "%s meaning?" ), verb );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { INSCRIPTION_LABEL, "label", _( "It's a label" ), true },
            { INSCRIPTION_NOTE, "note", _( "It's a note" ), true },
        };
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iuse_actor::inscribe_meaning", meaning_title, options, true ) ) {
            inscription_ret = *chosen;
        }
    } else {
        uilist menu;
        menu.text = meaning_title;
        menu.addentry( INSCRIPTION_LABEL, true, -1, _( "It's a label" ) );
        menu.addentry( INSCRIPTION_NOTE, true, -1, _( "It's a note" ) );
        menu.query();
        inscription_ret = menu.ret;
    }

    std::string carving;
    std::string carving_tool;
    switch( inscription_ret ) {
        case INSCRIPTION_LABEL:
            carving = "item_label";
            carving_tool = "item_label_tool";
            break;
        case INSCRIPTION_NOTE:
            carving = "item_note";
            carving_tool = "item_note_tool";
            break;
        default:
            return false;
    }

    const bool hasnote = cut.has_var( carving );
    std::string messageprefix = ( hasnote ? _( "(To delete, clear the text and confirm)\n" ) : "" ) +
                                //~ %1$s: gerund (e.g. carved), %2$s: item name
                                string_format( pgettext( "carving", "%1$s on the %2$s is: " ),
                                    gerund, cut.type_name() );

    const std::string default_text = hasnote ? cut.get_var( carving ) : std::string();
    const std::string prompt_label = string_format( _( "%s what?" ), verb );
    std::string message;
    bool cancelled = false;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        if( const std::optional<std::string> input = ccb::core::try_headless_text_input(
                "iuse_actor::inscribe_item", prompt_label, default_text ) ) {
            message = *input;
        } else {
            cancelled = true;
        }
    } else {
        string_input_popup_imgui popup( 50, default_text );
        popup.set_label( prompt_label );
        popup.set_description( messageprefix );
        popup.set_identifier( "inscribe_item" );
        message = popup.query();
        cancelled = popup.cancelled();
    }
    if( cancelled ) {
        return false;
    }
    if( message.empty() ) {
        cut.erase_var( carving );
        cut.erase_var( carving_tool );
    } else {
        cut.set_var( carving, message );
        cut.set_var( carving_tool, tool.typeId().str() );
    }

    return true;
}

std::optional<int> inscribe_actor::use( Character *p, item &it, map *here,
                                        const tripoint_bub_ms & ) const
{
    if( here != &reality_bubble() ) { // or make 'choose_adjacent' map aware.
        debugmsg( "%s called action inscribe that can only be performed in the reality bubble",
                  it.typeId().str() );
        return std::nullopt;
    }

    if( !p ) {
        debugmsg( "%s called action inscribe that requires character but no character is present",
                  it.typeId().str() );
        return std::nullopt;
    }

    int choice = INT_MAX;
    if( on_terrain && on_items ) {
        const std::string target_title = string_format( _( "%s on what?" ), verb );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::vector<ccb::core::ui_prompt_option> options = {
                { 0, "terrain", _( "The terrain" ), true },
                { 1, "item", _( "An item" ), true },
            };
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "iuse_actor::inscribe_target", target_title, options, true ) ) {
                choice = *chosen;
            } else {
                choice = UILIST_CANCEL;
            }
        } else {
            uilist imenu;
            imenu.text = target_title;
            imenu.addentry( 0, true, MENU_AUTOASSIGN, _( "The terrain" ) );
            imenu.addentry( 1, true, MENU_AUTOASSIGN, _( "An item" ) );
            imenu.query();
            choice = imenu.ret;
        }
    } else if( on_terrain ) {
        choice = 0;
    } else {
        choice = 1;
    }

    if( choice < 0 || choice > 1 ) {
        return std::nullopt;
    }

    if( choice == 0 ) {
        const std::optional<tripoint_bub_ms> dest_ = choose_adjacent( _( "Write where?" ) );
        if( !dest_ ) {
            return std::nullopt;
        }
        return iuse::handle_ground_graffiti( *p, &it, string_format( _( "%s what?" ), verb ),
                                             here, dest_.value() );
    }

    item_location loc = game_menus::inv::titled_menu( get_avatar(), _( "Inscribe which item?" ) );
    if( !loc ) {
        p->add_msg_if_player( m_info, _( "Never mind." ) );
        return std::nullopt;
    }
    item &cut = *loc;
    if( &cut == &it ) {
        p->add_msg_if_player( _( "You try to bend your %s, but fail." ), it.tname() );
        return 0;
    }
    // inscribe_item returns false if the action fails or is canceled somehow.

    if( item_inscription( it, cut ) ) {
        return cost >= 0 ? cost : 1;
    }

    return std::nullopt;
}

std::unique_ptr<iuse_actor> learn_spell_actor::clone() const
{
    return std::make_unique<learn_spell_actor>( *this );
}

void learn_spell_actor::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "spells", spells );
}

void learn_spell_actor::info( const item &, std::vector<iteminfo> &dump ) const
{
    std::string message;
    if( spells.size() == 1 ) {
        message = _( "This can teach you a spell." );
    } else {
        message = _( "This can teach you a number of spells." );
    }
    dump.emplace_back( "DESCRIPTION", message );
    dump.emplace_back( "DESCRIPTION", _( "Spells Contained:" ) );
    avatar &pc = get_avatar();
    for( const std::string &sp_id_str : spells ) {
        const spell_id sp_id( sp_id_str );
        std::string spell_text = sp_id->name.translated();
        if( sp_id->spell_class.is_valid() ) {
            spell_text = string_format( pgettext( "spell name, spell class", "%s, %s" ),
                                        spell_text, sp_id->spell_class->name() );
        }
        if( pc.has_trait( trait_ILLITERATE ) ) {
            dump.emplace_back( "SPELL", spell_text );
        } else {
            if( pc.magic->knows_spell( sp_id ) ) {
                const spell sp = pc.magic->get_spell( sp_id );
                spell_text += ": " + string_format( _( "Level %u" ), sp.get_level() );
                if( sp.is_max_level( pc ) ) {
                    spell_text = string_format( _( "<color_light_green>%1$s (Max)</color>" ), spell_text );
                } else {
                    spell_text = string_format( "<color_yellow>%s</color>", spell_text );
                }
            } else {
                if( pc.magic->can_learn_spell( pc, sp_id ) ) {
                    spell_text = string_format( "<color_light_blue>%s</color>", spell_text );
                }
            }
            dump.emplace_back( "SPELL", spell_text );
        }
    }
}

std::optional<int> learn_spell_actor::use( Character *p, item &, map *,
        const tripoint_bub_ms & ) const
{
    //TODO: combine/replace the checks below with "checks for conditions" from Character::check_read_condition

    if( p->fine_detail_vision_mod() > 4 ) {
        p->add_msg_if_player( m_bad, _( "It's too dark to read." ) );
        return std::nullopt;
    }
    if( p->has_trait( trait_ILLITERATE ) ) {
        p->add_msg_if_player( m_bad, _( "You can't read." ) );
        return std::nullopt;
    }
    if( p->has_trait( trait_SORCERER ) ) {
        p->add_msg_if_player( m_bad, _( "Sorcerers cannot learn spells from books or scrolls." ) );
        return std::nullopt;
    }
    if( !p->has_morale_to_read() ) {
        p->add_msg_if_player( m_bad, _( "What's the point of studying?  (Your morale is too low!)" ) );
        return std::nullopt;
    }
    std::vector<uilist_entry> uilist_initializer;
    spellbook_callback sp_cb;
    bool know_it_all = true;
    for( const std::string &sp_id_str : spells ) {
        const spell_id sp_id( sp_id_str );
        sp_cb.add_spell( sp_id );
        uilist_entry entry( sp_id.obj().name.translated() );
        if( p->magic->knows_spell( sp_id ) ) {
            const spell sp = p->magic->get_spell( sp_id );
            entry.ctxt = string_format( _( "Level %u" ), sp.get_level() );
            if( sp.is_max_level( *p ) || ( sp.max_book_level().has_value() &&
                                           sp.get_level() >= sp.max_book_level() ) ) {
                entry.ctxt += _( " (Max)" );
                entry.enabled = false;
            } else {
                know_it_all = false;
            }
        } else {
            if( p->magic->can_learn_spell( *p, sp_id ) ) {
                entry.ctxt = _( "Study to Learn" );
                know_it_all = false;
            } else {
                entry.ctxt = _( "Can't learn!" );
                entry.enabled = false;
            }
        }
        uilist_initializer.emplace_back( entry );
    }

    if( know_it_all ) {
        add_msg( m_info, _( "You already know everything this could teach you." ) );
        return std::nullopt;
    }

    int action = UILIST_CANCEL;
    const std::string study_title = _( "Study a spell:" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( uilist_initializer.size() );
        for( size_t i = 0; i < uilist_initializer.size(); ++i ) {
            options.push_back( {
                static_cast<int>( i ),
                spells[i],
                uilist_initializer[i].txt,
                uilist_initializer[i].enabled
            } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iuse_actor::learn_spell", study_title, options, true ) ) {
            action = *chosen;
        }
    } else {
        uilist spellbook_uilist;
        spellbook_uilist.entries = uilist_initializer;
        spellbook_uilist.desired_bounds = { -1.0, -1.0, 80 * ImGui::CalcTextSize( "X" ).x, 24 * ImGui::GetTextLineHeightWithSpacing() };
        spellbook_uilist.callback = &sp_cb;
        spellbook_uilist.title = study_title;
        spellbook_uilist.query();
        action = spellbook_uilist.ret;
    }
    if( action < 0 || static_cast<size_t>( action ) >= spells.size() ||
        !uilist_initializer[action].enabled ) {
        return std::nullopt;
    }
    const spell_id selected_spell( spells[action] );

    if( p->magic->knows_spell( selected_spell ) ) {
        const std::array<time_duration, 5> ui_times =
        { 30_minutes, 1_hours, 2_hours, 4_hours, 8_hours };
        const std::vector<std::string> ui_entries = {
            to_string( ui_times[0] ),
            to_string( ui_times[1] ),
            to_string( ui_times[2] ),
            to_string( ui_times[3] ),
            to_string( ui_times[4] ),
            _( "Until you gain a spell level" )
        };
        int ui_index = UILIST_CANCEL;
        const std::string duration_title = _( "Spend how long studying?" );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( ui_entries.size() );
            for( size_t i = 0; i < ui_entries.size(); ++i ) {
                options.push_back( { static_cast<int>( i ), std::to_string( i ), ui_entries[i], true } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "iuse_actor::learn_spell_duration", duration_title, options, true ) ) {
                ui_index = *chosen;
            }
        } else {
            ui_index = uilist( duration_title, ui_entries );
        }
        if( ui_index < 0 || static_cast<size_t>( ui_index ) >= ui_entries.size() ) {
            return std::nullopt;
        }
        if( ui_index == 5 ) {
            p->assign_activity( study_spell_activity_actor( selected_spell,
                    p->magic->get_spell( selected_spell ).get_level() + 1 ) );
            return 0;
        }
        time_duration study_time = ui_times[ui_index];
        spell &studying = p->magic->get_spell( selected_spell );
        if( studying.get_difficulty( *p ) < static_cast<int>( p->get_skill_level( studying.skill() ) ) ) {
            p->handle_skill_warning( studying.skill(),
                                     true ); // show the skill warning on start reading, since we don't show it during
        }
        p->assign_activity( study_spell_activity_actor( selected_spell, study_time ) );
        return 0;
    }
    p->assign_activity( study_spell_activity_actor( selected_spell ) );
    return 0;
}

