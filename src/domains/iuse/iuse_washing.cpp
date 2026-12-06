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
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_fields_scent_ops.h"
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

static const efftype_id effect_bile_irritant( "bile_irritant" );
static const efftype_id effect_boomered( "boomered" );
static const efftype_id effect_glowing( "glowing" );
static const efftype_id effect_slimed( "slimed" );
static const itype_id itype_detergent( "detergent" );
static const itype_id itype_liquid_soap( "liquid_soap" );
static const itype_id itype_pur_tablets( "pur_tablets" );
static const itype_id itype_soap( "soap" );
static const itype_id itype_towel( "towel" );
static const itype_id itype_towel_wet( "towel_wet" );
static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );
static const itype_id itype_water_murky( "water_murky" );
static const itype_id itype_water_purifying_active( "water_purifying_active" );
static const morale_type morale_wet( "morale_wet" );


std::optional<int> iuse::water_purifier( Character *p, item *it, const tripoint_bub_ms & )
{
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    item_location obj;
    {
        const auto water_filter = []( const item & e ) {
            return !e.empty() && e.has_item_with( []( const item & it ) {
                return it.typeId() == itype_water;
            } );
        };
        map &here = target_map( p );
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && water_filter( *cand ) ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
            for( item &map_it : here.i_at( pos ) ) {
                if( water_filter( map_it ) ) {
                    opts.push_back( { std::to_string( candidates.size() ), map_it.tname(), true } );
                    candidates.emplace_back( map_cursor( here, pos ), &map_it );
                }
            }
        }
        if( candidates.empty() ) {
            p->add_msg_if_player( m_info, _( "You don't have water to purify." ) );
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            here.world(),
            ccb::protocol::ChoiceSpec::select_one(
                "iuse::water_purifier", _( "Purify what?" ), std::move( opts ) ) );
        if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
            obj = candidates[*ans->selected_index];
        }
    }

    if( !obj ) {
        p->add_msg_if_player( m_info, _( "You don't have that item!" ) );
        return std::nullopt;
    }

    const std::vector<item *> liquids = obj->items_with( []( const item & it ) {
        return it.typeId() == itype_water;
    } );
    int charges_of_water = 0;
    for( const item *water : liquids ) {
        charges_of_water += water->charges;
    }
    if( !ccb::domains::items::ammo_sufficient( *(it),  p, charges_of_water ) ) {
        p->add_msg_if_player( m_info, _( "That volume of water is too large to purify." ) );
        return std::nullopt;
    }

    p->mod_moves( -to_moves<int>( 2_seconds ) );

    for( item *water : liquids ) {
        water->convert( itype_water_clean, p ).poison = 0;
    }
    return charges_of_water;
}

// Part of iuse::water_tablets, but with the user interaction split out so it can be unit tested
std::optional<int> iuse::purify_water( Character *p, item *purifier, item_location &water )
{
    const double default_ratio = 4; // Existing pur_tablets will not have the var
    double max_water_per_tablet_d = purifier->get_var( "water_per_tablet", default_ratio );
    const int max_water_per_tablet = static_cast<int>( std::lround( max_water_per_tablet_d ) );
    if( max_water_per_tablet < 1 ) {
        debugmsg( _( "ERROR: %s set to purify only %d water each.  Nothing was purified." ),
                  purifier->typeId().str(), max_water_per_tablet );
        return std::nullopt;
    }

    const std::vector<item *> liquids = water->items_with( []( const item & it ) {
        return it.typeId() == itype_water || it.typeId() == itype_water_murky;
    } );
    int charges_of_water = 0;
    for( const item *water : liquids ) {
        charges_of_water += water->charges;
    }
    float to_consume_f = charges_of_water;
    to_consume_f /= max_water_per_tablet;

    const int available = p->crafting_inventory().count_item( itype_pur_tablets );
    if( available * max_water_per_tablet >= charges_of_water ) {
        int to_consume = std::ceil( to_consume_f );
        p->add_msg_if_player( m_info, _( "Purifying %d water using %d %s" ), charges_of_water,
                              to_consume, purifier->tname( to_consume ) );
        // Pull from surrounding map first because it will update to_consume
        target_map( p ).use_amount( p->pos_bub(), pickup_range, itype_pur_tablets,
                                    to_consume );
        // Then pull from inventory
        if( to_consume > 0 ) {
            p->use_amount( itype_pur_tablets, to_consume );
        }
    } else {
        p->add_msg_if_player( m_info,
                              _( "You need %d tablets to purify that.  You only have %d" ),
                              charges_of_water / max_water_per_tablet,  available );
        return std::nullopt;
    }

    // Try to match crafting recipe at 5m for 1, 90% batch time savings:
    int req_moves = to_moves<int>( 5_minutes );
    req_moves = req_moves * 0.1 * to_consume_f;
    p->mod_moves( -req_moves );

    for( item *water : liquids ) {
        water->convert( itype_water_purifying_active, p ).poison = 0;
        ccb::domains::items::set_birthday( *( water ),
                                           calendar::now( p != nullptr ? p->world() : nullptr ) );
    }
    // We've already consumed the tablets, so don't try to consume them again
    return std::nullopt;
}

std::optional<int> iuse::mop( Character *p, item *it, const tripoint_bub_ms & )
{
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    const std::function<bool( const tripoint_bub_ms & )> f = [&here]( const tripoint_bub_ms & pnt ) {
        return ccb::domains::maps::terrain_moppable( here,  pnt );
    };

    std::vector<ccb::protocol::ChoiceOption> mop_hints;
    for( const tripoint_bub_ms &cand : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
        if( f( cand ) ) {
            const tripoint_abs_ms abs_c = here.get_abs( cand );
            const std::string cid = string_format( "%d,%d,%d", abs_c.x(), abs_c.y(), abs_c.z() );
            mop_hints.push_back( { cid, cid, true } );
        }
    }
    if( mop_hints.empty() ) {
        p->add_msg_if_player( m_info, _( "There is nothing to mop nearby." ) );
        return std::nullopt;
    }
    const ccb::protocol::ChoiceAnswer *const mop_ans = ccb::sim::ChoiceSession::query_active(
        p != nullptr ? p->world() : nullptr,
        ccb::protocol::ChoiceSpec::target_coord( "iuse::mop", _( "Mop where?" ),
            std::move( mop_hints ) ) );
    if( !mop_ans || mop_ans->cancelled || !mop_ans->target_coord ) {
        return std::nullopt;
    }
    const std::optional<tripoint_bub_ms> pnt_ = here.get_bub( tripoint_abs_ms(
        mop_ans->target_coord->x, mop_ans->target_coord->y, mop_ans->target_coord->z ) );

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad,
                              _( "The handle of your %s disconnects, so you push it back into the socket." ), it->tname() );
        return std::nullopt;
    }

    const tripoint_bub_ms pnt( *pnt_ );
    if( !f( pnt ) ) {
        if( pnt == p->pos_bub() ) {
            p->add_msg_if_player( m_info, _( "You mop yourself up." ) );
            p->add_msg_if_player( m_info, _( "The universe implodes and reforms around you." ) );
        } else {
            p->add_msg_if_player( m_bad, _( "There's nothing to mop there." ) );
        }
        return std::nullopt;
    }
    if( p->is_blind() ) {
        p->add_msg_if_player( m_info, _( "You move the mop around, unsure whether it's doing any good." ) );
        p->mod_moves( -to_moves<int>( 1_seconds ) * 0.15 );
        if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  3 ) ) {
            ccb::domains::maps::mop_spills( here,  pnt );
        }
    } else if( ccb::domains::maps::mop_spills( here,  pnt ) ) {
        p->add_msg_if_player( m_info, _( "You mop up the spill." ) );
        p->mod_moves( -to_moves<int>( 1_seconds ) * 0.15 );
    } else {
        return std::nullopt;
    }
    return 1;
}

std::optional<int> iuse::towel( Character *p, item *it, const tripoint_bub_ms & )
{
    return towel_common( p, it, false );
}

int iuse::towel_common( Character *p, item *it, bool )
{
    if( !p ) {
        debugmsg( "%s called action towel that requires character but no character is present",
                  it->typeId().str() );
        return 0;
    }
    bool slime = p->has_effect( effect_slimed );
    bool boom = p->has_effect( effect_boomered );
    bool glow = p->has_effect( effect_glowing );
    bool bile = p->has_effect( effect_bile_irritant );
    int mult = slime + boom + glow + bile; // cleaning off more than one at once makes it take longer
    bool towelUsed = false;
    const std::string name = it ? it->tname() : _( "towel" );

    // can't use an already wet towel!
    if( it && it->is_filthy() ) {
        p->add_msg_if_player( m_info, _( "That %s is too filthy to clean anything!" ),
                              it->tname() );
    } else if( it && it->has_flag( flag_WET ) ) {
        p->add_msg_if_player( m_info, _( "That %s is too wet to soak up any more liquid!" ),
                              it->tname() );
        // clean off the messes first, more important
    } else if( slime || boom || glow || bile ) {
        p->remove_effect( effect_slimed ); // able to clean off all at once
        p->remove_effect( effect_boomered );
        p->remove_effect( effect_glowing );
        p->remove_effect( effect_bile_irritant );
        p->add_msg_if_player( _( "You use the %s to clean yourself off, saturating it with slime!" ),
                              name );

        towelUsed = true;
        if( it && it->typeId() == itype_towel ) {
            it->set_flag( flag_FILTHY );
        }

        // dry off from being wet
    } else if( p->has_atleast_one_wet_part() ) {
        p->rem_morale( morale_wet );
        p->set_all_parts_wetness( 0 );
        p->add_msg_if_player( _( "You use the %s to dry off, saturating it with water!" ),
                              name );

        towelUsed = true;
        if( it && it->typeId() == itype_towel ) {
            it->item_counter = to_turns<int>( 30_minutes );
            // change "towel" to a "towel_wet" (different flavor text/color)
            it->convert( itype_towel_wet, p );
        }

        // default message
    } else {
        p->add_msg_if_player( _( "You are already dry; the %s does nothing." ), name );
    }

    // towel was used
    if( towelUsed ) {
        if( mult == 0 ) {
            mult = 1;
        }
        p->mod_moves( -to_moves<int>( 1_seconds ) * 0.5 * mult );
        if( it ) {
            // WET, active items have their timer decremented every turn
            it->set_flag( flag_WET );
            it->active = true;
        }
    }
    return it ? 1 : 0;
}

washing_requirements washing_requirements_for_volume( const units::volume &vol )
{
    int water = divide_round_up( vol, 125_ml );
    int cleanser = divide_round_up( vol, 1_liter );
    int time = to_moves<int>( 10_seconds * ( vol / 250_ml ) );
    return { water, cleanser, time };
}

std::optional<int> iuse::wash_soft_items( Character *p, item *, const tripoint_bub_ms & )
{
    if( p->fine_detail_vision_mod() > 4 ) {
        p->add_msg_if_player( _( "You can't see to do that!" ) );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    // Check that player isn't over volume limit as this might cause it to break... this is a hack.
    // TODO: find a better solution.
    if( ccb::domains::character::free_space( *(p) ) <= 0_ml ) {
        p->add_msg_if_player( _( "You're carrying too much to clean anything." ) );
        return std::nullopt;
    }

    wash_items( p, true, false );
    return 0;
}

std::optional<int> iuse::wash_hard_items( Character *p, item *, const tripoint_bub_ms & )
{
    if( p->fine_detail_vision_mod() > 4 ) {
        p->add_msg_if_player( _( "You can't see to do that!" ) );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    // Check that player isn't over volume limit as this might cause it to break... this is a hack.
    // TODO: find a better solution.
    if( ccb::domains::character::free_space( *(p) ) <= 0_ml ) {
        p->add_msg_if_player( _( "You're carrying too much to clean anything." ) );
        return std::nullopt;
    }

    wash_items( p, false, true );
    return 0;
}

std::optional<int> iuse::wash_all_items( Character *p, item *, const tripoint_bub_ms & )
{
    if( p->fine_detail_vision_mod() > 4 ) {
        p->add_msg_if_player( _( "You can't see to do that!" ) );
        return std::nullopt;
    }

    // Check that player isn't over volume limit as this might cause it to break... this is a hack.
    // TODO: find a better solution.
    if( ccb::domains::character::free_space( *(p) ) <= 0_ml ) {
        p->add_msg_if_player( _( "You're carrying too much to clean anything." ) );
        return std::nullopt;
    }

    wash_items( p, true, true );
    return 0;
}

std::optional<int> iuse::wash_items( Character *p, bool soft_items, bool hard_items )
{
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    p->inventory_state().inv->restack( *p );
    const temp_crafting_inventory &crafting_inv = p->crafting_inventory();

    auto is_liquid = []( const item & it ) {
        return it.made_of( phase_id::LIQUID );
    };
    int available_water = std::max(
                              crafting_inv.charges_of( itype_water, INT_MAX, is_liquid ),
                              crafting_inv.charges_of( itype_water_clean, INT_MAX, is_liquid )
                          );
    int available_cleanser = std::max( {
        crafting_inv.charges_of( itype_soap ),
        crafting_inv.charges_of( itype_detergent ),
        crafting_inv.charges_of( itype_liquid_soap, INT_MAX, is_liquid )
    } );

    const auto filter = [soft_items, hard_items]( const item_location & location ) {
        return location->has_flag( flag_FILTHY ) && !location->has_flag( flag_NO_CLEAN ) &&
               ( ( soft_items && ccb::domains::items::is_soft( *(location) ) ) || ( hard_items && !ccb::domains::items::is_soft( *(location) ) ) );
    };
    drop_locations to_clean;
    {
        map &here = target_map( p );
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> clean_opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && filter( cand ) ) {
                clean_opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), pickup_range ) ) {
            for( item &map_it : here.i_at( pos ) ) {
                item_location cand( map_cursor( here, pos ), &map_it );
                if( filter( cand ) ) {
                    clean_opts.push_back( { std::to_string( candidates.size() ), map_it.tname(), true } );
                    candidates.push_back( std::move( cand ) );
                }
            }
        }
        if( candidates.empty() ) {
            p->add_msg_if_player( m_info, _( "You have nothing to clean." ) );
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            here.world(),
            ccb::protocol::ChoiceSpec::select_many(
                "iuse::wash_items",
                string_format( _( "Items to clean (water: %d, cleanser: %d):" ),
                               available_water, available_cleanser ),
                std::move( clean_opts ) ) );
        if( ans && !ans->cancelled ) {
            for( const int idx : ans->selected_indices ) {
                if( idx >= 0 && static_cast<std::size_t>( idx ) < candidates.size() ) {
                    to_clean.emplace_back( candidates[idx], candidates[idx]->count() );
                }
            }
        }
    }
    if( to_clean.empty() ) {
        return std::nullopt;
    }
    // Determine if we have enough water and cleanser for all the items.
    units::volume total_volume = 0_ml;
    for( drop_location pair : to_clean ) {
        if( !pair.first ) {
            p->add_msg_if_player( m_info, _( "Never mind." ) );
            return std::nullopt;
        }
        total_volume += pair.first->volume( false, true, pair.second );
    }

    washing_requirements required = washing_requirements_for_volume( total_volume );

    if( !crafting_inv.has_charges( itype_water, required.water, is_liquid ) &&
        !crafting_inv.has_charges( itype_water_clean, required.water, is_liquid ) ) {
        p->add_msg_if_player( _( "You need %1$i charges of water or clean water to wash these items." ),
                              required.water );
        return std::nullopt;
    } else if( !crafting_inv.has_charges( itype_soap, required.cleanser ) &&
               !crafting_inv.has_charges( itype_detergent, required.cleanser ) &&
               !crafting_inv.has_charges( itype_liquid_soap, required.cleanser, is_liquid ) ) {
        p->add_msg_if_player( _( "You need %1$i charges of cleansing agent to wash these items." ),
                              required.cleanser );
        return std::nullopt;
    }
    const std::vector<Character *> helpers = ccb::domains::character::get_crafting_helpers( *(p) );
    const std::size_t helpersize = ccb::domains::character::get_num_crafting_helpers( *(p),  3 );
    required.time *= ( 1.0f - ( helpersize / 10.0f ) );
    for( std::size_t i = 0; i < helpersize; i++ ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                  _( "%s helps with this task…" ), helpers[i]->get_name() );
    }
    // Assign the activity values.
    p->assign_activity( wash_activity_actor( to_clean, required ) );

    return 0;
}

