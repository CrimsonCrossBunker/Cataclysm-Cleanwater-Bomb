#include "activities/activity_tracker.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_id.h"
#include "domains/systems/compatibility.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/global_vars.h"
#include "domains/movement/grab.h"
#include <item.h>
#include "domains/items/item_source.h"
#include "domains/combat/kill_statistics.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/safe_reference.h"
#include "domains/character/sleep.h"
#include "domains/character/subbodypart.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/systems/weighted_list.h"

#include "domains/character/character_split_internal.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/player_session_state.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"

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

#include "domains/game/action.h"
#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/color.h"
#include "domains/combat/combat_training.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/game/init.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/map/lightmap.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overlay_ordering.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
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
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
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

std::vector<ccb::protocol::ChoiceOption> build_mend_item_prompt_options(
    Character &char_self, item_location &obj, const temp_crafting_inventory &inv,
    std::vector<mend_item_option> &mending_options,
    const std::vector<item_repair::tool_option> &repair_options )
{
    (void)inv;
    std::vector<ccb::protocol::ChoiceOption> prompt_opts;
    prompt_opts.reserve( mending_options.size() + repair_options.size() );
    for( mend_item_option &opt : mending_options ) {
        const fault_fix &fix = opt.fix;
        opt.time_to_fix = item_repair::fault_repair_time( char_self, *obj, fix );
        prompt_opts.push_back( { fix.id.str(), fix.name.translated(), true } );
    }
    for( const item_repair::tool_option &opt : repair_options ) {
        prompt_opts.push_back( {
            opt.tool ? opt.tool->typeId().str() : std::string( "repair" ),
            string_format( _( "Repair damage using %s" ), opt.tool->tname() ),
            true
        } );
    }
    return prompt_opts;
}

} // namespace

void ccb::domains::character::mend_item( Character &char_self,  item_location &&obj, bool interactive )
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
            char_self.world()->mp_hooks()->client_start_mending( *char_self.world(), obj,
                    { item_repair::capture_target( char_self, obj ),
                      opt.fault, fix.id
                    } );
            return;
        }
        char_self.assign_activity( mend_item_activity_actor( opt.time_to_fix, obj, opt.fault, fix.id ) );
    }
}


