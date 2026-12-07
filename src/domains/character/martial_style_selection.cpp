#include "domains/character/martial_style_selection.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/translations.h"

#include <algorithm>
#include <set>

#include "domains/character/bionics.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/json.h"
#include "domains/character/martialarts.h"
#include "activities/player_activity.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"
#include "domains/character/char_bionics_ops.h"

void martial_style_choice::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "action", static_cast<int>( action ) );
    out.member( "style", style );
    out.end_object();
}

void martial_style_choice::deserialize( const JsonObject &data )
{
    const int kind = data.get_int( "action" );
    if( kind < 0 || kind > static_cast<int>( martial_style_action::cancel ) ) {
        data.throw_error_at( "action", "Unknown martial style choice" );
    }
    action = static_cast<martial_style_action>( kind );
    data.read( "style", style, true );
}

std::vector<matype_id> available_martial_styles( const Character &who,
        std::optional<unsigned int> activating_bionic )
{
    std::set<matype_id> bio_styles;
    for( const bionic &bio : *who.body_state().my_bionics ) {
        if( ccb::domains::character::has_active_bionic( who,  bio.id ) || activating_bionic == bio.get_uid() ) {
            bio_styles.insert( bio.info().ma_styles.begin(), bio.info().ma_styles.end() );
        }
    }
    return bio_styles.empty() ? who.progression().martial_arts_data->get_known_styles( false ) :
           std::vector<matype_id>( bio_styles.begin(), bio_styles.end() );
}

bool valid_martial_style_choice( const Character &who, const martial_style_choice &choice,
                                 std::optional<unsigned int> activating_bionic )
{
    if( activating_bionic && !who.find_bionic_by_uid( *activating_bionic ) ) {
        return false;
    }
    switch( choice.action ) {
        case martial_style_action::select: {
            const auto styles = available_martial_styles( who, activating_bionic );
            return choice.style.is_valid() &&
                   std::find( styles.begin(), styles.end(), choice.style ) != styles.end();
        }
        case martial_style_action::toggle_hands_free:
        case martial_style_action::toggle_auto:
            return choice.style.str().empty();
        case martial_style_action::cancel:
            // Cancelling CQB after powering it has native activation costs.
            return activating_bionic && choice.style.str().empty();
    }
    return false;
}

bool execute_martial_style_choice( Character &who, const martial_style_choice &choice )
{
    const character_action_guard lifetime( who );
    if( !lifetime || !valid_martial_style_choice( who, choice ) ) {
        return false;
    }
    const activity_execution previous = who.mind().activity.execution();
    who.mind().activity.set_execution( activity_execution::authoritative );
    const on_out_of_scope restore_role( [&]() {
        if( lifetime ) {
            who.mind().activity.set_execution( who.mind().activity ? activity_execution::authoritative : previous );
        }
    } );
    auto &arts = *who.progression().martial_arts_data;
    switch( choice.action ) {
        case martial_style_action::select:
            arts.clear_all_effects( who );
            if( !lifetime ) {
                return false;
            }
            arts.set_style( choice.style, true );
            if( arts.auto_style ) {
                arts.remember_weapon_style( who );
            }
            arts.ma_static_effects( who );
            if( !lifetime ) {
                return false;
            }
            arts.martialart_use_message( who );
            break;
        case martial_style_action::toggle_auto:
            arts.auto_style = !arts.auto_style;
            arts.auto_select_style( who );
            break;
        case martial_style_action::toggle_hands_free:
            arts.keep_hands_free = !arts.keep_hands_free;
            break;
        case martial_style_action::cancel:
            return false;
    }
    return static_cast<bool>( lifetime );
}

std::optional<martial_style_choice> query_martial_style_choice_session(
    const Character &who, const std::optional<unsigned int> activating_bionic,
    bool *const was_cancelled )
{
    if( was_cancelled != nullptr ) {
        *was_cancelled = false;
    }
    const auto &arts = *who.progression().martial_arts_data;
    std::vector<matype_id> selectable_styles = available_martial_styles( who, activating_bionic );
    if( selectable_styles.size() > 1 ) {
        std::sort( selectable_styles.begin() + 1, selectable_styles.end(),
        []( const matype_id & a, const matype_id & b ) {
            return localized_compare( a->name.translated(), b->name.translated() );
        } );
    }
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( selectable_styles.size() + 2 );
    opts.push_back( {
        "keep_hands_free",
        arts.keep_hands_free ? _( "Keep hands free (on)" ) : _( "Keep hands free (off)" ),
        true
    } );
    opts.push_back( {
        "auto_style",
        arts.auto_style ? _( "Switch style with weapon (on)" ) : _( "Switch style with weapon (off)" ),
        true
    } );
    for( const matype_id &style_id : selectable_styles ) {
        opts.push_back( {
            style_id.str(),
            style_id->name.translated(),
            true
        } );
    }
    const std::string prompt = string_format(
                                   _( "Select a style.\nSTR: %d, DEX: %d, PER: %d, INT: %d" ),
                                   who.get_str(), who.get_dex(), who.get_per(), who.get_int() );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                who.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "martial_style::pick", prompt, std::move( opts ), true ) );
    if( ans == nullptr ) {
        return std::nullopt;
    }
    if( ans->cancelled ) {
        if( was_cancelled != nullptr ) {
            *was_cancelled = true;
        }
        return std::nullopt;
    }
    if( ans->selected_id == "keep_hands_free" || ( ans->selected_index && *ans->selected_index == 0 ) ) {
        return martial_style_choice{ martial_style_action::toggle_hands_free, matype_id() };
    }
    if( ans->selected_id == "auto_style" || ( ans->selected_index && *ans->selected_index == 1 ) ) {
        return martial_style_choice{ martial_style_action::toggle_auto, matype_id() };
    }
    if( ans->selected_index && *ans->selected_index >= 2 ) {
        const size_t style_idx = static_cast<size_t>( *ans->selected_index - 2 );
        if( style_idx < selectable_styles.size() ) {
            return martial_style_choice{ martial_style_action::select, selectable_styles[style_idx] };
        }
    }
    return std::nullopt;
}

bool character_martial_arts::pick_style( Character &you )
{
    const character_action_guard lifetime( you );
    const std::optional<martial_style_choice> choice =
        query_martial_style_choice_session( you, std::nullopt );
    if( !lifetime || !choice || !valid_martial_style_choice( you, *choice ) ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = you.world();
    if( wr != nullptr && wr->mp_hooks() != nullptr &&
        wr->mp_hooks()->is_client_mode( *wr ) &&
        wr->primary_avatar() != nullptr && &you == &wr->u() ) {
        return wr->mp_hooks()->client_select_martial_style( *wr, *choice );
    }
    return execute_martial_style_choice( you, *choice );
}
