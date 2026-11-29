#include "magic.h"
#include "domains/systems/systems_internal.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "character.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "debug.h"
#include "enums.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "map.h"
#include "messages.h"
#include "npc.h"
#include "npc_attack.h"
#include "output.h"
#include "ranged.h"
#include "string_formatter.h"
#include "translations.h"

namespace ccb::internal::magic_split
{
const std::set<int> &reserved_spell_invlets()
{
    static const std::set<int> reserved = { 'I', '=', '*' };
    return reserved;
}

bool confirm_yn_or_headless( const char *source, const std::string &msg )
{
    return ccb::legacy_frontends::menus::confirm_gameplay_yn( source, msg );
}

void notify_popup_or_headless( const char *source, const std::string &msg )
{
    if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() ) {
        add_msg( m_info, "%s", msg );
    }
    ccb::legacy_frontends::menus::notify_gameplay_popup( source, msg );
}

void blood_magic( Character *you, int cost )
{
    std::vector<bodypart_id> parts;
    for( const bodypart_id &bp : you->get_all_body_parts( get_body_part_flags::only_main ) ) {
        parts.push_back( bp );
    }
    std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> options;
    options.reserve( parts.size() );
    for( size_t idx = 0; idx < parts.size(); ++idx ) {
        const bodypart_id &bp = parts[idx];
        const int hp_cur = you->get_part_hp_cur( bp );
        const std::pair<std::string, nc_color> &hp = get_hp_bar( hp_cur, you->get_part_hp_max( bp ) );
        ccb::legacy_frontends::menus::gameplay_menu_option opt(
            static_cast<int>( idx ),
            bp.id().str(),
            body_part_hp_bar_ui_text( bp ),
            hp_cur > cost,
            static_cast<int>( idx ) + 49 );
        if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() ) {
            opt.label = string_format( "%s (%s)", body_part_hp_bar_ui_text( bp ), hp.first );
        } else {
            opt.col2 = colorize( hp.first, hp.second );
        }
        options.push_back( std::move( opt ) );
    }
    ccb::legacy_frontends::menus::gameplay_menu_config cfg;
    cfg.text = _( "Choose part\nto draw blood from." );
    cfg.allow_cancel = ccb::legacy_frontends::menus::is_gameplay_prompt_headless();
    int action = ccb::legacy_frontends::menus::choose_gameplay_menu(
                     "magic::blood_magic", cfg, options );
    if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() &&
        ( action < 0 || static_cast<size_t>( action ) >= parts.size() ) ) {
        return;
    }
    while( action < 0 || static_cast<size_t>( action ) >= parts.size() ) {
        action = ccb::legacy_frontends::menus::choose_gameplay_menu(
                     "magic::blood_magic", cfg, options );
    }
    you->mod_part_hp_cur( parts[action], -cost );
    you->mod_pain( std::max( 1, cost / 3 ) );
}
} // namespace ccb::internal::magic_split

std::optional<tripoint_bub_ms> spell::select_target( Creature *source )
{
    const map &here = get_map();

    tripoint_bub_ms target = source->pos_bub();
    bool target_is_valid = false;
    if( range( *source ) > 0 && !is_valid_target( spell_target::none ) &&
        !has_flag( spell_flag::RANDOM_TARGET ) ) {
        if( Character *source_char = source->as_character();
            source_char != nullptr && source_char->capabilities().requires_prompts ) {
            int headless_tries = 0;
            do {
                std::vector<tripoint_bub_ms> trajectory = target_handler::mode_spell( *source_char, *this, true,
                    true );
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
                    if( ccb::internal::magic_split::confirm_yn_or_headless( "magic::stop_targeting",
                            _( "Stop targeting?  Time spent will be lost." ) ) ) {
                        return std::nullopt;
                    }
                    if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() && ++headless_tries >= 8 ) {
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
