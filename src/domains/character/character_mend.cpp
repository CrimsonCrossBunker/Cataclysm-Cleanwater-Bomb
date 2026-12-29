#include "activities/activity_tracker.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/movement/grab.h"
#include <item.h>
#include "domains/items/item_source.h"
#include "activities/player_activity.h"
#include "domains/combat/ranged.h"
#include "domains/character/sleep.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"

#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/player_session_state.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor.h"
#include "activities/actor_defs_tools_medical.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/game/init.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/character/morale.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"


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
    std::vector<ccb::protocol::ChoiceOption> prompt_opts;
    prompt_opts.reserve( opts.size() );
    for( size_t i = 0; i < opts.size(); ++i ) {
        prompt_opts.push_back( { opts[i].first.str(), labels[i], true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                char_self.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "character::mend_item_debug", _( "Toggle which fault?" ),
                    std::move( prompt_opts ), true ) );
    if( ans != nullptr && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < opts.size() && obj ) {
        const size_t chosen = static_cast<size_t>( *ans->selected_index );
        if( remote && char_self.world() != nullptr && char_self.world()->mp_hooks() != nullptr ) {
            item_repair::mending_selection selection{ item_repair::capture_target( char_self, obj ),
                    opts[chosen].first, fault_fix_id() };
            selection.debug_toggle = true;
            selection.expected_fault = opts[chosen].second;
            char_self.world()->mp_hooks()->client_start_mending(
                *char_self.world(), obj, std::move( selection ) );
            return;
        }
        if( opts[chosen].second ) {
            ccb::domains::items::remove_fault( *( obj ), opts[chosen].first );
        } else {
            ccb::domains::items::set_fault( *( obj ), opts[chosen].first, true, nullptr, true );
        }
    }
}

std::string build_fault_fix_description( const Character &char_self, const item &obj,
        const temp_crafting_inventory &inv, const mend_item_option &opt )
{
    constexpr int fold_width = 80;
    const fault_fix &fix = opt.fix;
    const nc_color col = opt.doable ? c_white : c_light_gray;
    const requirement_data &reqs = fix.get_requirements();
    const std::vector<std::string> tools =
        reqs.get_folded_tools_list( &char_self, fold_width, col, inv );
    const std::vector<std::string> comps = reqs.get_folded_components_list(
            &char_self, fold_width, col, inv, is_crafting_component );

    const std::string raw_fault_desc = ccb::domains::items::get_fault_description( obj, opt.fault );
    std::string descr = word_rewrap( raw_fault_desc, fold_width ) + "\n\n";
    for( const fault_id &fid : fix.faults_removed ) {
        if( ccb::domains::items::has_fault( obj, fid ) ) {
            descr += string_format( _( "Removes fault: <color_green>%s</color>\n" ), fid->name() );
        } else {
            descr += string_format( _( "Removes fault: <color_light_gray>%s</color>\n" ),
                                    fid->name() );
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
        descr += _( "Skills: <color_cyan>none</color>\n" );
    } else {
        std::vector<std::string> skill_parts;
        skill_parts.reserve( fix.skills.size() );
        for( const std::pair<const skill_id, int> &sk : fix.skills ) {
            const int cur = static_cast<int>(
                                ccb::domains::character::get_greater_skill_or_knowledge_level(
                                    char_self, sk.first ) );
            const char *fmt = cur >= sk.second ?
                              pgettext( "skill requirement",
                                        "<color_cyan>%1$s</color> <color_green>(%2$d/%3$d)</color>" ) :
                              pgettext( "skill requirement",
                                        "<color_cyan>%1$s</color> <color_red>(%2$d/%3$d)</color>" );
            skill_parts.push_back( string_format( fmt, sk.first->name(), cur, sk.second ) );
        }
        descr += string_format( _( "Skills: %s\n" ), enumerate_as_string( skill_parts ) );
    }

    for( const std::string &line : tools ) {
        descr += line + "\n";
    }
    for( const std::string &line : comps ) {
        descr += line + "\n";
    }
    return colorize( descr, col );
}

std::string build_repair_tool_description( const Character &char_self, const item &obj,
        const item_repair::tool_option &opt )
{
    const std::pair<float, float> chances =
        opt.actor->repair_chance( char_self, obj, repair_item_actor::RT_REPAIR );
    const time_duration attempt_time = time_duration::from_moves( opt.actor->move_cost );
    std::string descr = string_format(
                            _( "Repair ordinary damage; no fault is required.\n"
                               "Skill: %s\nTime per attempt: %s\n"
                               "Success chance: %.1f%%\nDamage chance: %.1f%%\n" ),
                            opt.actor->used_skill->name(),
                            to_string_approx( char_self.world(), attempt_time ),
                            chances.first * 100.0f, chances.second * 100.0f );
    std::vector<std::string> mat_names;
    const std::set<itype_id> mats = opt.actor->get_valid_repair_materials( obj );
    mat_names.reserve( mats.size() );
    for( const itype_id &id : mats ) {
        mat_names.push_back( item::nname( id ) );
    }
    descr += string_format(
                 _( "Repair materials: %s\n" ),
                 enumerate_as_string( mat_names, enumeration_conjunction::or_ ) );
    if( !opt.available ) {
        descr += _( "The tool or required materials are currently unavailable.\n" );
    }
    return colorize( descr, opt.available ? c_white : c_light_gray );
}

std::vector<ccb::protocol::ChoiceOption> build_mend_item_prompt_options(
    Character &char_self, item_location &obj, const temp_crafting_inventory &inv,
    std::vector<mend_item_option> &mending_options,
    const std::vector<item_repair::tool_option> &repair_options )
{
    std::vector<ccb::protocol::ChoiceOption> prompt_opts;
    prompt_opts.reserve( mending_options.size() + repair_options.size() );
    for( mend_item_option &opt : mending_options ) {
        const fault_fix &fix = opt.fix;
        opt.time_to_fix = item_repair::fault_repair_time( char_self, *obj, fix );
        const std::string label = opt.doable ?
                                  fix.name.translated() :
                                  colorize( fix.name.translated(), c_light_gray );
        const std::string descr = build_fault_fix_description( char_self, *obj, inv, opt );
        prompt_opts.push_back( { fix.id.str(), label, true, descr } );
    }
    for( const item_repair::tool_option &opt : repair_options ) {
        const std::string base_label =
            string_format( _( "Repair damage using %s" ), opt.tool->tname() );
        const std::string label = opt.available ?
                                  base_label :
                                  colorize( base_label, c_light_gray );
        const std::string descr = build_repair_tool_description( char_self, *obj, opt );
        prompt_opts.push_back( {
            opt.tool ? opt.tool->typeId().str() : std::string( "repair" ),
            label, true, descr
        } );
    }
    return prompt_opts;
}

} // namespace

void ccb::domains::character::mend_item( Character &char_self,  item_location &&obj,
        bool interactive )
{
    if( !obj ) {
        return;
    }
    const ccb::sim::WorldRuntime *const wr = char_self.world();
    const bool remote = wr != nullptr && wr->mp_hooks() != nullptr &&
                        wr->mp_hooks()->is_client_mode( *wr ) &&
                        wr->primary_avatar() != nullptr && &char_self == &wr->u();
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
        std::vector<ccb::protocol::ChoiceOption> prompt_opts =
            build_mend_item_prompt_options( char_self, obj, inv, mending_options, repair_options );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    char_self.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "character::mend_item", title, std::move( prompt_opts ), true ) );
        if( ans == nullptr || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
            static_cast<size_t>( *ans->selected_index ) >= total_opts ) {
            if( ans != nullptr || ccb::sim::active_choice_session( char_self.world() ) == nullptr ) {
                ccb::sim::messages::push( char_self.world(), _( "Never mind." ) );
            }
            return;
        }
        sel = *ans->selected_index;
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
        if( remote && char_self.world() != nullptr && char_self.world()->mp_hooks() != nullptr ) {
            char_self.world()->mp_hooks()->client_start_mending( *char_self.world(), obj, {
                item_repair::capture_target( char_self, obj ),
                opt.fault, fix.id
            } );
            return;
        }
        char_self.assign_activity( mend_item_activity_actor( opt.time_to_fix, obj, opt.fault, fix.id ) );
    }
}


