#include "domains/crafting/construction.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction_category.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/character/character.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/map/map.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/items/item_group.h"
#include "domains/iuse/iuse.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"


#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_world_ops.h"

static const construction_category_id construction_category_APPLIANCE( "APPLIANCE" );
static const construction_str_id construction_constr_veh( "constr_veh" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const morale_type morale_gravedigger( "morale_gravedigger" );
static const quality_id qual_CUT( "CUT" );
static const ter_str_id ter_t_lava( "t_lava" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );

namespace construct = ccb::internal::crafting_split::construct;
using ccb::internal::crafting_split::has_pre_terrain;
using ccb::internal::crafting_split::can_construct;

bool player_can_build( Character &you, const temp_crafting_inventory &inv, const construction &con,
                       const bool can_construct_skip )
{
    if( you.has_trait( trait_DEBUG_HS ) ) {
        return true;
    }

    if( !you.meets_skill_requirements( con ) ) {
        return false;
    }

    // check for construction spot can be skipped by using can_construct_skip
    return con.requirements->can_make_with_inventory( &you, inv, is_crafting_component, 1,
            craft_flags::none, false ) &&
           ( can_construct_skip || ( you.world() != nullptr && you.world()->active_map_context() &&
                                     can_construct( you.world()->current_map(), you, con ) ) );
}

bool can_construct( const map &here, const construction &con, const tripoint_bub_ms &p )
{
    // Both lock kinds: a craft's own tile and any tile supplying it a provider.
    const tripoint_abs_ms abs_p = here.get_abs( p );
    if( const craft_reservation_index *const idx = try_get_craft_reservations( here.world() ) ) {
        if( idx->craft_site_reserved( abs_p ) || idx->provider_tile_reserved( abs_p ) ) {
            return false;
        }
    }
    const furn_id &f = here.furn( p );
    const ter_id &t = here.ter( p );
    // pre-functions
    const ccb::sim::WorldRuntime *const world = here.world();
    if( !std::all_of( con.pre_specials.begin(), con.pre_specials.end(), [world, &p]( const auto & fn ) {
    return fn( world, p );
    } ) ) {
        return false;
    }
    if( !has_pre_terrain( here, con, p ) || // terrain type
        !has_pre_flags( con, f, t ) ) { // flags
        return false;
    }
    if( !con.post_terrain.empty() ) { // make sure the construction would actually do something
        if( con.post_is_furniture ) {
            return f != furn_id( con.post_terrain );
        } else {
            return t != ter_id( con.post_terrain );
        }
    }
    return true;
}

bool construction_accessible( Character &who, const construction &con,
                              const tripoint_abs_ms &position )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return false;
    }
    const map &here = who.world()->current_map();
    return here.inbounds( position ) && position.z() == who.posz() &&
           position != who.pos_abs() && square_dist( position, who.pos_abs() ) <= 1 &&
           !who.is_dead_state() && !ccb::domains::character::cant_do_mounted( who,  false ) &&
           ( who.has_trait( trait_DEBUG_HS ) ||
             ( who.meets_skill_requirements( con ) &&
               ( con.dark_craftable || who.fine_detail_vision_mod() <= 4 ) ) );
}

bool construction_selection::valid( Character &who ) const
{
    if( !id.is_valid() || !construction_accessible( who, id.obj(), position ) ||
        who.world() == nullptr || !who.world()->active_map_context() ) {
        return false;
    }
    map &here = who.world()->current_map();
    const tripoint_bub_ms at = here.get_bub( position );
    if( ccb::domains::maps::partial_con_at( here,  at ) || !can_construct( here, id.obj(), at ) ) {
        return false;
    }
    if( who.has_trait( trait_DEBUG_HS ) ) {
        return components.empty() && tools.empty();
    }
    auto selected_components = components;
    auto selected_tools = tools;
    return validate_requirement_selection( who, *id->requirements,
                                           selected_components, selected_tools );
}

std::optional<construction_selection> construction_selection::prepare( Character &who,
        const construction &con, const tripoint_abs_ms &position, bool automatic )
{
    construction_selection selected;
    selected.id = con.id;
    selected.position = position;
    if( !construction_accessible( who, con, position ) ||
        who.world() == nullptr || !who.world()->active_map_context() ) {
        return std::nullopt;
    }
    map &here = who.world()->current_map();
    const tripoint_bub_ms at = here.get_bub( position );
    if( ccb::domains::maps::partial_con_at( here,  at ) || !can_construct( here, con, at ) ) {
        return std::nullopt;
    }
    if( !who.has_trait( trait_DEBUG_HS ) ) {
        if( !con.requirements->can_make_with_inventory( &who, who.crafting_inventory(),
                is_crafting_component, 1, craft_flags::none, false ) ) {
            return std::nullopt;
        }
        temp_crafting_inventory nearby;
        nearby.form_from_map( who.pos_bub(), pickup_range, &who );
        for( const auto &group : con.requirements->get_components() ) {
            auto choice = ccb::domains::character::select_item_component( who,  group, 1, nearby, true,
                          is_crafting_component,
                          true, false, nullptr, automatic );
            if( choice.use_from == usage_from::cancel ) {
                return std::nullopt;
            }
            selected.components.push_back( choice );
        }
        for( const auto &group : con.requirements->get_tools() ) {
            auto choice = ccb::domains::character::select_tool_component( who,  group, 1, nearby, true, true,
                          false,
            []( int charges ) {
                return charges;
            }, automatic );
            if( choice.use_from == usage_from::cancel ) {
                return std::nullopt;
            }
            selected.tools.push_back( choice );
        }
    }
    return selected.valid( who ) ? std::make_optional( selected ) : std::nullopt;
}

std::optional<construction_selection> construction_selection::from_selection(
    Character &who, const JsonObject &data )
{
    construction_selection selected;
    data.read( "construction", selected.id, true );
    data.read( "position", selected.position, true );
    data.read( "components", selected.components, true );
    data.read( "tools", selected.tools, true );
    if( !selected.valid( who ) ) {
        return std::nullopt;
    }
    if( !who.has_trait( trait_DEBUG_HS ) ) {
        // Restore native component properties; only identity/count/source came
        // from the request, never recoverability or requirement policy.
        if( !validate_requirement_selection( who, *selected.id->requirements,
                                             selected.components, selected.tools ) ) {
            return std::nullopt;
        }
    }
    return selected;
}

void construction_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "construction", id );
    out.member( "position", position );
    out.member( "components", components );
    out.member( "tools", tools );
    out.end_object();
}

bool construction_selection::start( Character &who, bool server_owned ) const
{
    // Zone work replaces its real parent through assign_activity, which keeps
    // that parent's origin and progress in the backlog. Other activities must
    // still finish or be canceled before starting a construction.
    if( ( who.mind().activity &&
          ( !who.mind().activity.actor || !who.mind().activity.actor->allows_queued_construction() ) ) ||
        !valid( who ) ) {
        return false;
    }
    partial_con site;
    site.id = id.id();
    if( who.has_trait( trait_DEBUG_HS ) ) {
        for( const auto &group : id->requirements->get_components() ) {
            site.components.emplace_back( group.front().type );
        }
    } else {
        for( const auto &selected : components ) {
            auto consumed = who.consume_items( selected, 1, is_crafting_component );
            site.components.splice( site.components.end(), consumed );
        }
    }
    if( who.world() == nullptr || who.world()->active_map_context() == nullptr ) {
        return false;
    }
    map &here = who.world()->current_map();
    ccb::domains::maps::partial_con_set( here,  here.get_bub( position ), site );
    for( const auto &selected : tools ) {
        ccb::domains::character::consume_tools( who,  selected, 1 );
    }
    who.invalidate_crafting_inventory();
    who.invalidate_weight_carried_cache();
    who.assign_activity( build_construction_activity_actor( position, server_owned ? &who : nullptr ) );
    return true;
}

bool build_construction_activity_actor::need_choice( const std::string &key,
        const std::string &message, bool text )
{
    if( answers.count( key ) ) {
        return false;
    }
    decision = key;
    prompt = message;
    text_choice = text;
    return true;
}

bool build_construction_activity_actor::confirmed( const std::string &key ) const
{
    const auto answer = answers.find( key );
    return answer != answers.end() && answer->second == "yes";
}

bool build_construction_activity_actor::prepare_owned_turn( Character &who )
{
    if( !server_owned || view_only || who.getID() != owner_id || site_uid <= 0 ||
        !construction_type.is_valid() ||
        !construction_accessible( who, construction_type.obj(), construction_location ) ) {
        return false;
    }
    if( who.world() == nullptr || who.world()->active_map_context() == nullptr ) {
        return false;
    }
    map &here = who.world()->current_map();
    const tripoint_bub_ms at = here.get_bub( construction_location );
    const partial_con *site = ccb::domains::maps::partial_con_at( here,  at );
    if( !site || site->uid != site_uid || site->id != construction_type.id() ) {
        return false;
    }
    const auto &built = construction_type.obj();
    if( !decision.empty() ) {
        return true;
    }
    if( site->counter == 0 && built.do_turn_special == &construct::do_turn_deconstruct &&
        options_manager::get_option<bool>( who.world()->options(), "QUERY_DECONSTRUCT" ) ) {
        std::string detail;
        if( here.has_furn( at ) ) {
            const auto &f = here.furn( at ).obj();
            if( f.deconstruct && !f.base_item.is_null() ) {
                detail = f.deconstruct->potential_deconstruct_items( f, &who );
            }
        } else {
            const auto &t = here.ter( at ).obj();
            if( t.deconstruct && !t.base_item.is_null() ) {
                detail = t.deconstruct->potential_deconstruct_items( t, &who );
            }
        }
        if( !detail.empty() && need_choice( "deconstruct",
                                            string_format( _( "%s\nConfirm deconstruct?" ), detail ) ) ) {
            return true;
        }
    }
    if( site->counter < 10000000 && built.do_turn_special == &construct::do_turn_exhume &&
        !who.has_morale( morale_gravedigger ) && who.has_trait( trait_SPIRITUAL ) &&
        !who.has_flag( json_flag_PSYCHOPATH ) &&
        need_choice( "exhume", _( "Would you really touch the sacred resting place of the dead?" ) ) ) {
        return true;
    }
    if( site->counter >= 10000000 ) {
        for( const auto special : built.post_specials ) {
            if( special == &construct::done_vehicle &&
                need_choice( "vehicle_name", _( "Enter new vehicle name:" ), true ) ) {
                return true;
            }
            if( special == &construct::done_wiring &&
                need_choice( "reveal_wiring", _( "Also reveal all nearby wirings?" ) ) ) {
                return true;
            }
            if( ( special == &construct::done_dig_stair || special == &construct::done_mine_downstair ) &&
                here.ter( at + tripoint::below ) == ter_t_lava &&
                need_choice( "dig_lava", _( "The rock feels much warmer than normal.  Proceed?" ) ) ) {
                return true;
            }
        }
    }
    return true;
}

bool build_construction_activity_actor::apply_owned_choice( Character &who, const JsonObject &data )
{
    if( !prepare_owned_turn( who ) || decision.empty() || data.get_string( "decision" ) != decision ) {
        return false;
    }
    const std::string answer = text_choice ? data.get_string( "text" ) :
                               data.get_bool( "answer" ) ? "yes" : "no";
    if( answer.size() > 256 ) {
        return false;
    }
    answers[decision] = answer;
    decision.clear();
    prompt.clear();
    text_choice = false;
    return true;
}

namespace
{
bool confirm_dig_lava_before_completion(
    map &here, const tripoint_bub_ms &terp, const ::construction &built,
    const bool owned, Character &you, std::optional<bool> &dig_lava_choice )
{
    if( owned || here.ter( terp + tripoint::below ) != ter_t_lava ) {
        return true;
    }
    const bool digs_down = std::any_of( built.post_specials.begin(), built.post_specials.end(),
    []( const auto & special ) {
        return special == &construct::done_dig_stair ||
               special == &construct::done_mine_downstair;
    } );
    if( !digs_down ) {
        return true;
    }
    if( ccb::sim::active_choice_session( you.world() ) == nullptr ) {
        dig_lava_choice = false;
        return true;
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                you.world(),
                ccb::protocol::ChoiceSpec::confirm(
                    "construction::dig_lava",
                    _( "The rock feels much warmer than normal.  Proceed?" ) ) );
    if( ans == nullptr ) {
        return false;
    }
    dig_lava_choice = ans->confirmed && !ans->cancelled;
    return true;
}

struct construction_completion_choices {
    std::optional<bool> dig_lava;
    std::optional<std::string> vehicle_name;
    std::optional<bool> reveal_wiring;
    std::optional<std::string> grave_inscription;
};

bool collect_completion_choices_before_finish(
    map &here, const tripoint_bub_ms &terp, const ::construction &built,
    const bool owned, Character &you, construction_completion_choices &out )
{
    if( !confirm_dig_lava_before_completion( here, terp, built, owned, you, out.dig_lava ) ) {
        return false;
    }
    if( owned || ccb::sim::active_choice_session( you.world() ) == nullptr ) {
        return true;
    }
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( you.world() );
    for( const auto &special : built.post_specials ) {
        if( special == &construct::done_vehicle ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        you.world(),
                        ccb::protocol::ChoiceSpec::text_input(
                            "construction::done_vehicle", _( "Enter new vehicle name:" ) ) );
            if( ans == nullptr && cs->has_pending_choice() ) {
                return false;
            }
            out.vehicle_name = ( ans != nullptr && !ans->cancelled ) ? ans->text_value : std::string();
        } else if( special == &construct::done_wiring ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        you.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "construction::complete_wiring", _( "Also reveal all nearby wirings?" ) ) );
            if( ans == nullptr && cs->has_pending_choice() ) {
                return false;
            }
            out.reveal_wiring = ans != nullptr && ans->confirmed && !ans->cancelled;
        } else if( special == &construct::done_grave && you.has_quality( qual_CUT ) ) {
            const std::string prompt =
                string_format( _( "%s (Press ESC to cancel)" ),
                               _( "Inscribe something on the grave?" ) );
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        you.world(),
                        ccb::protocol::ChoiceSpec::text_input( "iuse::graffiti", prompt, true ) );
            if( ans == nullptr && cs->has_pending_choice() ) {
                return false;
            }
            out.grave_inscription =
                ( ans != nullptr && !ans->cancelled ) ? ans->text_value : std::string();
        }
    }
    return true;
}

void displace_construction_site_items( map &here, Character &you, const tripoint_bub_ms &terp )
{
    std::vector<tripoint_bub_ms> dump_spots;
    for( const tripoint_bub_ms &pt : here.points_in_radius( terp, 1 ) ) {
        if( here.can_put_items( pt ) && pt != terp ) {
            dump_spots.push_back( pt );
        }
    }
    if( dump_spots.empty() ) {
        debugmsg( "No space to displace items from construction finishing" );
        return;
    }
    const tripoint_bub_ms dump_spot = random_entry( you.world(), dump_spots );
    map_stack items = here.i_at( terp );
    for( map_stack::iterator it = items.begin(); it != items.end(); ) {
        here.add_item_or_charges( dump_spot, *it );
        it = items.erase( it );
    }
}
} // namespace

static void run_construction_post_specials(
    map &here, const tripoint_bub_ms &terp, const ::construction &built, const bool owned,
    const std::map<std::string, std::string> &choices,
    const construction_completion_choices &pre_choices, Character &you )
{
    const auto answer = [&]( const std::string & key ) -> std::optional<bool> {
        const auto found = choices.find( key );
        return owned && found != choices.end() ?
        std::make_optional( found->second == "yes" ) : std::nullopt;
    };
    for( const auto &special : built.post_specials ) {
        if( special == &construct::done_vehicle ) {
            if( owned ) {
                const auto name = choices.find( "vehicle_name" );
                construct::complete_vehicle( here, terp, name == choices.end() ? std::string() : name->second );
            } else if( pre_choices.vehicle_name.has_value() ) {
                construct::complete_vehicle( here, terp, *pre_choices.vehicle_name );
            } else {
                special( terp, you );
            }
        } else if( special == &construct::done_wiring ) {
            construct::complete_wiring( terp, you,
                                        owned ? answer( "reveal_wiring" ) : pre_choices.reveal_wiring );
        } else if( special == &construct::done_grave && pre_choices.grave_inscription.has_value() ) {
            construct::complete_grave( terp, you, pre_choices.grave_inscription );
        } else if( special == &construct::done_dig_stair ||
                   special == &construct::done_mine_downstair ) {
            construct::complete_digormine_stair( terp, special == &construct::done_dig_stair,
                                                 you, owned ? answer( "dig_lava" ) : pre_choices.dig_lava );
        } else {
            special( terp, you );
        }
    }
}

void build_construction_activity_actor::complete_construction( player_activity &act,
        Character &you )
{
    if( you.world() == nullptr || you.world()->active_map_context() == nullptr ) {
        you.clear_npc_activity_id();
        you.revert_after_activity();
        return;
    }
    map &here = you.world()->current_map();
    const tripoint_bub_ms terp = here.get_bub( construction_location );
    partial_con *pc = ccb::domains::maps::partial_con_at( here,  terp );
    if( !pc ) {
        debugmsg( "No partial construction found at activity placement in complete_construction()" );
        you.clear_npc_activity_id();
        you.revert_after_activity();
        if( you.tracks_activity_output_items() ) {
            you.set_moves( 0 );
        }
        return;
    }
    const ::construction &built = pc->id.obj();
    const bool owned = server_owned;
    const auto choices = answers;
    construction_completion_choices pre_choices;
    if( !collect_completion_choices_before_finish( here, terp, built, owned, you, pre_choices ) ) {
        return;
    }
    const auto award_xp = [&]( Character & practicer ) {
        for( const auto &pr : built.required_skills ) {
            practicer.practice( pr.first, static_cast<int>( ( 10 + 15 * pr.second ) *
                                ( 1 + built.time / 180000.0 ) ),
                                static_cast<int>( pr.second * 1.25 ) );
        }
    };

    award_xp( you );
    if( &you == &you.world()->player() || owned ) {
        for( Character *elem : ccb::domains::character::get_crafting_helpers( you ) ) {
            if( elem->meets_skill_requirements( built ) ) {
                ccb::sim::messages::push( you.world(),  m_info, _( "%s assists you with the work…" ),
                                          elem->get_name() );
            } else {
                ccb::sim::messages::push( you.world(),  m_info, _( "%s watches you work…" ), elem->get_name() );
            }

            award_xp( *elem );
        }
    }

    if( pc->id->category != construction_category_APPLIANCE &&
        pc->id->id != construction_constr_veh ) {
        ccb::domains::maps::partial_con_remove( here,  terp );
    }

    if( built.post_flags.count( "keep_items" ) == 0 ) {
        displace_construction_site_items( here, you, terp );
    }
    if( !built.post_terrain.empty() ) {
        if( built.post_is_furniture ) {
            here.furn_set( terp, furn_str_id( built.post_terrain ) );
        } else if( north_america::elevation_active( here.world() ) ) {
            const double altitude = north_america::altitude_at( here, terp );
            if( here.ter_set( terp, ter_str_id( built.post_terrain ) ) ) {
                north_america::extend_foundation( here, terp, altitude );
            }
        } else {
            here.ter_set( terp, ter_str_id( built.post_terrain ) );
        }
    }

    if( built.byproduct_item_group ) {
        here.spawn_items( you.pos_bub(), item_group::items_from( *built.byproduct_item_group,
                          calendar::now( you.world() != nullptr ? you.world() : here.world() ) ) );
    }

    ccb::sim::messages::push( you.world(),  m_info, _( "%s finished construction: %s." ),
                              you.disp_name( false, true ),
                              built.group->name() );
    act.set_to_null();
    you.body_state().recoil = MAX_RECOIL;
    run_construction_post_specials( here, terp, built, owned, choices, pre_choices, you );
}

void prompt_partial_construction( Character &you, tripoint_bub_ms const &examp )
{
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return;
    }
    map &here = you.world()->current_map();
    if( partial_con *const pc = ccb::domains::maps::partial_con_at( here,  examp ) ) {
        if( you.fine_detail_vision_mod() > 4 &&
            !you.has_trait( trait_DEBUG_HS ) ) {
            ccb::sim::messages::push( you.world(),  m_info, _( "It is too dark to construct right now." ) );
            return;
        }
        const construction &built = pc->id.obj();
        // windows.h defines IGNORE; use lower-case local enumerators.
        enum options {
            resume,
            cancel,
            ignore,
        };
        //~ $1 - task name, $2 - percentage complete
        const std::string menu_text = string_format( _( "%1$s    %2$d%% complete" ),
                                      built.group->name(), pc->counter / 100000 );
        const std::vector<ccb::protocol::ChoiceOption> prompt_options = {
            { "resume", string_format( _( "Resume %s" ), built.group->name() ), true },
            { "cancel", string_format( _( "Cancel %s" ), built.group->name() ), true },
            { "ignore", _( "Ignore" ), true }
        };
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                    you.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "construction::partial_con", menu_text, prompt_options ) );
        const int select_ret = ( ans != nullptr && !ans->cancelled && ans->selected_index )
                               ? *ans->selected_index : ignore;

        if( you.world() != nullptr && you.world()->mp_hooks() != nullptr &&
            you.world()->mp_hooks()->is_client_mode( *you.world() ) &&
            &you == you.world()->primary_character() &&
            ( select_ret == resume || select_ret == cancel ) ) {
            const tripoint_abs_ms examp_abs = here.get_abs( examp );
            you.world()->mp_hooks()->client_change_construction(
                *you.world(),
                ccb::protocol::world_coord{ examp_abs.x(), examp_abs.y(), examp_abs.z() },
                pc->uid, select_ret == cancel );
            return;
        }
        switch( select_ret ) {
            case resume: {
                you.assign_activity( build_construction_activity_actor( here.get_abs( examp ) ) );
                return;
            }

            case cancel: {
                for( const item &it : pc->components ) {
                    here.add_item_or_charges( you.pos_bub(), it );
                }
                ccb::domains::maps::partial_con_remove( here,  examp );
                return;
            }

            case ignore:
                [[fallthrough]];
            default:
                return;
        }
    }
}
