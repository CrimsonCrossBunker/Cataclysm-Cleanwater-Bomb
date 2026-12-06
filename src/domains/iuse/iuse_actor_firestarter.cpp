#include "domains/iuse/iuse_actor.h"

#include <cstdint>

#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <stdexcept>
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

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/character/character_id.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/north_america.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/world_runtime.h"

static const itype_id itype_brazier( "brazier" );
static const skill_id skill_survival( "survival" );
static const trap_str_id tr_firewood_source( "tr_firewood_source" );
static const zone_type_id zone_type_SOURCE_FIREWOOD( "SOURCE_FIREWOOD" );


void firestarter_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "moves", moves_cost_fast, 100 );
    optional( obj, false, "moves_slow", moves_cost_slow, 1000 );
    optional( obj, false, "need_sunlight", need_sunlight, false );
    optional( obj, false, "qualities_needed", qualities_needed );
}

std::unique_ptr<iuse_actor> firestarter_actor::clone() const
{
    return std::make_unique<firestarter_actor>( *this );
}

firestarter_actor::start_type firestarter_actor::prep_firestarter_use( Character &p,
        map *here, tripoint_bub_ms &pos, bool preview, bool confirmed )
{
    if( !here || !here->is_reality_bubble() ) { // Unless 'choose_adjacent' gets map aware.
        debugmsg( "Usage outside reality bubble is not supported" );
        return start_type::NONE;
    }
    ccb::sim::WorldRuntime *const world = here->world() != nullptr ? here->world() : p.world();
    if( world == nullptr || world->zones() == nullptr ) {
        throw std::logic_error( "prep_firestarter_use requires bound WorldRuntime zones" );
    }

    if( confirmed && pos == p.pos_bub( *here ) ) {
        return start_type::NONE;
    }
    // checks for fuel are handled by use and the activity, not here
    if( pos == p.pos_bub( *here ) ) {
        const ccb::protocol::ChoiceAnswer *const pos_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::target_coord(
                "iuse_actor::firestarter_pos", _( "Light where?" ) ) );
        if( pos_ans && !pos_ans->cancelled && pos_ans->target_coord ) {
            pos = here->get_bub( tripoint_abs_ms(
                pos_ans->target_coord->x, pos_ans->target_coord->y, pos_ans->target_coord->z ) );
        } else {
            return start_type::NONE;
        }
    }
    if( pos == p.pos_bub( *here ) ) {
        p.add_msg_if_player( m_info, _( "You would set yourself on fire." ) );
        p.add_msg_if_player( _( "But you're already smokin' hot." ) );
        return start_type::NONE;
    }

    if( !here->inbounds( pos ) || pos.z() != p.posz() || rl_dist( p.pos_bub( *here ), pos ) != 1 ) {
        return start_type::NONE;
    }
    const furn_id &f_id = here->furn( pos );
    const bool is_smoking_rack = smoking_rack::is_idle( f_id );
    const bool is_kiln = charcoal_kiln::is_idle( f_id );

    if( is_smoking_rack ) {
        return preview || smoking_rack::prepare( p, *here, pos, true ) == smoking_rack::preparation::ready ?
               start_type::SMOKER : start_type::NONE;
    } else if( is_kiln ) {
        return preview || charcoal_kiln::prepare( p, *here, pos ) ? start_type::KILN : start_type::NONE;
    }

    if( here->get_field( pos, fd_fire ) ) {
        // check if there's already a fire
        p.add_msg_if_player( m_info, _( "There is already a fire." ) );
        return start_type::NONE;
    }
    // check if there's a fire fuel source spot
    bool target_is_firewood = false;
    if( here->tr_at( pos ).id == tr_firewood_source ) {
        target_is_firewood = true;
    } else {
        zone_manager &mgr = *world->zones();
        auto zones = mgr.get_zones( zone_type_SOURCE_FIREWOOD, here->get_abs( pos ) );
        if( !zones.empty() ) {
            target_is_firewood = true;
        }
    }
    if( target_is_firewood && !confirmed ) {
        const std::string prompt_msg = _( "Do you really want to burn your firewood source?" );
        const ccb::protocol::ChoiceAnswer *const fw_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::confirm( "iuse_actor::firestarter_firewood", prompt_msg ) );
        if( !fw_ans || fw_ans->cancelled || !fw_ans->confirmed ) {
            return start_type::NONE;
        }
    }
    // Don't check if we're setting a fire on top of a fireplace
    if( !confirmed && !here->has_flag_furn( "FIRE_CONTAINER", pos ) ) {
        // Check for an adjacent fire container
        for( const tripoint_bub_ms &query : here->points_in_radius( pos, 1 ) ) {
            // Skip the position we're trying to light on fire
            if( query == pos ) {
                continue;
            }
            // Skip positions we've never seen
            if( &p == &world->player() &&
                !p.has_memory_at( here->get_abs( query ) ) ) {
                continue;
            }
            if( here->has_flag_ter_or_furn( "FIRE_CONTAINER", query ) ) {
                const std::string prompt_msg =
                    _( "Are you sure you want to start fire here?  There's a much more appropriate spot adjacent." );
                const ccb::protocol::ChoiceAnswer *const adj_ans = ccb::sim::ChoiceSession::query_active(
                    world,
                    ccb::protocol::ChoiceSpec::confirm(
                        "iuse_actor::firestarter_adjacent_container", prompt_msg ) );
                if( !adj_ans || adj_ans->cancelled || !adj_ans->confirmed ) {
                    return start_type::NONE;
                } else {
                    // Don't ask multiple times if they say no and there are multiple fireplaces
                    break;
                }
            }
        }
    }
    // Check for a brazier.
    bool has_unactivated_brazier = false;
    for( const item &i : here->i_at( pos ) ) {
        if( i.typeId() == itype_brazier ) {
            has_unactivated_brazier = true;
        }
    }
    if( !confirmed && has_unactivated_brazier ) {
        const std::string prompt_msg =
            _( "There's a brazier there but you haven't set it up to contain the fire.  Continue?" );
        const ccb::protocol::ChoiceAnswer *const br_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::confirm(
                "iuse_actor::firestarter_unactivated_brazier", prompt_msg ) );
        if( !br_ans || br_ans->cancelled || !br_ans->confirmed ) {
            return start_type::NONE;
        }
    }

    return start_type::FIRE;
}

bool firestarter_actor::resolve_firestarter_use( Character *p, map *here,
        const tripoint_bub_ms &pos, start_type st )
{
    if( !p || !here ) {
        return false;
    }
    const character_action_guard lifetime( *p );
    const auto context = here->get_context_reference();
    const bool started = firestarter_actor::resolve_start( p, here, pos, st );
    if( started && lifetime && context ) {
        if( !ccb::domains::character::has_unfulfilled_pyromania( *(p) ) ) {
            p->add_msg_if_player( _( "You successfully light a fire." ) );
        } else {
            if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  4 ) ) {
                p->add_msg_if_player( m_mixed,
                                      _( "You light a fire, but it isn't enough.  You need to light more." ) );
            } else {
                ccb::domains::character::fulfill_pyromania_msg( *(p),  _( "You happily light a fire." ), 5, 10, 6_hours, 4_hours );
            }
        }
    }
    return started;
}

bool firestarter_actor::resolve_start( Character *p, map *here,
                                       const tripoint_bub_ms &pos, start_type type )
{
    switch( type ) {
        case start_type::FIRE:
            return here->add_field( pos, fd_fire, 1, 10_minutes, true, effect_source( p ) );
        case start_type::SMOKER:
            return smoking_rack::ignite( *p, *here, pos );
        case start_type::KILN:
            return charcoal_kiln::fire( *p, *here, pos );
        case start_type::NONE:
        default:
            return false;
    }
}

ret_val<void> firestarter_actor::can_use( const Character &p, const item &it,
        map *here, const tripoint_bub_ms & ) const
{
    if( p.is_underwater() ) {
        return ret_val<void>::make_failure( _( "You can't do that while underwater." ) );
    }

    if( !ccb::domains::items::ammo_sufficient( it,  &p ) ) {
        return ret_val<void>::make_failure( _( "This tool doesn't have enough charges." ) );
    }

    if( need_sunlight && light_mod( here, p.pos_bub( *here ) ) <= 0.0f ) {
        return ret_val<void>::make_failure( _( "You need direct sunlight to light a fire with this." ) );
    }

    if( qualities_needed.empty() ) {
        return ret_val<void>::make_success();
    }

    std::map<quality_id, int> unmet_reqs;
    temp_crafting_inventory inv;
    inv.form_from_map( p.pos_bub( *here ), 1, &p, true );
    for( const auto &quality : qualities_needed ) {
        if( !p.has_quality( quality.first, quality.second ) &&
            !inv.has_quality( quality.first, quality.second ) ) {
            unmet_reqs.insert( quality );
        }
    }
    if( unmet_reqs.empty() ) {
        return ret_val<void>::make_success();
    }
    std::string unmet_reqs_string = enumerate_as_string( unmet_reqs.begin(), unmet_reqs.end(),
    [&]( const std::pair<quality_id, int> &unmet_req ) {
        return string_format( "%s %d", unmet_req.first.obj().name, unmet_req.second );
    } );
    return ret_val<void>::make_failure( n_gettext( "You need a tool with %s.",
            "You need tools with %s.",
            unmet_reqs.size() ), unmet_reqs_string );

    return ret_val<void>::make_success();
}

float firestarter_actor::light_mod( map *here, const tripoint_bub_ms &pos ) const
{
    if( !here || !here->is_reality_bubble() ) {
        debugmsg( "not supported outside the reality bubble" );
        return 0.0f;
    }
    if( !need_sunlight ) {
        return 1.0f;
    }
    ccb::sim::WorldRuntime *const world = here->world();
    if( world == nullptr || world->weather() == nullptr ) {
        throw std::logic_error( "firestarter_actor::light_mod requires bound WorldRuntime weather" );
    }
    if( ccb::domains::game::is_sheltered( *world, here, pos ) ) {
        return 0.0f;
    }

    if( incident_sun_irradiance( world, world->weather()->weather_id,
                                 calendar::now( world ) ) > irradiance::moderate ) {
        return std::pow( ccb::domains::game::natural_light_level( *world, pos.z() ) / 80.0f, 8 );
    }

    return 0.0f;
}

int firestarter_actor::moves_cost_by_fuel( map &here, const tripoint_bub_ms &pos ) const
{
    if( ccb::domains::maps::flammable_items_at( here,  pos, 100 ) ) {
        return moves_cost_fast;
    }

    if( ccb::domains::maps::flammable_items_at( here,  pos, 10 ) ) {
        return ( moves_cost_slow + moves_cost_fast ) / 2;
    }

    return moves_cost_slow;
}

bool firestarter_actor::valid_activation_choices( const item_activation_choices &choices,
        const time_point & ) const
{
    return choices.fire_target && !choices.lumber && choices.salvage_batch.empty() &&
           !choices.salvage &&
           !choices.timer_seconds && !choices.radio &&
           choices.remote_vehicle_action.empty() && !choices.remote_vehicle_uid;
}

bool firestarter_actor::query_fire_choices( Character &who, const item &tool, map &here,
        tripoint_bub_ms &position, item_activation_choices &choices ) const
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    choices = {};
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const auto origin = who.pos_abs();
    const bool needs_tinder = tool.has_flag( flag_REQUIRES_TINDER );
    if( !can_use( who, tool, &here, position ).success() ||
        prep_firestarter_use( who, &here, position, true ) == start_type::NONE ||
        !lifetime || !context || who.pos_abs() != origin ) {
        return false;
    }
    choices.fire_target = tool_activity_target::capture( here, here.get_abs( position ) );
    if( needs_tinder ) {
        item_location tinder;
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : who.all_items_loc() ) {
            if( cand && cand->has_flag( flag_TINDER ) ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        for( const tripoint_bub_ms &p_pos : here.points_in_radius( who.pos_bub( here ), pickup_range ) ) {
            for( item &map_it : here.i_at( p_pos ) ) {
                if( map_it.has_flag( flag_TINDER ) ) {
                    opts.push_back( { std::to_string( candidates.size() ), map_it.tname(), true } );
                    candidates.emplace_back( map_cursor( here, p_pos ), &map_it );
                }
            }
        }
        if( !candidates.empty() ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                who.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse_actor::firestarter_tinder",
                    _( "Select tinder to use for lighting a fire" ), std::move( opts ) ) );
            if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
                tinder = candidates[*ans->selected_index];
            }
        }
        if( !lifetime || !context || who.pos_abs() != origin || !tinder ||
            !choices.fire_target->matches( here ) ) {
            return false;
        }
        choices.fire_tinder = capture_item_source( who, tinder );
    }
    return true;
}

std::optional<int> firestarter_actor::use( Character *p, item &it, map *here,
        const tripoint_bub_ms &spos ) const
{
    if( !p || !( p->world() != nullptr && p == &p->world()->player() ) || !here ) {
        return std::nullopt;
    }
    const auto source = it.get_safe_reference();
    tripoint_bub_ms position = spos;
    item_activation_choices choices;
    if( !query_fire_choices( *p, it, *here, position, choices ) || !source ) {
        return std::nullopt;
    }
    return use_with_choices( p, it, here, position, choices );
}

std::optional<int> firestarter_actor::use_with_choices( Character *p, item &it, map *here,
        const tripoint_bub_ms &pos, const item_activation_choices &choices ) const
{
    return use_firestarter( p, it, here, pos, choices, item_location() );
}

std::optional<int> firestarter_actor::use_with_tool( Character &who, const item_location &tool,
        map &here, const tripoint_bub_ms &pos, const item_activation_choices &choices ) const
{
    item_location source = tool;
    return source ? use_firestarter( &who, *source, &here, pos, choices, source ) : std::nullopt;
}

std::optional<int> firestarter_actor::use_firestarter( Character *p, item &it, map *here,
        const tripoint_bub_ms &pos, const item_activation_choices &choices,
        const item_location &exact_tool ) const
{
    if( !p || !here || !valid_activation_choices( choices ) ||
        choices.fire_target->position != here->get_abs( pos ) ||
        !choices.fire_target->matches( *here ) ||
        !can_use( *p, it, here, pos ).success() ) {
        return std::nullopt;
    }
    item_location tinder;
    if( it.has_flag( flag_REQUIRES_TINDER ) ) {
        tinder = choices.fire_tinder ? resolve_item_source( *p, *here, *choices.fire_tinder,
            pickup_range ) : item_location();
        if( !tinder || !tinder->has_flag( flag_TINDER ) || tinder->count() <= 0 ||
            tinder.get_item() == &it ||
            !tinder->is_owned_by( *p, true ) ) {
            return std::nullopt;
        }
    } else if( choices.fire_tinder ) {
        return std::nullopt;
    }
    const character_action_guard lifetime( *p );
    const auto context = here->get_context_reference();
    const auto source = it.get_safe_reference();
    tripoint_bub_ms checked_pos = pos;
    const start_type st = prep_firestarter_use( *p, here, checked_pos, false, true );
    if( st == start_type::NONE || !lifetime || !context || !source ) {
        return std::nullopt;
    }
    const float light = light_mod( here, p->pos_bub( *here ) );
    if( light <= 0.0f ) {
        return std::nullopt;
    }
    double skill_level = p->get_skill_level( skill_survival );
    /** @EFFECT_SURVIVAL speeds up fire starting */
    float moves_modifier = std::pow( 0.8, std::min( 5.0, skill_level ) );
    const int moves_base = moves_cost_by_fuel( *here, pos );
    const double moves_per_turn = to_moves<double>( 1_turns );
    const int min_moves = std::min<int>(
                              moves_base, std::sqrt( 1 + moves_base / moves_per_turn ) * moves_per_turn );
    const int moves = std::max<int>( min_moves, moves_base * moves_modifier ) / light;
    if( moves > to_moves<int>( 1_minutes ) ) {
        // If more than 1 minute, inform the player
        const int minutes = moves / to_moves<int>( 1_minutes );
        p->add_msg_if_player( m_info, need_sunlight ?
                              n_gettext( "If the current weather holds, it will take around %d minute to light a fire.",
                                         "If the current weather holds, it will take around %d minutes to light a fire.", minutes ) :
                              n_gettext( "At your skill level, it will take around %d minute to light a fire.",
                                         "At your skill level, it will take around %d minutes to light a fire.", minutes ),
                              minutes );
    } else if( moves < to_moves<int>( 2_turns ) &&
               ( st == start_type::KILN || st == start_type::SMOKER || ccb::domains::maps::is_flammable( *(here),  pos ) ) ) {
        // If less than 2 turns, don't start a long action
        if( tinder ) {
            if( tinder->count_by_charges() && tinder->charges > 1 ) {
                --tinder->charges;
            } else {
                tinder.remove_item();
            }
        }
        p->mod_moves( -moves );
        const bool started = resolve_firestarter_use( p, here, pos, st );
        if( !started && ( st == start_type::KILN || st == start_type::SMOKER ) ) {
            return std::nullopt;
        }
        return 1;
    }

    // skill gains are handled by the activity, but stored here in the index field
    const int potential_skill_gain = moves_modifier * ( std::min( 10.0, moves_cost_fast / 100.0 ) + 2 );
    const item_location tool = exact_tool ? exact_tool : locate_cutting_tool( *p, it );
    if( !tool ) {
        return std::nullopt;
    }
    p->assign_activity( fire_start_activity_actor( here->get_abs( pos ), tool,
            potential_skill_gain, moves, false, tinder ) );
    // charges to use are handled by the activity
    return 0;
}

bool firestarter_actor::npc_start_fire( npc &who, item &tool,
                                        const tripoint_bub_ms &fire_pos ) const
{
    if( who.world() == nullptr || who.world()->active_map_context() == nullptr ) {
        throw std::logic_error( "firestarter_actor::npc_start_fire requires WorldRuntime map context" );
    }
    map &here = who.world()->current_map();
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const auto source = tool.get_safe_reference();
    if( !here.inbounds( fire_pos ) || fire_pos.z() != who.posz() ||
        rl_dist( fire_pos, who.pos_bub() ) != 1 ) {
        return false;
    }

    // Real validation from can_use() -- no UI.
    if( !can_use( who, tool, &here, fire_pos ).success() ) {
        return false;
    }

    // Subset of prep_firestarter_use validation (no UI prompts).
    if( fire_pos == who.pos_bub() ) {
        return false;
    }
    if( here.get_field( fire_pos, fd_fire ) ) {
        return false;
    }

    // Tinder handling -- bypass the inventory_pick_selector UI.
    bool tinder_consumed = false;
    if( tool.has_flag( flag_REQUIRES_TINDER ) ) {
        // Search inventory and adjacent tiles (same scope as the
        // tinder picker in fire_start_activity_actor::do_turn).
        item_location tinder;
        who.visit_items( [&tinder, &who, &tool]( item * it, item * ) -> VisitResponse {
            if( it != &tool && it->has_flag( flag_TINDER ) )
            {
                tinder = item_location( who, it );
                return VisitResponse::ABORT;
            }
            return VisitResponse::NEXT;
        } );
        if( !tinder ) {
            // Check adjacent ground tiles.
            for( const tripoint_bub_ms &adj : here.points_in_radius( who.pos_bub(), 1 ) ) {
                for( item &ground_item : here.i_at( adj ) ) {
                    if( ground_item.has_flag( flag_TINDER ) ) {
                        tinder = item_location( map_cursor( here, adj ), &ground_item );
                        break;
                    }
                }
                if( tinder ) {
                    break;
                }
            }
        }
        if( !tinder ) {
            return false;
        }
        if( tinder->count_by_charges() ) {
            tinder->charges--;
            if( tinder->charges <= 0 ) {
                tinder.remove_item();
            }
        } else {
            tinder.remove_item();
        }
        tinder_consumed = true;
    }

    if( !lifetime || !context || !source ) {
        return false;
    }
    // Same moves/skill formulas as firestarter_actor::use().
    const float light = light_mod( &here, who.pos_bub() );
    const double skill_level = who.get_skill_level( skill_survival );
    const float moves_modifier = std::pow( 0.8, std::min( 5.0, skill_level ) );
    const int moves_base = moves_cost_by_fuel( here, fire_pos );
    const double moves_per_turn = to_moves<double>( 1_turns );
    const int min_moves = std::min<int>(
                              moves_base, std::sqrt( 1 + moves_base / moves_per_turn ) * moves_per_turn );
    const int moves = std::max<int>( min_moves, moves_base * moves_modifier ) / light;
    const int potential_skill_gain =
        moves_modifier * ( std::min( 10.0, static_cast<double>( moves_cost_fast ) / 100.0 ) + 2 );

    // Quick resolution: fast tool on flammable terrain skips the activity.
    if( moves < to_moves<int>( 2_turns ) && ccb::domains::maps::is_flammable( here,  fire_pos ) ) {
        who.mod_moves( -moves );
        ccb::domains::items::activation_consume( tool,  1, who.pos_bub(), &who );
        if( lifetime && context ) {
            resolve_firestarter_use( &who, &here, fire_pos, start_type::FIRE );
        }
        return true;
    }

    // Multi-turn activity.
    item_location tool_loc( who, &tool );
    who.assign_activity( fire_start_activity_actor(
                             here.get_abs( fire_pos ), tool_loc,
                             potential_skill_gain, moves, tinder_consumed ) );
    return true;
}

