#include "domains/systems/magic.h"
#include "domains/systems/systems_internal.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_attack.h"
#include "domains/systems/output_text.h"
#include "domains/combat/ranged.h"
#include "domains/systems/translations.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace ccb::internal::magic_split
{
const std::set<int> &reserved_spell_invlets()
{
    static const std::set<int> reserved = { 'I', '=', '*' };
    return reserved;
}

void blood_magic( Character *you, int cost )
{
    std::vector<bodypart_id> parts;
    for( const bodypart_id &bp : you->get_all_body_parts( get_body_part_flags::only_main ) ) {
        parts.push_back( bp );
    }
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.reserve( parts.size() );
    for( size_t idx = 0; idx < parts.size(); ++idx ) {
        const bodypart_id &bp = parts[idx];
        const int hp_cur = you->get_part_hp_cur( bp );
        const std::pair<std::string, nc_color> &hp = get_hp_bar( hp_cur, you->get_part_hp_max( bp ) );
        ccb::sim::prompts::PromptMenuOption opt(
            static_cast<int>( idx ),
            bp.id().str(),
            body_part_hp_bar_ui_text( bp ),
            hp_cur > cost,
            static_cast<int>( idx ) + 49 );
        opt.col2 = colorize( hp.first, hp.second );
        options.push_back( std::move( opt ) );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = _( "Choose part\nto draw blood from." );
    cfg.allow_cancel = false;
    const int action = ccb::sim::prompts::choose_gameplay_menu(
                           "magic::blood_magic", cfg, options );
    if( action < 0 || static_cast<size_t>( action ) >= parts.size() ) {
        return;
    }
    you->mod_part_hp_cur( parts[action], -cost );
    you->mod_pain( std::max( 1, cost / 3 ) );
}
} // namespace ccb::internal::magic_split

std::optional<tripoint_bub_ms> spell::select_target( Creature *source )
{
    ccb::sim::WorldRuntime *const wr = source != nullptr ? source->world() : nullptr;
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();

    tripoint_bub_ms target = source->pos_bub();
    bool target_is_valid = false;
    if( range( *source ) > 0 && !is_valid_target( spell_target::none ) &&
        !has_flag( spell_flag::RANDOM_TARGET ) ) {
        if( Character *source_char = source->as_character();
            source_char != nullptr && wr->primary_avatar() != nullptr &&
            source_char == &wr->u() ) {
            int retry_tries = 0;
            do {
                std::vector<tripoint_bub_ms> trajectory = target_handler::mode_spell( *source_char, *this, true,
                    true );
                const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( wr );
                if( cs != nullptr && cs->has_pending_choice() ) {
                    return std::nullopt;
                }
                if( !trajectory.empty() ) {
                    target = trajectory.back();
                    target_is_valid = is_valid_target( *source_char, target );
                    if( !( is_valid_target( spell_target::ground ) || source_char->sees( here, target ) ) ) {
                        target_is_valid = false;
                    }
                } else {
                    target_is_valid = false;
                }
                if( !target_is_valid ) {
                    const std::optional<ccb::protocol::ChoiceAnswer> stop_ans =
                        ccb::sim::ChoiceSession::consume_active(
                            wr, ccb::protocol::ChoiceSpec::confirm(
                                "magic::stop_targeting",
                                _( "Stop targeting?  Time spent will be lost." ) ) );
                    if( !stop_ans || stop_ans->confirmed || stop_ans->cancelled ||
                        ++retry_tries >= 8 ) {
                        return std::nullopt;
                    }
                }
            } while( !target_is_valid );
        } else if( npc *source_npc_ptr = source->as_npc() ) {
            npc &source_npc = *source_npc_ptr;
            npc_attack_spell npc_spell( id() );
            // recalculate effectiveness because it's been a few turns since the npc started casting.
            const npc_attack_rating effectiveness = npc_spell.evaluate( source_npc,
                source_npc.mind().last_target.lock().get() );
            if( effectiveness < 0 ) {
                add_msg_debug( debugmode::debug_filter::DF_NPC, "%s cancels casting %s, target lost",
                               source_npc.disp_name(), name() );
                return std::nullopt;
            } else {
                target = effectiveness.target();
            }
        } // TODO: move monster spell attack targeting here
    } else if( has_flag( spell_flag::RANDOM_TARGET ) ) {
        const std::optional<tripoint_bub_ms> target_ = random_valid_target( *source, source->pos_bub() );
        if( !target_ ) {
            if( !type->description.empty() ) {
                source->add_msg_if_player( game_message_params{ m_bad, gmf_bypass_cooldown },
                                           _( "You can't find a suitable target." ) );
            }
            return std::nullopt;
        }
        target = *target_;
    }
    return target;
}

int spell_type::get_difficulty( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return difficulty.evaluate( d );
}

int spell::get_difficulty( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return type->difficulty.evaluate( d ) + temp_difficulty_adjustment;
}

mod_id spell::get_src() const
{
    return type->src_mod;
}
