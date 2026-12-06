#include "iuse_actor.h"
#include "sim/prompts/inventory_prompt_port.h"

#include <cstdint>

#include "item_activation.h"
#include "item_source.h"

#include <color.h>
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
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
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
#include "crafting.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_source.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion.h"
#include "explosion_light.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game_inventory.h"
#include "generic_factory.h"
#include "hsv_color.h"
#include "iexamine.h"
#include "item.h"
#include "item_healing.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "sim/prompts/item_prompt_port.h"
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
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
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
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "vfx_emit.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/world/world_runtime.h"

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

bool inscribe_actor::item_inscription( item &tool, item &cut,
                                       const ccb::sim::WorldRuntime *const world ) const
{
    if( !cut.made_of( phase_id::SOLID ) ) {
        ccb::sim::messages::push( world, m_info, _( "You can't inscribe an item that isn't solid!" ) );
        return false;
    }

    if( material_restricted && !ccb::domains::items::made_of_any( cut,  material_whitelist ) ) {
        ccb::sim::messages::push( world, m_info,
                                  _( "You can't %1$s %2$s because of the material it is made of." ),
                                  to_lower_case( verb.translated() ), cut.display_name() );
        return false;
    }

    enum inscription_type {
        INSCRIPTION_LABEL,
        INSCRIPTION_NOTE,
    };

    const std::string meaning_title = string_format( _( "%s meaning?" ), verb );
    const std::vector<ccb::sim::prompts::PromptMenuOption> meaning_options = {
        { INSCRIPTION_LABEL, "label", _( "It's a label" ), true },
        { INSCRIPTION_NOTE, "note", _( "It's a note" ), true },
    };
    const int inscription_ret = ccb::sim::prompts::choose_item_menu(
                                    "iuse_actor::inscribe_meaning", meaning_title, meaning_options, true );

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
    const std::optional<std::string> input = ccb::sim::prompts::prompt_item_text(
                "iuse_actor::inscribe_item", 50, default_text, prompt_label,
                messageprefix, "inscribe_item" );
    if( !input.has_value() ) {
        return false;
    }
    const std::string &message = *input;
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
    if( !here || !here->is_reality_bubble() ) { // or make 'choose_adjacent' map aware.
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
        const std::vector<ccb::sim::prompts::PromptMenuOption> target_options = {
            { 0, "terrain", _( "The terrain" ), true },
            { 1, "item", _( "An item" ), true },
        };
        choice = ccb::sim::prompts::choose_item_menu(
                     "iuse_actor::inscribe_target", target_title, target_options, true );
    } else if( on_terrain ) {
        choice = 0;
    } else {
        choice = 1;
    }

    if( choice < 0 || choice > 1 ) {
        return std::nullopt;
    }

    if( choice == 0 ) {
        const std::optional<ccb::protocol::world_coord> dest_ =
            ccb::sim::prompts::choose_adjacent_tile( _( "Write where?" ) );
        if( !dest_ ) {
            return std::nullopt;
        }
        return iuse::handle_ground_graffiti( *p, &it, string_format( _( "%s what?" ), verb ),
                                             here, tripoint_bub_ms( dest_->x, dest_->y, dest_->z ) );
    }

    item_location loc;
    ccb::sim::prompts::inv_titled_menu_into( *p, _( "Inscribe which item?" ), {}, loc );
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

    if( item_inscription( it, cut,
                          p != nullptr ? p->world() : ( here != nullptr ? here->world() : nullptr ) ) ) {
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

void learn_spell_actor::info( const item &it, std::vector<iteminfo> &dump ) const
{
    const Character *const who = ( it.runtime_state().world != nullptr &&
                                   it.runtime_state().world->primary_avatar() != nullptr )
                                 ? &it.runtime_state().world->u() : nullptr;
    info_for_character( it, dump, who );
}

void learn_spell_actor::info_for_character( const item &, std::vector<iteminfo> &dump,
        const Character *who ) const
{
    std::string message;
    if( spells.size() == 1 ) {
        message = _( "This can teach you a spell." );
    } else {
        message = _( "This can teach you a number of spells." );
    }
    dump.emplace_back( "DESCRIPTION", message );
    dump.emplace_back( "DESCRIPTION", _( "Spells Contained:" ) );
    for( const std::string &sp_id_str : spells ) {
        const spell_id sp_id( sp_id_str );
        std::string spell_text = sp_id->name.translated();
        if( sp_id->spell_class.is_valid() ) {
            spell_text = string_format( pgettext( "spell name, spell class", "%s, %s" ),
                                        spell_text, sp_id->spell_class->name() );
        }
        if( who != nullptr && !who->has_trait( trait_ILLITERATE ) ) {
            if( who->progression().magic->knows_spell( sp_id ) ) {
                const spell sp = who->progression().magic->get_spell( sp_id );
                spell_text += ": " + string_format( _( "Level %u" ), sp.get_level( who->world() ) );
                if( sp.is_max_level( *who ) ) {
                    spell_text = string_format( _( "<color_light_green>%1$s (Max)</color>" ), spell_text );
                } else {
                    spell_text = string_format( "<color_yellow>%s</color>", spell_text );
                }
            } else {
                if( who->progression().magic->can_learn_spell( *who, sp_id ) ) {
                    spell_text = string_format( "<color_light_blue>%s</color>", spell_text );
                }
            }
        }
        dump.emplace_back( "SPELL", spell_text );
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
    if( !ccb::domains::character::has_morale_to_read( *(p) ) ) {
        p->add_msg_if_player( m_bad, _( "What's the point of studying?  (Your morale is too low!)" ) );
        return std::nullopt;
    }
    std::vector<ccb::sim::prompts::PromptMenuOption> spell_options;
    spell_options.reserve( spells.size() );
    bool know_it_all = true;
    for( size_t i = 0; i < spells.size(); ++i ) {
        const std::string &sp_id_str = spells[i];
        const spell_id sp_id( sp_id_str );
        ccb::sim::prompts::PromptMenuOption opt;
        opt.retval = static_cast<int>( i );
        opt.id = sp_id_str;
        opt.label = sp_id.obj().name.translated();
        if( p->progression().magic->knows_spell( sp_id ) ) {
            const spell sp = p->progression().magic->get_spell( sp_id );
            opt.ctxt = string_format( _( "Level %u" ), sp.get_level( p->world() ) );
            if( sp.is_max_level( *p ) || ( sp.max_book_level().has_value() &&
                                           sp.get_level( p->world() ) >= sp.max_book_level() ) ) {
                opt.ctxt += _( " (Max)" );
                opt.enabled = false;
            } else {
                know_it_all = false;
            }
        } else {
            if( p->progression().magic->can_learn_spell( *p, sp_id ) ) {
                opt.ctxt = _( "Study to Learn" );
                know_it_all = false;
            } else {
                opt.ctxt = _( "Can't learn!" );
                opt.enabled = false;
            }
        }
        spell_options.emplace_back( std::move( opt ) );
    }

    if( know_it_all ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                  _( "You already know everything this could teach you." ) );
        return std::nullopt;
    }

    const int action = ccb::sim::prompts::choose_spellbook_spell(
                           "iuse_actor::learn_spell", _( "Study a spell:" ), spells, spell_options );
    if( action < 0 || static_cast<size_t>( action ) >= spells.size() ||
        !spell_options[action].enabled ) {
        return std::nullopt;
    }
    const spell_id selected_spell( spells[action] );

    if( p->progression().magic->knows_spell( selected_spell ) ) {
        const std::array<time_duration, 5> ui_times =
        { 30_minutes, 1_hours, 2_hours, 4_hours, 8_hours };
        const std::vector<std::string> ui_entries = {
            to_string( p->world(), ui_times[0] ),
            to_string( p->world(), ui_times[1] ),
            to_string( p->world(), ui_times[2] ),
            to_string( p->world(), ui_times[3] ),
            to_string( p->world(), ui_times[4] ),
            _( "Until you gain a spell level" )
        };
        const int ui_index = ccb::sim::prompts::choose_item_label(
                                 "iuse_actor::learn_spell_duration", _( "Spend how long studying?" ),
                                 ui_entries, true );
        if( ui_index < 0 || static_cast<size_t>( ui_index ) >= ui_entries.size() ) {
            return std::nullopt;
        }
        if( ui_index == 5 ) {
            p->assign_activity( study_spell_activity_actor( selected_spell,
                    p->progression().magic->get_spell( selected_spell ).get_level( p->world() ) + 1 ) );
            return 0;
        }
        time_duration study_time = ui_times[ui_index];
        spell &studying = p->progression().magic->get_spell( selected_spell );
        if( studying.get_difficulty( *p ) < static_cast<int>( p->get_skill_level( studying.skill() ) ) ) {
            ccb::domains::character::handle_skill_warning( *(p),  studying.skill(),
                                     true ); // show the skill warning on start reading, since we don't show it during
        }
        p->assign_activity( study_spell_activity_actor( selected_spell, study_time ) );
        return 0;
    }
    p->assign_activity( study_spell_activity_actor( selected_spell ) );
    return 0;
}

