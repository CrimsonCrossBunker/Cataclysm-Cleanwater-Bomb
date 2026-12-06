#define MP_ENABLED
#include <activity_tracker.h>
#include <body_part_set.h>
#include <bodypart.h>
#include <character_id.h>
#include <compatibility.h>
#include <craft_command.h>
#include <creature.h>
#include <damage.h>
#include <flat_set.h>
#include <global_vars.h>
#include <grab.h>
#include <item.h>
#include <item_source.h>
#include <kill_statistics.h>
#include <lua_platform_state.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <player_activity.h>
#include <pocket_type.h>
#include <point.h>
#include <ranged.h>
#include <safe_reference.h>
#include <sleep.h>
#include <subbodypart.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <visitable.h>
#include <weighted_list.h>

#include "character_split_internal.h"
#include "character_action_guard.h"
#include "domains/character/player_session_state.h"
#include "item_activation.h"
#include "item_consumption.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "addiction.h"
#include "anatomy.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bonuses.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "city.h"
#include "clone_ptr.h"
#include "color.h"
#include "combat_training.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "dialogue.h"
#include "display.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game_constants.h"
#include "init.h"
#include "inventory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_repair.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse_actor.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "lightmap.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "memorial_logger.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/world/world_runtime.h"
#ifdef MP_ENABLED
    #include "mp_client_conn.h"
    #include "mp_gamestate.h"
    #include "mp_inventory_activity.h"
#endif
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overlay_ordering.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "profession.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "scent_map.h"
#include "skill.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "submap.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_destruction_ops.h"


static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

namespace
{

struct mend_item_option {
    fault_id fault;
    std::reference_wrapper<const fault_fix> fix;
    bool doable;
    time_duration time_to_fix = 1_hours;
};

void debug_toggle_item_fault( Character &char_self, item_location &obj, bool remote )
{
    std::vector<std::pair<fault_id, bool>> opts;
    std::vector<std::string> labels;
    for( const auto &f : ccb::domains::items::faults_potential( *( obj ) ) ) {
        opts.emplace_back( f, ccb::domains::items::has_fault( *( obj ), f ) );
        labels.push_back( string_format(
                              opts.back().second ? pgettext( "fault", "Mend: %s" ) : pgettext( "fault", "Set: %s" ),
                              f.obj().name() ) );
    }
    if( opts.empty() ) {
        ccb::sim::messages::push( char_self.world(),  m_info,
                                  _( "The %s doesn't have any faults to toggle." ), obj->tname() );
        return;
    }
    std::vector<ccb::sim::prompts::PromptMenuOption> prompt_opts;
    prompt_opts.reserve( opts.size() );
    for( size_t i = 0; i < opts.size(); ++i ) {
        prompt_opts.emplace_back( static_cast<int>( i ), opts[i].first.str(), labels[i], true );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = _( "Toggle which fault?" );
    const int chosen = ccb::sim::prompts::choose_gameplay_menu(
                           "character::mend_item_debug", cfg, prompt_opts );
    if( chosen >= 0 && static_cast<size_t>( chosen ) < opts.size() && obj ) {
#ifdef MP_ENABLED
        if( remote && char_self.world() != nullptr ) {
            item_repair::mending_selection selection{ item_repair::capture_target( char_self, obj ),
                    opts[chosen].first, fault_fix_id() };
            selection.debug_toggle = true;
            selection.expected_fault = opts[chosen].second;
            cata_mp::client_start_mending( *char_self.world(), obj, std::move( selection ) );
            return;
        }
#else
        static_cast<void>( char_self );
        static_cast<void>( remote );
#endif
        if( opts[chosen].second ) {
            ccb::domains::items::remove_fault( *( obj ), opts[chosen].first );
        } else {
            ccb::domains::items::set_fault( *( obj ), opts[chosen].first, true, nullptr, true );
        }
    }
}

std::vector<ccb::sim::prompts::PromptMenuOption> build_mend_item_prompt_options(
    Character &char_self, item_location &obj, const temp_crafting_inventory &inv,
    std::vector<mend_item_option> &mending_options,
    const std::vector<item_repair::tool_option> &repair_options )
{
    std::vector<ccb::sim::prompts::PromptMenuOption> prompt_opts;
    prompt_opts.reserve( mending_options.size() + repair_options.size() );
    int idx = 0;
    constexpr int fold_width = 80;
    for( mend_item_option &opt : mending_options ) {
        const fault_fix &fix = opt.fix;
        opt.time_to_fix = item_repair::fault_repair_time( char_self, *obj, fix );
        const nc_color col = opt.doable ? c_white : c_light_gray;
        const requirement_data &reqs = fix.get_requirements();
        auto tools = reqs.get_folded_tools_list( ( &char_self ), fold_width, col, inv );
        auto comps = reqs.get_folded_components_list( ( &char_self ), fold_width, col, inv,
                     is_crafting_component );

        std::string descr = word_rewrap( ccb::domains::items::get_fault_description( *( obj.get_item() ),
                                         opt.fault ), 80 ) + "\n\n";
        for( const fault_id &fid : fix.faults_removed ) {
            if( ccb::domains::items::has_fault( *( obj ), fid ) ) {
                descr += string_format( _( "Removes fault: <color_green>%s</color>\n" ), fid->name() );
            } else {
                descr += string_format( _( "Removes fault: <color_light_gray>%s</color>\n" ), fid->name() );
            }
        }
        for( const fault_id &fid : fix.faults_added ) {
            descr += string_format( _( "Adds fault: <color_yellow>%s</color>\n" ), fid->name() );
        }
        if( fix.mod_damage < 0 ) {
            descr += string_format( _( "<color_green>Repairs</color> %d damage.\n" ),
                                    -fix.mod_damage / itype::damage_scale );
        } else if( fix.mod_damage > 0 ) {
            descr += string_format( _( "<color_red>Applies</color> %d damage.\n" ),
                                    fix.mod_damage / itype::damage_scale );
        }

        descr += string_format( _( "Time required: <color_cyan>%s</color>\n" ),
                                to_string_approx( char_self.world(), opt.time_to_fix ) );
        if( fix.skills.empty() ) {
            descr += string_format( _( "Skills: <color_cyan>none</color>\n" ) );
        } else {
            descr += string_format( _( "Skills: %s\n" ), enumerate_as_string(
            fix.skills.begin(), fix.skills.end(), [&char_self]( const std::pair<skill_id, int> &sk ) {
                if( ccb::domains::character::get_greater_skill_or_knowledge_level( char_self, sk.first ) >= sk.second ) {
                    return string_format( pgettext( "skill requirement",
                                                    //~ %1$s: skill name, %2$s: current skill level, %3$s: required skill level
                                                    "<color_cyan>%1$s</color> <color_green>(%2$d/%3$d)</color>" ),
                                          sk.first->name(),
                                          static_cast<int>( ccb::domains::character::get_greater_skill_or_knowledge_level( char_self, sk.first ) ),
                                          sk.second );
                } else {
                    return string_format( pgettext( "skill requirement",
                                                    //~ %1$s: skill name, %2$s: current skill level, %3$s: required skill level
                                                    "<color_cyan>%1$s</color> <color_red>(%2$d/%3$d)</color>" ),
                                          sk.first->name(),
                                          static_cast<int>( ccb::domains::character::get_greater_skill_or_knowledge_level( char_self, sk.first ) ),
                                          sk.second );
                }
            } ) );
        }

        for( const std::string &line : tools ) {
            descr += line + "\n";
        }
        for( const std::string &line : comps ) {
            descr += line + "\n";
        }
        prompt_opts.emplace_back(
            idx++, fix.id.str(), fix.name.translated(), true, -1,
            colorize( descr, col ) );
    }
    for( const item_repair::tool_option &opt : repair_options ) {
        const auto [success, damage] = opt.actor->repair_chance( char_self, *obj,
                                       repair_item_actor::RT_REPAIR );
        std::string descr = string_format( _( "Repair ordinary damage; no fault is required.\n"
                                              "Skill: %s\nTime per attempt: %s\n"
                                              "Success chance: %.1f%%\nDamage chance: %.1f%%\n" ),
                                           opt.actor->used_skill->name(),
                                           to_string_approx( char_self.world(),
                                               time_duration::from_moves( opt.actor->move_cost ) ),
                                           success * 100, damage * 100 );
        descr += string_format( _( "Repair materials: %s\n" ), enumerate_as_string(
        opt.actor->get_valid_repair_materials( *obj ), []( const itype_id & id ) {
            return item::nname( id );
        }, enumeration_conjunction::or_ ) );
        if( !opt.available ) {
            descr += _( "The tool or required materials are currently unavailable.\n" );
        }
        prompt_opts.emplace_back(
            idx++,
            opt.tool ? opt.tool->typeId().str() : std::string( "repair" ),
            string_format( _( "Repair damage using %s" ), opt.tool->tname() ),
            true, -1, colorize( descr, opt.available ? c_white : c_light_gray ) );
    }
    return prompt_opts;
}

} // namespace

void ccb::domains::character::mend_item( Character &char_self,  item_location &&obj, bool interactive )
{
    if( !obj ) {
        return;
    }
#ifdef MP_ENABLED
    const ccb::sim::WorldRuntime *const wr = char_self.world();
    const bool remote = wr != nullptr && wr->multiplayer_session() != nullptr &&
                        cata_mp::is_client_mode( *wr->multiplayer_session() ) &&
                        wr->primary_avatar() != nullptr && &char_self == &wr->u();
#else
    const bool remote = false;
#endif
    if( char_self.has_trait( trait_DEBUG_HS ) ) {
        debug_toggle_item_fault( char_self, obj, remote );
        return;
    }

    const temp_crafting_inventory &inv = char_self.crafting_inventory();

    std::vector<mend_item_option> mending_options;
    for( const fault_id &f : obj->faults ) {
        for( const fault_fix_id &fix_id : f->get_fixes() ) {
            const fault_fix &fix = *fix_id;
            mending_options.push_back( { f, fix, item_repair::can_mend_fault( char_self, fix ) } );
        }
    }

    const std::vector<item_repair::tool_option> repair_options = item_repair::tools_for( char_self,
            obj );
    if( mending_options.empty() && repair_options.empty() ) {
        if( interactive ) {
            ccb::sim::messages::push( char_self.world(),  m_info,
                                      _( "No repair method is currently available for the %s." ), obj->tname() );
            if( obj->damage() > obj->degradation() ) {
                const std::set<itype_id> &rep = ccb::domains::items::repaired_with( *( obj ) );
                if( rep.empty() ) {
                    ccb::sim::messages::push( char_self.world(),  m_info,
                                              _( "It is damaged, but cannot be repaired." ) );
                } else {
                    const std::string repair_tools =
                    enumerate_as_string( rep.begin(), rep.end(), []( const itype_id & e ) {
                        return item::nname( e );
                    }, enumeration_conjunction::or_ );

                    ccb::sim::messages::push( char_self.world(),  m_info,
                                              _( "It is damaged, and could be repaired with %s.  "
                                                 "%s to use one of those items." ),
                                              repair_tools, press_x( ACTION_USE ) );
                }
            }
        }
        return;
    }

    int sel = 0;
    if( interactive ) {
        const std::string title = string_format( _( "Repair: %s" ), obj->tname() );
        const size_t total_opts = mending_options.size() + repair_options.size();
        const std::vector<ccb::sim::prompts::PromptMenuOption> prompt_opts =
            build_mend_item_prompt_options( char_self, obj, inv, mending_options, repair_options );
        ccb::sim::prompts::PromptMenuConfig cfg;
        cfg.title = title;
        cfg.desc_enabled = true;
        const int chosen = ccb::sim::prompts::choose_gameplay_menu(
                               "character::mend_item", cfg, prompt_opts );
        if( chosen < 0 || static_cast<size_t>( chosen ) >= total_opts ) {
            ccb::sim::messages::push( char_self.world(),  _( "Never mind." ) );
            return;
        }
        sel = chosen;
    } else if( mending_options.empty() ) {
        const auto available = std::find_if( repair_options.begin(), repair_options.end(),
        []( const item_repair::tool_option & opt ) {
            return opt.available;
        } );
        if( available == repair_options.end() ) {
            return;
        }
        sel = static_cast<int>( std::distance( repair_options.begin(), available ) );
    }

    if( !obj ) {
        return;
    }
    if( sel >= static_cast<int>( mending_options.size() ) ) {
        item_repair::start( char_self, obj, repair_options[sel - mending_options.size()] );
        return;
    }

    if( sel >= 0 ) {
        const mend_item_option &opt = mending_options[sel];
        if( !opt.doable ) {
            if( interactive ) {
                ccb::sim::messages::push( char_self.world(),  m_info,
                                          _( "You are currently unable to mend the %s this way." ), obj->tname() );
            }
            return;
        }

        const fault_fix &fix = opt.fix;
#ifdef MP_ENABLED
        if( remote && char_self.world() != nullptr ) {
            cata_mp::client_start_mending( *char_self.world(), obj,
                                           { item_repair::capture_target( char_self, obj ),
                                             opt.fault, fix.id
                                           } );
            return;
        }
#endif
        char_self.assign_activity( mend_item_activity_actor( opt.time_to_fix, obj, opt.fault, fix.id ) );
    }
}


