#include "domains/crafting/butchery.h"
#include "domains/crafting/butchery_submenu.h"
#include "domains/crafting/butchery_internal.h"
#include "domains/items/item_location.h"
#include "domains/systems/type_id.h"
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <functional>
#include <utility>
#include "activities/activity_helpers.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/item_uid.h"
#include "domains/crafting/butchery_requirements.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/items/itype.h"
#include "domains/systems/messages.h"
#include "domains/systems/output_text.h"
#include "domains/creatures/mtype.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/items/inventory_transaction.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const harvest_drop_type_id harvest_drop_blood( "blood" );
static const harvest_drop_type_id harvest_drop_offal( "offal" );
static const harvest_drop_type_id harvest_drop_skin( "skin" );
static const quality_id qual_BUTCHER( "BUTCHER" );
static const quality_id qual_SAW_M( "SAW_M" );
static const quality_id qual_CUT_FINE( "CUT_FINE" );
static const skill_id skill_survival( "survival" );
static const species_id species_HUMAN( "HUMAN" );

static void finish_butchery_splatter_and_report(
    map &here, Character &you, const mtype *corpse, const tripoint_bub_ms &corpse_pos,
    const butcher_type action, const bool harvest_ok, const bool field_dress_success,
    const std::function<bool()> &continuing )
{
    const field_type_id type_blood = corpse->bloodType();
    const field_type_id type_gib = corpse->gibType();
    if( action == butcher_type::DISMEMBER ) {
        ccb::domains::maps::add_splatter( here, type_gib, corpse_pos,
                                          ccb::sim::random::range( you.world(),  corpse->size + 2, ( corpse->size + 1 ) * 2 ) );
        if( !continuing() ) {
            return;
        }
    }
    if( !harvest_ok || action == butcher_type::FIELD_DRESS ) {
        ccb::domains::maps::add_splatter( here, type_gib, corpse_pos,
                                          ccb::sim::random::range( you.world(),  corpse->size + 2, ( corpse->size + 1 ) * 2 ) );
        if( !continuing() ) {
            return;
        }
        ccb::domains::maps::add_splatter( here, type_blood, corpse_pos,
                                          ccb::sim::random::range( you.world(),  corpse->size + 2, ( corpse->size + 1 ) * 2 ) );
        for( int i = 1; continuing() && i <= corpse->size; ++i ) {
            ccb::domains::maps::add_splatter_trail( here, type_gib, corpse_pos,
                                                    random_entry( you.world(),  here.points_in_radius( corpse_pos, corpse->size + 1 ) ) );
            if( !continuing() ) {
                return;
            }
            ccb::domains::maps::add_splatter_trail( here, type_blood, corpse_pos,
                                                    random_entry( you.world(),  here.points_in_radius( corpse_pos, corpse->size + 1 ) ) );
        }
    }
    if( !continuing() ) {
        return;
    }
    if( !harvest_ok ) {
        you.add_msg_if_player( m_warning, SNIPPET.random_from_category(
                                   "harvest_drop_default_dissect_failed", you.world() ).value_or( translation() ).translated() );
        return;
    }
    if( action == butcher_type::QUARTER ) {
        you.add_msg_if_player( m_good,
                               _( "You roughly slice the corpse of %s into four parts and set them aside." ),
                               corpse->nname() );
        return;
    }
    const char *message = action == butcher_type::QUICK ? "harvest_drop_default_quick_butcher" :
                          action == butcher_type::FULL ? "harvest_drop_default_full_butcher" :
                          action == butcher_type::FIELD_DRESS ? ( field_dress_success ?
                                  "harvest_drop_default_field_dress_success" : "harvest_drop_default_field_dress_failed" ) :
                          action == butcher_type::SKIN ? "harvest_drop_default_skinning" :
                          action == butcher_type::BLEED ? "harvest_drop_default_bleed" :
                          action == butcher_type::DISMEMBER ? "harvest_drop_default_dismember" :
                          "harvest_drop_default_dissect_success";
    you.add_msg_if_player( action == butcher_type::FIELD_DRESS &&
                           !field_dress_success ? m_warning : m_good,
                           SNIPPET.random_from_category( message, you.world() ).value_or( translation() ).translated() );
    if( action == butcher_type::DISSECT &&
        ( corpse->id == mtype_id::NULL_ID() || corpse->in_species( species_HUMAN ) ) ) {
        ccb::domains::character::record_mental_metric_human_dissection( you );
    }
    if( continuing() ) {
        you.body_state().recoil = MAX_RECOIL;
        ccb::sim::WorldRuntime *const wr = you.world() != nullptr ? you.world() : here.world();
        if( wr != nullptr && wr->events() != nullptr ) {
            wr->events()->send<event_type::character_butchered_corpse>( you.getID(),
                    corpse->id, "ACT_" + io::enum_to_string<butcher_type>( action ) );
        }
    }
}

struct placed_butchery_product {
    item_location location;
    bool direct = false;
};

static bool transfer_placed_butchery_products(
    map &here, Character &you, const character_action_guard &lifetime,
    const character_id &owner, const std::function<bool()> &continuing,
    std::vector<placed_butchery_product> &placed,
    std::vector<item_location> &claimed )
{
    for( placed_butchery_product &product : placed ) {
        if( !continuing() ) {
            return false;
        }
        item_location &location = product.location;
        if( !location ) {
            continue;
        }
        if( product.direct ) {
            if( ccb::domains::items::has_temperature( *location ) && !location->is_corpse() ) {
                ccb::domains::items::process( *location, here, nullptr, location.pos_bub( here ) );
            }
        } else {
            item_location destination;
            ccb::domains::maps::transfer_item_or_charges(
                here, location.pos_bub( here ), location, item( *location ), you, 1, true, &destination );
            if( destination && activity_helpers::activity_item_owned_by( *destination, owner ) ) {
                claimed.push_back( destination );
                if( lifetime ) {
                    you.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( destination );
                }
            }
        }
        if( !continuing() ) {
            return false;
        }
        if( location && activity_helpers::activity_item_owned_by( *location, you ) ) {
            you.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( location );
        }
    }
    return true;
}

static std::vector<item_location> collect_carcass_products_and_commit(
    const butchery_data &bd, Character &you, map &here, const item_source &source,
    item_location target, const item &original, const std::string &original_state,
    const butcher_type action, const character_id &owner,
    const std::function<bool()> &continuing, const std::function<void()> &on_abort,
    std::vector<placed_butchery_product> &placed, std::vector<item_location> &claimed,
    std::optional<bool> &result, bool &field_dress_success )
{
    std::vector<butchery_product> products;
    std::vector<item_location> blood;
    ccb::sim::items::InventoryTransaction tx;
    tx.add_reservation(
    { "carcass_harvest", target->uid().get_value(), 1 },
    [&]() {
        if( action == butcher_type::QUARTER ) {
            item quarter( original );
            quarter.set_flag( flag_QUARTERED );
            quarter.set_flag( flag_SKINNED );
            activity_helpers::clear_activity_item( quarter );
            quarter.erase_var( butcher_progress_var( action ) );
            quarter.erase_var( butcher_progress_time_var() );
            for( int i = 0; i < 3; ++i ) {
                products.push_back( { quarter, you.pos_bub() } );
            }
        } else {
            result = butchery_detail::collect_butchery_products( bd, you, products );
        }
        return result && continuing() && target && resolve_item_source( you, here, source ) == target &&
               serialize( *target ) == original_state;
    },
    nullptr );

    tx.add_commit_step( "commit_carcass_and_products", [&]() {
        if( *result && action == butcher_type::FIELD_DRESS ) {
            field_dress_success = roll_butchery_dissect(
                                      round( ccb::domains::character::get_average_skill_level( you, skill_survival ) ),
                                      you.get_dex(), you.max_quality( qual_BUTCHER, pickup_range ) ) > 0;
        }
        target->erase_var( butcher_progress_var( action ) );
        target->erase_var( butcher_progress_time_var() );
        bool remove_corpse = !*result;
        if( *result ) {
            switch( action ) {
                case butcher_type::QUARTER:
                    target->set_flag( flag_QUARTERED );
                    target->set_flag( flag_SKINNED );
                    break;
                case butcher_type::FIELD_DRESS:
                    target->set_flag( field_dress_success ? flag_FIELD_DRESS : flag_FIELD_DRESS_FAILED );
                    break;
                case butcher_type::SKIN:
                    target->set_flag( flag_SKINNED );
                    break;
                case butcher_type::BLEED:
                    target->set_flag( flag_BLED );
                    break;
                default:
                    remove_corpse = true;
                    break;
            }
        }
        for( butchery_product &product : products ) {
            item &value = ccb::domains::maps::add_item_unprocessed(
                              here, product.position, std::move( product.value ), product.collect_liquid );
            if( value.is_null() ) {
                continue;
            }
            item_location location( map_cursor( here, product.position ), &value );
            if( activity_helpers::activity_item_owned_by( *location, owner ) ) {
                claimed.push_back( location );
                you.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( location );
            }
            if( product.collect_liquid ) {
                blood.push_back( location );
            } else {
                placed.push_back( { location, product.direct_placement } );
            }
        }
        if( remove_corpse ) {
            target.remove_item();
        }
        return true;
    }, nullptr );

    if( !tx.commit().ok ) {
        on_abort();
        return {};
    }
    return blood;
}

std::vector<item_location> destroy_the_carcass( const butchery_data &bd, Character &you )
{
    ccb::sim::WorldRuntime *const wr = you.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const auto generation = you.mind().activity.identity_generation();
    const auto origin = you.pos_abs();
    item_location target = bd.corpse;
    if( !lifetime || !accessible_butchery_corpse( you, target ) ||
        !butcher_action_applicable( you, *target, bd.b_type ) ) {
        return {};
    }
    const item original( *target );
    const std::string original_state = serialize( *target );
    const item_source source = capture_item_source( you, target );
    const auto corpse_pos = target.pos_bub( here );
    const butcher_type action = bd.b_type;
    const mtype *corpse = ccb::domains::items::get_mtype( original );
    const auto continuing = [&]() {
        return lifetime && context && you.mind().activity.identity_generation() == generation &&
               you.pos_abs() == origin;
    };

    std::optional<bool> result = true;
    bool field_dress_success = false;
    std::vector<item_location> claimed;
    const character_id owner = you.getID();
    const on_out_of_scope retire_claims( [&]() {
        if( !lifetime ) {
            for( item_location &location : claimed ) {
                if( location && activity_helpers::activity_item_owned_by( *location, owner ) ) {
                    activity_helpers::clear_activity_item( *location );
                }
            }
        }
    } );
    std::vector<placed_butchery_product> placed;
    bool commit_failed = false;
    std::vector<item_location> blood = collect_carcass_products_and_commit(
                                           bd, you, here, source, target, original, original_state,
    action, owner, continuing, [&]() {
        commit_failed = true;
    }, placed, claimed, result, field_dress_success );
    if( commit_failed ) {
        return {};
    }
    if( !continuing() ||
        !transfer_placed_butchery_products( here, you, lifetime, owner, continuing, placed, claimed ) ) {
        return blood;
    }
    finish_butchery_splatter_and_report(
        here, you, corpse, corpse_pos, action, *result, field_dress_success, continuing );
    return blood;
}

bool butcher_action_applicable( Character &you, const item &corpse_item,
                                const butcher_type action )
{
    const mtype *corpse = ccb::domains::items::get_mtype( corpse_item );
    if( !corpse || action < butcher_type::BLEED || action >= butcher_type::NUM_TYPES ) {
        return false;
    }
    if( corpse_item.has_flag( flag_FROZEN ) ) {
        if( action == butcher_type::BLEED || action == butcher_type::DISSECT ||
            action == butcher_type::FIELD_DRESS || action == butcher_type::SKIN ||
            you.max_quality( qual_SAW_M, pickup_range ) < 1 ) {
            return false;
        }
    }
    const bool field_dressed = corpse_item.has_flag( flag_FIELD_DRESS ) ||
                               corpse_item.has_flag( flag_FIELD_DRESS_FAILED );
    const bool quartered = corpse_item.has_flag( flag_QUARTERED );
    switch( action ) {
        case butcher_type::FIELD_DRESS:
            if( field_dressed || quartered || !corpse->harvest->has_entry_type( harvest_drop_offal ) ) {
                return false;
            }
            break;
        case butcher_type::SKIN:
            if( corpse_item.has_flag( flag_SKINNED ) ||
                !corpse->harvest->has_entry_type( harvest_drop_skin ) ) {
                return false;
            }
            break;
        case butcher_type::BLEED:
            if( field_dressed || quartered || corpse_item.has_flag( flag_BLED ) ||
                corpse->bleed_rate <= 0 || !corpse->harvest->has_entry_type( harvest_drop_blood ) ) {
                return false;
            }
            break;
        case butcher_type::QUARTER:
            if( quartered || corpse->size == creature_size::tiny ||
                ( !field_dressed && corpse->harvest->has_entry_type( harvest_drop_offal ) ) ) {
                return false;
            }
            break;
        case butcher_type::DISSECT:
            if( quartered || corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ) {
                return false;
            }
            break;
        case butcher_type::DISMEMBER:
            return true;
        default:
            break;
    }
    for( int i = 0; i < static_cast<int>( butcher_type::NUM_TYPES ); ++i ) {
        const butcher_type other = static_cast<butcher_type>( i );
        if( butcher_get_progress( corpse_item, other ) > 0 &&
            butcher_time_to_cut( you, corpse_item, other ) <
            butcher_time_to_cut( you, corpse_item, action ) ) {
            return false;
        }
    }
    return true;
}

struct butcher_menu_descriptor {
    butcher_type type;
    const char *id;
    const char *title;
    char hotkey;
    const char *desc;
    bool use_fine_tool;
};

static const std::array<butcher_menu_descriptor, 8> &butcher_menu_descriptors()
{
    static const std::array<butcher_menu_descriptor, 8> table = {{
            {
                butcher_type::QUICK, "quick", translate_marker( "Quick butchery" ), 'B',
                translate_marker( "This technique is used when you are in a hurry, "
                                  "but still want to harvest something from the corpse. "
                                  " Yields are lower as you don't try to be precise, "
                                  "but it's useful if you don't want to set up a workshop.  "
                                  "Prevents zombies from raising." ),
                false
            },
            {
                butcher_type::FULL, "full", translate_marker( "Full butchery" ), 'b',
                translate_marker( "This technique is used to properly butcher a corpse, "
                                  "and requires a rope & a tree or a butchering rack, "
                                  "a flat surface (for ex. a table, a leather tarp, etc.) "
                                  "and good tools.  Yields are plentiful and varied, "
                                  "but it is time consuming." ),
                false
            },
            {
                butcher_type::FIELD_DRESS, "field_dress", translate_marker( "Field dress corpse" ), 'f',
                translate_marker( "Technique that involves removing internal organs and "
                                  "viscera to protect the corpse from rotting from inside.  "
                                  "Yields internal organs.  Carcass will be lighter and will "
                                  "stay fresh longer.  Can be combined with other methods for "
                                  "better effects." ),
                false
            },
            {
                butcher_type::SKIN, "skin", translate_marker( "Skin corpse" ), 's',
                translate_marker( "Skinning a corpse is an involved and careful process that "
                                  "usually takes some time.  You need skill and an appropriately "
                                  "sharp and precise knife to do a good job.  Some corpses are "
                                  "too small to yield a full-sized hide and will instead produce "
                                  "scraps that can be used in other ways." ),
                false
            },
            {
                butcher_type::BLEED, "bleed", translate_marker( "Bleed corpse" ), 'e',
                translate_marker( "Bleeding involves severing the carotid arteries and jugular "
                                  "veins, or the blood vessels from which they arise.  "
                                  "You need skill and an appropriately sharp and precise knife "
                                  "to do a good job." ),
                false
            },
            {
                butcher_type::QUARTER, "quarter", translate_marker( "Quarter corpse" ), 'q',
                translate_marker( "By quartering a previously field dressed corpse you will "
                                  "acquire four parts with reduced weight and volume.  It "
                                  "may help in transporting large game.  This action destroys "
                                  "skin, hide, pelt, etc., so don't use it if you want to "
                                  "harvest them later." ),
                false
            },
            {
                butcher_type::DISMEMBER, "dismember", translate_marker( "Dismember corpse" ), 'm',
                translate_marker( "If you're aiming to just destroy a body outright and don't "
                                  "care about harvesting it, dismembering it will hack it apart "
                                  "in a very short amount of time but yields little to no usable flesh." ),
                false
            },
            {
                butcher_type::DISSECT, "dissect", translate_marker( "Dissect corpse" ), 'd',
                translate_marker( "By careful dissection of the corpse, you will examine it for "
                                  "possible bionic implants, or discrete organs and harvest them "
                                  "if possible.  Requires scalpel-grade cutting tools, ruins "
                                  "corpse, and consumes a lot of time.  Your medical knowledge "
                                  "is most useful here." ),
                true
            }
        }
    };
    return table;
}

static std::string build_dissect_wp_hint( const Character &player_character,
        const std::vector<map_stack::iterator> &corpses, const int index )
{
    if( index == -1 ) {
        return {};
    }
    const mtype *dead_mon = ccb::domains::items::get_mtype( *corpses[index] );
    if( !dead_mon || dead_mon->families.families.empty() ) {
        return {};
    }
    std::string hint = std::string( "\n\n" ) + _( "Dissecting may yield knowledge of:" );
    for( const weakpoint_family &wf : dead_mon->families.families ) {
        std::string prof_status;
        if( !ccb::domains::character::has_prof_prereqs( player_character, wf.proficiency ) ) {
            prof_status += colorize( string_format( " (%s)", _( "missing proficiencies" ) ), c_red );
        } else if( player_character.has_proficiency( wf.proficiency ) ) {
            prof_status += colorize( string_format( " (%s)", _( "already known" ) ), c_dark_gray );
        }
        hint += string_format( "\n  %s%s", wf.proficiency->name(), prof_status );
    }
    return hint;
}

// Butchery sub-menu and time calculation
std::optional<butcher_type> butcher_submenu( Character &player_character,
        const std::vector<map_stack::iterator> &corpses, int index )
{
    constexpr int num_butcher_types = static_cast<int>( butcher_type::NUM_TYPES );

    std::array<time_duration, num_butcher_types> cut_times;
    std::array<int, num_butcher_types> eligible_counts = {};
    for( int bt_i = 0; bt_i < num_butcher_types; bt_i++ ) {
        const butcher_type bt = static_cast<butcher_type>( bt_i );
        int time_to_cut = 0;
        for( std::size_t i = 0; i < corpses.size(); ++i ) {
            if( index != -1 && i != static_cast<std::size_t>( index ) ) {
                continue;
            }
            const map_stack::iterator &it = corpses[i];
            if( butcher_action_applicable( player_character, *it, bt ) ) {
                ++eligible_counts[bt_i];
                const mtype &corpse = *ccb::domains::items::get_mtype( *it );
                const float factor = corpse.harvest->get_butchery_requirements().get_fastest_requirements(
                                         &player_character, player_character.crafting_inventory(),
                                         corpse.size, bt ).first;
                time_to_cut += butcher_time_to_cut( player_character, *it, bt ) * factor *
                               ( 1.0 - butcher_get_progress( *it, bt ) );
            }
        }
        cut_times[bt_i] = time_duration::from_moves( time_to_cut );
    }
    const auto cut_time = [&]( butcher_type bt ) {
        const int bt_i = static_cast<int>( bt );
        const std::string duration = to_string_clipped( player_character.world(), cut_times[bt_i] );
        if( index != -1 ) {
            return duration;
        }
        return string_format( n_gettext( "%d corpse, %s", "%d corpses, %s", eligible_counts[bt_i] ),
                              eligible_counts[bt_i], duration );
    };
    const auto progress_str = [&]( butcher_type bt ) {
        std::string result;
        if( index != -1 ) {
            const double progress = butcher_get_progress( *corpses[index], bt );
            if( progress > 0 ) {
                result = string_format( _( "%d%% complete" ), static_cast<int>( 100 * progress ) );
            }
        } else {
            for( const map_stack::iterator &it : corpses ) {
                if( butcher_get_progress( *it, bt ) > 0 &&
                    butcher_action_applicable( player_character, *it, bt ) ) {
                    result = _( "partially complete" );
                }
            }
        }
        return result.empty() ? "" : ( " " + colorize( result, c_dark_gray ) );
    };
    const bool enough_light = player_character.fine_detail_vision_mod() <= 4;
    const int factor = player_character.max_quality( qual_BUTCHER, pickup_range );
    const std::string msg_factor = factor > INT_MIN
                                   ? string_format( _( "Your best tool has <color_cyan>%d butchering</color>." ), factor )
                                   : _( "You have no butchering tool." );
    const int factor_d = player_character.max_quality( qual_CUT_FINE, pickup_range );
    const std::string msg_factor_d = factor_d > INT_MIN
                                     ? string_format( _( "Your best tool has <color_cyan>%d fine cutting</color>." ), factor_d )
                                     : _( "You have no fine cutting tool." );
    const std::string dissect_wp_hint = build_dissect_wp_hint( player_character, corpses, index );
    const std::string cannot_see = colorize( _( "can't see!" ), c_red );
    const auto time_or_disabled = [&]( butcher_type bt ) {
        if( bt == butcher_type::DISMEMBER ) {
            return cut_time( bt );
        } else if( !enough_light ) {
            return cannot_see;
        } else if( eligible_counts[static_cast<int>( bt )] == 0 ) {
            return colorize( _( "no eligible corpses" ), c_red );
        }
        return cut_time( bt );
    };

    std::vector<ccb::protocol::ChoiceOption> menu_opts;
    menu_opts.reserve( butcher_menu_descriptors().size() );
    for( const butcher_menu_descriptor &d : butcher_menu_descriptors() ) {
        const bool enabled = eligible_counts[static_cast<int>( d.type )] > 0 &&
                             ( d.type == butcher_type::DISMEMBER || enough_light );
        const std::string label = string_format( "%s (%s)", _( d.title ) + progress_str( d.type ),
                                  time_or_disabled( d.type ) );
        const std::string desc_text = d.use_fine_tool
                                      ? wrap60( string_format( "%s  %s%s", _( d.desc ), msg_factor_d, dissect_wp_hint ) )
                                      : wrap60( string_format( "%s  %s", _( d.desc ), msg_factor ) );
        menu_opts.push_back( { d.id, label, enabled, desc_text } );
    }

    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                player_character.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "butchery::choose_type", _( "Choose type of butchery:" ), std::move( menu_opts ) ) );
    if( !ans || ans->cancelled ) {
        return std::nullopt;
    }
    std::string chosen_id = ans->selected_id;
    if( chosen_id.empty() && ans->selected_index &&
        *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < butcher_menu_descriptors().size() ) {
        chosen_id = butcher_menu_descriptors()[*ans->selected_index].id;
    }
    for( const butcher_menu_descriptor &d : butcher_menu_descriptors() ) {
        if( chosen_id == d.id ) {
            return d.type;
        }
    }
    return std::nullopt;
}
