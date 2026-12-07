#include "domains/vehicles/radio_car_control.h"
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
#include "domains/character/character.h"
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
#include "item.h"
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
#include "domains/map/map.h"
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
#include "domains/worldgen/overmap.h"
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
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_reload.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character *who )
{
    ccb::sim::WorldRuntime *const wr = who != nullptr ? who->world() : nullptr;
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    return wr->current_map();
}

std::string exosuit_pocket_name( const item_pocket *pkt )
{
    if( !pkt->get_pocket_data()->pocket_name.empty() ) {
        return pkt->get_pocket_data()->pocket_name.translated();
    }
    const pocket_data::FlagsSetType &flags = pkt->get_pocket_data()->get_flag_restrictions();
    return enumerate_as_string( flags, []( const flag_id & fid ) {
        return fid->name().empty() ? fid.str() : fid->name();
    } );
}

item_location resolve_exosuit_mod_loc( Character &c, item *mod_it )
{
    item_location held = c.get_wielded_item();
    if( !!held && held->has_item( *mod_it ) ) {
        return item_location( held, mod_it );
    }
    for( const item_location &loc : ccb::domains::character::top_items_loc( c ) ) {
        if( loc->has_item( *mod_it ) ) {
            return item_location( loc, mod_it );
        }
    }
    return item_location();
}

std::string graffiti_prompt_text( const std::string &prefix )
{
    return prefix + " " + _( "(To delete, clear the text and confirm)" );
}

std::optional<int> apply_ground_graffiti( Character &p, item *it, map *here,
        const tripoint_bub_ms &where, const std::string &message,
        const ter_str_id &grave_ter )
{
    const bool grave = here->ter( where ) == grave_ter;
    int move_cost = 0;
    if( message.empty() ) {
        if( ccb::domains::maps::has_graffiti_at( *( here ), where ) ) {
            move_cost = 3 * ccb::domains::maps::graffiti_at( *( here ), where ).length();
            here->delete_graffiti( where );
            if( grave ) {
                p.add_msg_if_player( m_info, _( "You blur the inscription on the grave." ) );
            } else {
                p.add_msg_if_player( m_info, _( "You manage to get rid of the message on the surface." ) );
            }
        } else {
            return std::nullopt;
        }
    } else {
        here->set_graffiti( where, message );
        if( grave ) {
            p.add_msg_if_player( m_info, _( "You carve an inscription on the grave." ) );
        } else {
            p.add_msg_if_player( m_info, _( "You write a message on the surface." ) );
        }
        move_cost = 2 * message.length();
    }
    p.mod_moves( -move_cost );
    return it != nullptr ? 1 : 0;
}
} // namespace

static const flag_id json_flag_NO_MANUAL_ACTIVATION( "NO_MANUAL_ACTIVATION" );
static const ter_str_id ter_t_grave_new( "t_grave_new" );

std::optional<int> iuse::manage_exosuit( Character *p, item *it, const tripoint_bub_ms & )
{
    ccb::sim::WorldRuntime *const wr = p != nullptr ? p->world() : nullptr;
    if( p == nullptr || wr == nullptr || wr->primary_avatar() == nullptr || p != &wr->u() ) {
        return std::nullopt;
    }
    std::vector<item_pocket *> pockets = ccb::domains::items::get_container_pockets( *( it ) );
    if( pockets.empty() ) {
        ccb::sim::messages::push( wr, m_warning,
                                  _( "Your %s does not have any pockets to contain modules." ), it->tname() );
        return std::nullopt;
    }
    std::vector<ccb::protocol::ChoiceOption> pocket_opts;
    pocket_opts.reserve( pockets.size() );
    for( size_t i = 0; i < pockets.size(); ++i ) {
        std::string label = exosuit_pocket_name( pockets[i] );
        if( !pockets[i]->empty() ) {
            label += " [" + pockets[i]->all_items_top().front()->tname() + "]";
        }
        pocket_opts.push_back( { std::to_string( i ), std::move( label ), true } );
    }
    const ccb::protocol::ChoiceAnswer *const pkt_ans = ccb::sim::ChoiceSession::query_active(
                wr,
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse::exosuit_pocket", it->tname(), std::move( pocket_opts ) ) );
    if( !pkt_ans || pkt_ans->cancelled || !pkt_ans->selected_index ||
        *pkt_ans->selected_index < 0 ||
        static_cast<size_t>( *pkt_ans->selected_index ) >= pockets.size() ) {
        return std::nullopt;
    }

    item_pocket *const pkt = pockets[*pkt_ans->selected_index];
    const std::string pkt_name = exosuit_pocket_name( pkt );
    const pocket_data::FlagsSetType &flags = pkt->get_pocket_data()->get_flag_restrictions();
    if( flags.empty() ) {
        ccb::sim::messages::push(
            wr, m_info, "%s",
            string_format( _( "%s doesn't define any restrictions for modules!" ), pkt_name ) );
        return 0;
    }

    map &here = target_map( p );
    const bool not_empty = !pkt->empty();
    if( not_empty ) {
        item *const mod_it = pkt->all_items_top().front();
        const std::string mod_name = mod_it->tname();
        const bool can_activate = ( ccb::domains::items::has_relic_activation( *mod_it ) &&
                                    ccb::domains::items::can_use_relic( *mod_it, *p ) ) ||
                                  mod_it->type->has_use();
        const bool can_reload_mod = ccb::domains::items::is_reloadable( *mod_it ) &&
                                    ccb::domains::character::can_reload( *p, *mod_it );
        const bool can_unload_mod = !ccb::domains::items::is_container_empty( *mod_it );
        const std::vector<ccb::protocol::ChoiceOption> options = {
            { "unload_all", string_format( _( "Unload everything from this %s" ), pkt_name ), true },
            { "replace", string_format( _( "Replace the %s" ), mod_name ), true },
            { "toggle_activate", string_format( mod_it->active ? _( "Deactivate the %s" ) : _( "Activate the %s" ), mod_name ), can_activate },
            { "reload", string_format( _( "Reload the %s" ), mod_name ), can_reload_mod },
            { "unload_mod", string_format( _( "Unload the %s" ), mod_name ), can_unload_mod },
        };
        const ccb::protocol::ChoiceAnswer *const mod_ans = ccb::sim::ChoiceSession::query_active(
                    wr,
                    ccb::protocol::ChoiceSpec::select_one(
                        "iuse::exosuit_existing_mod",
                        _( "What to do with the existing module?" ), options ) );
        if( !mod_ans || mod_ans->cancelled || !mod_ans->selected_index ||
            *mod_ans->selected_index < 0 ||
            static_cast<size_t>( *mod_ans->selected_index ) >= options.size() ||
            !options[*mod_ans->selected_index].enabled ) {
            return std::nullopt;
        }
        const int action_idx = *mod_ans->selected_index;
        item_location loc_it = resolve_exosuit_mod_loc( *p, mod_it );
        if( action_idx == 0 ) {
            pkt->remove_items_if( [&p, &here]( const item & i ) {
                here.add_item_or_charges( p->pos_bub(), i );
                return true;
            } );
            p->mod_moves( -to_moves<int>( 5_seconds ) );
            return 0;
        } else if( action_idx == 2 ) {
            if( !!loc_it ) {
                avatar_action::use_item( *p, loc_it );
            }
            return 0;
        } else if( action_idx == 3 ) {
            if( !!loc_it ) {
                ccb::domains::game::reload( *wr, loc_it );
            }
            return 0;
        } else if( action_idx == 4 ) {
            if( !!loc_it ) {
                ccb::domains::character::unload( *p, loc_it );
            }
            return 0;
        }
    }

    const item_filter filter = [&flags, pkt, it]( const item & i ) {
        return i.has_any_flag( flags ) && ( pkt->empty() || !it->has_item( i ) ) &&
               pkt->can_contain( i ).success();
    };
    std::vector<item_location> candidates;
    for( item *i : p->items_with( filter ) ) {
        candidates.emplace_back( *p, i );
    }
    for( const tripoint_bub_ms &pt : here.points_in_radius( p->pos_bub(), pickup_range ) ) {
        for( item &i : here.i_at( pt ) ) {
            if( filter( i ) ) {
                candidates.emplace_back( map_cursor( here, pt ), &i );
            }
        }
    }
    if( candidates.empty() ) {
        ccb::sim::messages::push(
            wr, m_info, "%s", _( "You don't have anything compatible with this module!" ) );
        return 0;
    }
    std::vector<ccb::protocol::ChoiceOption> cand_opts;
    cand_opts.reserve( candidates.size() );
    for( size_t i = 0; i < candidates.size(); ++i ) {
        cand_opts.push_back( { std::to_string( i ), candidates[i]->tname(), true } );
    }
    const ccb::protocol::ChoiceAnswer *const attach_ans = ccb::sim::ChoiceSession::query_active(
                wr,
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse::exosuit_attach_module",
                    string_format( _( "Which module to attach to the %s?" ), pkt_name ),
                    std::move( cand_opts ) ) );
    if( !attach_ans || attach_ans->cancelled || !attach_ans->selected_index ||
        *attach_ans->selected_index < 0 ||
        static_cast<size_t>( *attach_ans->selected_index ) >= candidates.size() ) {
        return std::nullopt;
    }

    int moves = 0;
    if( not_empty ) {
        pkt->remove_items_if( [&p, &here]( const item & i ) {
            here.add_item_or_charges( p->pos_bub(), i );
            return true;
        } );
        moves += to_moves<int>( 5_seconds );
    }
    item_location &chosen_cand = candidates[*attach_ans->selected_index];
    ret_val<item *> rval = pkt->insert_item( *chosen_cand );
    if( rval.success() ) {
        chosen_cand.remove_item();
        moves += to_moves<int>( 5_seconds );
    } else {
        debugmsg( "Could not insert item \"%s\" into pocket \"%s\": %s",
                  chosen_cand->type_name(), pkt_name, rval.str() );
    }
    p->mod_moves( -moves );
    return 0;
}

std::optional<int> iuse::spray_can( Character *p, item *it, const tripoint_bub_ms & )
{
    map &here = target_map( p );

    const ccb::protocol::ChoiceAnswer *const dest_ans = ccb::sim::ChoiceSession::query_active(
                p != nullptr ? p->world() : nullptr,
                ccb::protocol::ChoiceSpec::target_coord( "iuse::spray_can", _( "Spray where?" ) ) );
    if( !dest_ans || dest_ans->cancelled || !dest_ans->target_coord ) {
        return std::nullopt;
    }
    const tripoint_bub_ms where = here.get_bub( tripoint_abs_ms(
                                      dest_ans->target_coord->x,
                                      dest_ans->target_coord->y,
                                      dest_ans->target_coord->z ) );
    const std::string default_text = ccb::domains::maps::has_graffiti_at( here, where ) ?
                                     ccb::domains::maps::graffiti_at( here, where ) : std::string();
    const ccb::protocol::ChoiceAnswer *const text_ans = ccb::sim::ChoiceSession::query_active(
                p != nullptr ? p->world() : nullptr,
                ccb::protocol::ChoiceSpec::text_input(
                    "iuse::graffiti", graffiti_prompt_text( _( "Spray what?" ) ), true, default_text ) );
    if( !text_ans || text_ans->cancelled ) {
        return std::nullopt;
    }

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad,
                              _( "Your attempt to perform a test spray with your %s is unsuccessful.  Nothing happens." ),
                              it->tname() );
        return std::nullopt;
    }

    return apply_ground_graffiti( *p, it, &here, where, text_ans->text_value, ter_t_grave_new );
}

std::optional<int> iuse::handle_ground_graffiti( Character &p, item *it, const std::string &prefix,
        map *here, const tripoint_bub_ms &where )
{
    const std::string default_text = ccb::domains::maps::has_graffiti_at( *( here ), where ) ?
                                     ccb::domains::maps::graffiti_at( *( here ), where ) : std::string();
    const ccb::protocol::ChoiceAnswer *const input_ans = ccb::sim::ChoiceSession::query_active(
                p.world(),
                ccb::protocol::ChoiceSpec::text_input(
                    "iuse::graffiti", graffiti_prompt_text( prefix ), true, default_text ) );
    if( !input_ans || input_ans->cancelled ) {
        return std::nullopt;
    }
    return apply_ground_graffiti( p, it, here, where, input_ans->text_value, ter_t_grave_new );
}

void use_function::dump_info( const item &it, std::vector<iteminfo> &dump,
                              const Character *who ) const
{
    if( actor != nullptr ) {
        actor->info_for_character( it, dump, who );
    }
}

ret_val<void> use_function::can_call( const Character &p, const item &it,
                                      const tripoint_bub_ms &pos ) const
{
    return use_function::can_call( p, it, &target_map( &p ), pos );
}

ret_val<void> use_function::can_call( const Character &p, const item &it,
                                      map *here, const tripoint_bub_ms &pos ) const
{
    if( actor == nullptr ) {
        return ret_val<void>::make_failure( _( "You can't do anything interesting with your %s." ),
                                            it.tname() );
    } else if( it.is_broken() ) {
        return ret_val<void>::make_failure( _( "Your %s is broken and won't activate." ),
                                            it.tname() );
    } else if( it.has_flag( json_flag_NO_MANUAL_ACTIVATION ) ) {
        return ret_val<void>::make_failure( _( "You can't do anything interesting with your %s." ),
                                            it.tname() );
    }
    return actor->can_use( p, it, here, pos );
}

std::optional<int> use_function::call( Character *p, item &it,
                                       const tripoint_bub_ms &pos ) const
{
    return use_function::call( p, it, &target_map( p ), pos );
}

bool iuse_actor::query_activation_choices( ccb::sim::WorldRuntime *,
        item_activation_choices &choices ) const
{
    choices = {};
    return supports_owned_activation();
}

bool iuse_actor::valid_activation_choices( const item_activation_choices &choices,
        const time_point & ) const
{
    return supports_owned_activation() && choices.empty();
}

std::optional<int> iuse_actor::use_with_choices( Character *p, item &it, map *here,
        const tripoint_bub_ms &pos, const item_activation_choices &choices ) const
{
    const time_point now = calendar::now(
                               p != nullptr &&
                               p->world() != nullptr ? p->world() : ( here != nullptr ? here->world() : nullptr ) );
    return valid_activation_choices( choices, now ) ? use( p, it, here, pos ) : std::nullopt;
}

std::optional<int> use_function::call( Character *p, item &it,
                                       map *here, const tripoint_bub_ms &pos,
                                       const item_activation_choices *choices ) const
{
    return choices ? actor->use_with_choices( p, it, here, pos, *choices ) :
           actor->use( p, it, here, pos );
}

