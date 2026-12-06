#include "domains/vehicles/radio_car_control.h"
#include "sim/world/choice_session.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_heating.h"

#include "domains/items/item_activation.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/tool_activity_target.h"

#include "domains/systems/clone_ptr.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "activities/hacksaw_activity.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/combat/teleport.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character *who )
{
    if( who != nullptr && who->world() != nullptr && who->world()->active_map_context() != nullptr ) {
        return who->world()->current_map();
    }
    throw std::logic_error( "iuse character has no bound WorldRuntime map context" );
}
} // namespace

static const itype_id itype_splinter( "splinter" );
static const itype_id itype_stick( "stick" );
static const quality_id qual_GLARE( "GLARE" );
static const skill_id skill_firstaid( "firstaid" );
static const skill_id skill_mechanics( "mechanics" );


std::optional<int> iuse::pack_cbm( Character *p, item *it, const tripoint_bub_ms & )
{
    item_location bionic;
    {
        const auto cbm_filter = []( const item & e ) {
            return ccb::domains::items::is_bionic( e ) && e.has_flag( flag_NO_PACKED );
        };
        map &here = target_map( p );
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && cbm_filter( *cand ) ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), pickup_range ) ) {
            for( item &map_it : here.i_at( pos ) ) {
                if( cbm_filter( map_it ) ) {
                    opts.push_back( { std::to_string( candidates.size() ), map_it.tname(), true } );
                    candidates.emplace_back( map_cursor( here, pos ), &map_it );
                }
            }
        }
        if( candidates.empty() ) {
            p->add_msg_if_player( m_info, _( "You don't have any CBMs." ) );
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                here.world(),
            ccb::protocol::ChoiceSpec::select_one(
                "iuse::pack_cbm", _( "Choose CBM to pack" ), std::move( opts ) ) );
        if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
            bionic = candidates[*ans->selected_index];
        }
    }

    if( !bionic ) {
        return std::nullopt;
    }
    if( !bionic.get_item()->faults.empty() ) {
        const std::string prompt_msg =
            _( "This CBM is faulty.  You should mend it first.  Do you want to try?" );
        const ccb::protocol::ChoiceAnswer *const mend_ans = ccb::sim::ChoiceSession::query_active(
                p->world(),
            ccb::protocol::ChoiceSpec::confirm( "iuse::pack_cbm_mend", prompt_msg ) );
        if( mend_ans && !mend_ans->cancelled && mend_ans->confirmed ) {
            ccb::domains::character::mend_item( *(p),  std::move( bionic ) );
        }
        return 0;
    }

    const int success = round( p->get_skill_level( skill_firstaid ) ) - ccb::sim::random::range( (
                            p != nullptr ? p->world() : nullptr ),  0, 6 );
    if( success > 0 ) {
        p->add_msg_if_player( m_good, _( "You carefully prepare the CBM for sterilization." ) );
        bionic.get_item()->unset_flag( flag_NO_PACKED );
    } else {
        p->add_msg_if_player( m_bad, _( "You fail to properly prepare the CBM." ) );
    }

    std::vector<item_comp> comps;
    comps.emplace_back( it->typeId(), 1 );
    p->consume_items( comps, 1, is_crafting_component );

    return 0;
}

std::optional<int> iuse::pack_item( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p ) {
        debugmsg( "%s called action pack_item that requires character but no character is present",
                  it->typeId().str() );
        return std::nullopt;
    }
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }

    if( p->is_worn( *it ) ) {
        p->add_msg_if_player( m_info, _( "You can't pack your %s until you take it off." ),
                              it->tname() );
        return std::nullopt;
    } else { // Turning it off
        std::string oname = it->typeId().str();
        if( string_ends_with( oname, "_on" ) ) {
            oname.erase( oname.length() - 3, 3 );
        } else {
            debugmsg( "no item type to turn it into (%s)!", oname );
            return std::nullopt;
        }
        p->mod_moves( -to_moves<int>( 10_seconds ) );
        p->add_msg_if_player( _( "You pack your %s for storage." ), it->tname() );
        it->convert( itype_id( oname ), p ).active = false;
    }
    return 0;
}

std::optional<int> iuse::lumber( Character *who, item *tool, const tripoint_bub_ms & )
{
    if( !who || !tool || !( who->world() != nullptr && who == &who->world()->player() ) ||
        ccb::domains::character::cant_do_mounted( *( who ) ) ) {
        return std::nullopt;
    }
    const auto reference = tool->get_safe_reference();
    item_activation_choices choices;
    if( !query_lumber_choices( *who, choices ) || !reference ) {
        return std::nullopt;
    }
    return start_plank_work( *who, locate_cutting_tool( *who, *reference ), *choices.lumber ) ?
           std::optional<int>( 1 ) : std::nullopt;
}

static std::optional<int> use_chopping_tool( Character *who, item *tool,
        const tripoint_bub_ms &position, adjacent_tool_action action )
{
    if( !who || !tool || ccb::domains::character::cant_do_mounted( *(who) ) ) {
        return std::nullopt;
    }
    map &here = target_map( who );
    ccb::sim::WorldRuntime *const world = here.world();
    const bool authority = who->mind().activity.execution() == activity_execution::authoritative;
    if( !authority && !( who == &world->player() ) ) {
        return std::nullopt;
    }
    const auto target = authority ? std::make_optional( here.get_abs( position ) ) :
                        query_adjacent_tool_target( action, *who, here, *tool );
    if( !target || !valid_adjacent_tool_target( action, *who, here, *tool, *target ) ||
        ( !authority && action == adjacent_tool_action::tree &&
          !ccb::domains::game::warn_player_maybe_anger_local_faction( *world, true ) ) ) {
        return std::nullopt;
    }
    return start_chopping_work( *who, locate_cutting_tool( *who, *tool ), *target ) ?
           std::optional<int>( 1 ) : std::nullopt;
}

std::optional<int> iuse::chop_tree( Character *who, item *tool, const tripoint_bub_ms &position )
{
    return use_chopping_tool( who, tool, position, adjacent_tool_action::tree );
}

std::optional<int> iuse::chop_logs( Character *who, item *tool, const tripoint_bub_ms &position )
{
    return use_chopping_tool( who, tool, position, adjacent_tool_action::logs );
}

std::optional<int> iuse::oxytorch( Character *p, item *it, const tripoint_bub_ms &position )
{
    if( !p || !it || ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( !p->has_quality( qual_GLARE, 1 ) ) {
        p->add_msg_if_player( m_info, _( "You need welding goggles to do that." ) );
        return std::nullopt;
    }
    map &here = target_map( p );
    const bool authority = p->mind().activity.execution() == activity_execution::authoritative;
    if( !authority && !( p == &here.world()->player() ) ) {
        return std::nullopt;
    }
    const auto target = authority ? std::make_optional( here.get_abs( position ) ) :
                        query_adjacent_tool_target( adjacent_tool_action::torch, *p, here, *it );
    if( target && ( authority || query_oxytorch_work( *p, *it, *target ) ) ) {
        start_metal_cutting_work( *p, locate_cutting_tool( *p, *it ), adjacent_tool_action::torch,
                                  *target );
    }
    return std::nullopt; // The activity consumes fuel once per working turn.
}

std::optional<int> iuse::hacksaw( Character *p, item *it, const tripoint_bub_ms &position )
{
    if( !p || !it || ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( it->has_flag( flag_PSEUDO ) ) {
        query_mounted_saw( *p, *it, position );
        return std::nullopt;
    }
    map &here = target_map( p );
    const bool authority = p->mind().activity.execution() == activity_execution::authoritative;
    const auto target = authority ? std::make_optional( here.get_abs( position ) ) :
                        query_adjacent_tool_target( adjacent_tool_action::saw, *p, here, *it );
    if( target && ( authority || query_hacksaw_work( *p, *it, *target ) ) ) {
        start_hacksaw_work( *p, item_location( *p, it ), *target );
    }
    return std::nullopt; // Charges are consumed by the activity, once per turn.
}

std::optional<int> iuse::boltcutters( Character *p, item *it, const tripoint_bub_ms &position )
{
    if( !p || !it || ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    const bool authority = p->mind().activity.execution() == activity_execution::authoritative;
    if( !authority && !( p == &here.world()->player() ) ) {
        return std::nullopt;
    }
    const auto target = authority ? std::make_optional( here.get_abs( position ) ) :
                        query_adjacent_tool_target( adjacent_tool_action::boltcut, *p, here, *it );
    if( target ) {
        start_metal_cutting_work( *p, locate_cutting_tool( *p, *it ), adjacent_tool_action::boltcut,
                                  *target );
    }
    return std::nullopt;
}

std::optional<int> iuse::unfold_generic( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p || !it || !p->has_item( *it ) ) {
        return std::nullopt;
    }
    // The activity owns this item before start/cancel events can run.
    item folded = p->i_rem( it );
    p->assign_activity( vehicle_unfolding_activity_actor( std::move( folded ) ) );
    return 0;
}

std::optional<int> iuse::gun_repair( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        return std::nullopt;
    }
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    /** @EFFECT_MECHANICS >1 allows gun repair */
    if( p->get_skill_level( skill_mechanics ) < 2 ) {
        p->add_msg_if_player( m_info, _( "You need a mechanics skill of 2 to use this repair kit." ) );
        return std::nullopt;
    }
    item_location loc;
    {
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && ccb::domains::items::is_firearm( *cand ) && !cand->has_flag( flag_NO_REPAIR ) ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        if( !candidates.empty() ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    p->world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "iuse::gun_repair", _( "Select the firearm to repair:" ), std::move( opts ) ) );
            if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
                loc = candidates[*ans->selected_index];
            }
        }
    }
    if( !loc ) {
        p->add_msg_if_player( m_info, _( "You don't have that item!" ) );
        return std::nullopt;
    }
    return ::gun_repair( p, it, loc );
}

std::optional<int> gun_repair( Character *p, item *, item_location &loc )
{
    item &fix = *loc;
    if( p->fine_detail_vision_mod() > 4 ) {
        p->add_msg_if_player( m_info, _( "You can't see to do that!" ) );
        return std::nullopt;
    }
    if( fix.damage() <= fix.degradation() ) {
        const char *msg = fix.damage_level() > 0 ?
                          _( "You can't improve your %s any more, considering the degradation." ) :
                          _( "You can't improve your %s any more this way." );
        p->add_msg_if_player( m_info, msg, fix.tname() );
        return std::nullopt;
    }
    const std::string startdurability = ccb::domains::items::durability_indicator( fix,  true );
    sounds::sound( p->world(), p->pos_bub(), 8, sounds::sound_t::activity, "crunch", true, "tool",
                   "repair_kit" );
    p->practice( skill_mechanics, 10 );
    p->mod_moves( -to_moves<int>( 20_seconds ) );

    ccb::domains::items::mod_damage( fix,  -itype::damage_scale );

    const std::string msg = fix.damage_level() == 0
                            ? _( "You repair your %s completely!  ( %s-> %s)" )
                            : _( "You repair your %s!  ( %s-> %s)" );
    p->add_msg_if_player( m_good, msg, fix.tname( 1, false ), startdurability,
                          ccb::domains::items::durability_indicator( fix,  true ) );
    return 1;
}

std::optional<int> iuse::gunmod_attach( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !it || !it->is_gunmod() ) {
        debugmsg( "tried to attach non-gunmod" );
        return std::nullopt;
    }

    if( !p ) {
        return std::nullopt;
    }

    item_location loc;
    {
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && cand->is_gun() ) {
                const bool compat = ccb::domains::items::is_gunmod_compatible( *cand, *it ).success();
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), compat } );
                candidates.push_back( cand );
            }
        }
        if( candidates.empty() ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                      _( "You don't have any guns to modify." ) );
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const pick_ans = ccb::sim::ChoiceSession::query_active(
                p->world(),
            ccb::protocol::ChoiceSpec::select_one(
                "iuse::gunmod_attach_gun", _( "Select gun to modify" ), std::move( opts ) ) );
        if( pick_ans && !pick_ans->cancelled && pick_ans->selected_index &&
            *pick_ans->selected_index >= 0 &&
            static_cast<std::size_t>( *pick_ans->selected_index ) < candidates.size() ) {
            loc = candidates[*pick_ans->selected_index];
        }
    }

    if( !loc ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info, _( "Never mind." ) );
        return std::nullopt;
    }

    if( !ccb::domains::items::is_gunmod_compatible( *( loc ), *it ).success() ) {
        return std::nullopt;
    }

    const ccb::protocol::ChoiceAnswer *const confirm_ans = ccb::sim::ChoiceSession::query_active(
            p->world(),
            ccb::protocol::ChoiceSpec::confirm(
                "iuse::gunmod_attach_confirm", _( "Attach modification?" ) ) );
    if( !confirm_ans || confirm_ans->cancelled || !confirm_ans->confirmed ) {
        return std::nullopt;
    }

    ccb::domains::character::gunmod_add( *(p), *loc, *it );
    return 0;
}

std::optional<int> iuse::toolmod_attach( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !it || !ccb::domains::items::is_toolmod( *(it) ) ) {
        debugmsg( "tried to attach non-toolmod" );
        return std::nullopt;
    }

    if( !p ) {
        return std::nullopt;
    }

    auto filter = [&it]( const item & e ) {
        // don't allow ups or bionic battery mods on a UPS or UPS-powered/bionic-powered tools
        if( ( it->has_flag( flag_USE_UPS ) || it->has_flag( flag_USES_BIONIC_POWER ) ) &&
            ( e.has_flag( flag_IS_UPS ) || e.has_flag( flag_USE_UPS ) ||
              e.has_flag( flag_USES_BIONIC_POWER ) ) ) {
            return false;
        }

        // can't mod non-tool, or a tool with existing mods, or a battery currently installed
        if( !e.is_tool() || !ccb::domains::items::toolmods( e ).empty() || ccb::domains::items::magazine_current( e ) ) {
            return false;
        }

        // can't mod integrated tools
        if( e.has_flag( flag_INTEGRATED ) ) {
            return false;
        }

        // can only attach to unmodified tools that use compatible ammo
        return std::any_of( it->type->mod->acceptable_ammo.begin(),
        it->type->mod->acceptable_ammo.end(), [&]( const ammotype & at ) {
            return e.type->tool->ammo_id.count( at );
        } );
    };

    item_location loc;
    {
        map &here = target_map( p );
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && filter( *cand ) ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
            for( item &map_it : here.i_at( pos ) ) {
                if( filter( map_it ) ) {
                    opts.push_back( { std::to_string( candidates.size() ), map_it.tname(), true } );
                    candidates.emplace_back( map_cursor( here, pos ), &map_it );
                }
            }
        }
        if( candidates.empty() ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                      _( "You don't have compatible tools." ) );
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                here.world(),
            ccb::protocol::ChoiceSpec::select_one(
                "iuse::toolmod_attach", _( "Select tool to modify:" ), std::move( opts ) ) );
        if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
            loc = candidates[*ans->selected_index];
        }
    }

    if( !loc ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info, _( "Never mind." ) );
        return std::nullopt;
    }

    if( loc->ammo_remaining( ) ) {
        if( !ccb::domains::character::unload( *(p),  loc ) ) {
            p->add_msg_if_player( m_info, _( "You cancel unloading the tool." ) );
            return std::nullopt;
        }
    }

    ccb::domains::character::toolmod_add( *(p),  std::move( loc ), item_location( *p, it ) );
    return 0;
}

std::optional<int> iuse::break_stick( Character *p, item *it, const tripoint_bub_ms & )
{
    p->mod_moves( -to_moves<int>( 2_seconds ) );
    p->mod_stamina( static_cast<int>( 0.05f * p->get_stamina_max() ) );

    if( p->get_str() < 5 ) {
        p->add_msg_if_player( _( "You are too weak to even try." ) );
        return std::nullopt;
    } else if( p->get_str() <= ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  5,
               11 ) ) {
        p->add_msg_if_player(
            _( "You use all your strength, but the stick won't break.  Perhaps try again?" ) );
        return std::nullopt;
    }
    std::vector<item_comp> comps;
    comps.emplace_back( it->typeId(), 1 );
    p->consume_items( comps, 1, is_crafting_component );
    int chance = ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  0, 100 );
    map &here = target_map( p );
    if( chance <= 20 ) {
        p->add_msg_if_player( _( "You try to break the stick in two, but it shatters into splinters." ) );
        here.spawn_item( p->pos_bub(), itype_splinter, 2 );
    } else if( chance <= 40 ) {
        p->add_msg_if_player( _( "The stick breaks clean into two parts." ) );
        here.spawn_item( p->pos_bub(), itype_stick, 2 );
    } else if( chance <= 100 ) {
        p->add_msg_if_player( _( "You break the stick, but one half shatters into splinters." ) );
        here.spawn_item( p->pos_bub(), itype_stick, 1 );
        here.spawn_item( p->pos_bub(), itype_splinter, 1 );
    }
    return 0;
}

static item *wield_before_use( Character *const p, item *const it, const std::string &msg )
{
    if( !p->is_wielding( *it ) ) {
        bool proceed = !p->is_armed();
        if( !proceed ) {
            const std::string prompt_msg = string_format( msg.c_str(), it->tname() );
            const ccb::protocol::ChoiceAnswer *const w_ans = ccb::sim::ChoiceSession::query_active(
                p->world(),
                ccb::protocol::ChoiceSpec::confirm( "iuse::wield_before_use", prompt_msg ) );
            proceed = w_ans && !w_ans->cancelled && w_ans->confirmed;
        }
        if( proceed ) {
            if( !p->wield( *it ) ) {
                // Will likely happen if it is too heavy, or the player is
                // wielding something that can't be unwielded
                ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_bad, "%s",
                                          p->can_wield( *it ).str() );
                return nullptr;
            }
            // `it` is no longer the item we are using (note that `player::wielded` is a value).
            return &*p->get_wielded_item();
        } else {
            return nullptr;
        }
    }
    return it;
}

std::optional<int> iuse::craft( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p != nullptr && p->world() != nullptr && p == &p->world()->player() &&
        p->world()->mp_hooks() != nullptr &&
        p->world()->mp_hooks()->is_client_mode( *p->world() ) ) {
        for( const item_location &source : p->all_items_loc() ) {
            if( source.get_item() == it ) {
                p->world()->mp_hooks()->client_resume_craft( *p->world(), source );
                break;
            }
        }
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    it = wield_before_use( p, it, _( "Wield the %s and start working?" ) );
    if( !it ) {
        return std::nullopt;
    }

    const std::string craft_name = it->tname();

    if( !it->is_craft() ) {
        debugmsg( "Attempted to start working on non craft '%s.'  Aborting.", craft_name );
        return std::nullopt;
    }

    item_location craft_loc( *p, it );
    if( craft_has_pending_components( *it ) && !unload_craft_components( *p, craft_loc ) ) {
        return std::nullopt;
    }
    it = craft_loc.get_item();
    if( !it ) {
        return std::nullopt;
    }
    craft_resolve_overdue_passive( *it, calendar::now( p->world() ), craft_loc );
    if( !craft_loc || !craft_loc.get_item() ) {
        return std::nullopt;
    }
    it = craft_loc.get_item();
    if( ccb::domains::items::is_awaiting_collection( *(it) ) ) {
        craft_collect_finalized( craft_loc );
        return 0;
    }
    const recipe &rec = ccb::domains::items::get_making( *(it) );
    std::optional<std::vector<attention_plan>> chosen;
    if( rec.has_remaining_attention_steps( ccb::domains::items::get_current_step( *( it ) ) ) &&
        p->world() != nullptr && p == &p->world()->player() ) {
        chosen = show_craft_planning_modal( rec, *p, ccb::domains::items::get_making_batch_size( *( it ) ),
                                            ccb::domains::items::get_current_step( *( it ) ),
                                            ccb::domains::items::get_step_plans( *( it ) ), it );
        if( !chosen ) {
            return std::nullopt;
        }
    }
    if( !ccb::domains::character::can_continue_craft( *(p),  *it ) ) {
        return std::nullopt;
    }
    if( !p->has_recipe( &rec ) ) {
        p->add_msg_player_or_npc(
            _( "You don't know the recipe for the %s and can't continue crafting." ),
            _( "<npcname> doesn't know the recipe for the %s and can't continue crafting." ),
            rec.result_name() );
        return 0;
    }
    if( chosen ) {
        ccb::domains::items::set_step_plans( *(it),  std::move( *chosen ) );
        ccb::domains::items::set_crafter_id( *(it),  p->getID() );
        craft_apply_resume_replan( craft_loc );
    }
    p->add_msg_player_or_npc( pgettext( "in progress craft", "You start working on the %s." ),
                              pgettext( "in progress craft", "<npcname> starts working on the %s." ), craft_name );
    p->assign_activity( craft_activity_actor( craft_loc, false ) );

    return 0;
}

std::optional<int> iuse::disassemble( Character *p, item *it, const tripoint_bub_ms & )
{
    if( ccb::domains::character::cant_do_mounted( *(p) ) || !p->has_item( *it ) ) {
        return std::nullopt;
    }
    // Disassembly owns placement and any wielded-item disposition. Its frontend
    // must select first, before a client or another player's inventory is mutated.
    ccb::domains::character::disassemble( *(p),  item_location( *p, it ), false );

    return 0;
}

std::optional<int> iuse::post_up( Character *p, item *it, const tripoint_bub_ms & )
{
    map &here = target_map( p );

    //arbitrary limit of 10 postable items per wall
    const std::function<bool( const tripoint_bub_ms & )> f = [&here]( const tripoint_bub_ms & pnt ) {
        return here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_WALL, pnt ) && here.i_at( pnt ).size() < 10;
    };

    std::vector<ccb::protocol::ChoiceOption> wall_hints;
    for( const tripoint_bub_ms &cand : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
        if( f( cand ) ) {
            const tripoint_abs_ms abs_c = here.get_abs( cand );
            const std::string cid = string_format( "%d,%d,%d", abs_c.x(), abs_c.y(), abs_c.z() );
            wall_hints.push_back( { cid, cid, true } );
        }
    }
    if( wall_hints.empty() ) {
        p->add_msg_if_player( m_info, _( "There is no applicable wall nearby." ) );
        return std::nullopt;
    }
    const ccb::protocol::ChoiceAnswer *const wall_ans = ccb::sim::ChoiceSession::query_active(
            here.world(), ccb::protocol::ChoiceSpec::target_coord(
                "iuse::post_up", _( "Post to which wall?" ), std::move( wall_hints ) ) );
    if( !wall_ans || wall_ans->cancelled || !wall_ans->target_coord ) {
        return std::nullopt;
    }

    //copy and place used item and remove the used item from inventory
    item_location original_item( *p, it );
    item copy_item( *original_item );
    const tripoint_bub_ms post_pos = here.get_bub( tripoint_abs_ms(
        wall_ans->target_coord->x, wall_ans->target_coord->y, wall_ans->target_coord->z ) );
    here.add_item( post_pos, copy_item );
    original_item.remove_item();
    p->add_msg_if_player( m_good, _( "You put up the %s." ), copy_item.tname() );

    return 0;
}

