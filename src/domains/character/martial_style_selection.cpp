#include "domains/character/martial_style_selection.h"
#include "sim/prompts/session_prompt_port.h"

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

bool character_martial_arts::pick_style( Character &you )
{
    const character_action_guard lifetime( you );
    const std::optional<ccb::sim::prompts::MartialStyleChoiceDto> dto =
        ccb::sim::prompts::query_martial_style_choice_dto( you, std::nullopt );
    const std::optional<martial_style_choice> choice =
        dto.has_value()
        ? std::make_optional( martial_style_choice{
              static_cast<martial_style_action>( dto->action ),
              matype_id( dto->style_id ) } )
        : std::nullopt;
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
