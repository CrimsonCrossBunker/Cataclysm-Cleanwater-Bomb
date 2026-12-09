#include "domains/iexamine/iexamine_actors.h"

#include "domains/iexamine/iexamine.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/items/ammo_effect.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/combat/explosion.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iexamine/iexamine_internal.h"
#include "domains/map/line.h"
#include "protocol/command.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/messages.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/vehicle_appliance.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_combat_ops.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine actor requires Character bound to an active WorldRuntime map" );
}
} // namespace

static const activity_id ACT_MORTAR_AIMING( "ACT_MORTAR_AIMING" );

static const ter_str_id ter_t_door_metal_c( "t_door_metal_c" );
static const ter_str_id ter_t_door_metal_locked( "t_door_metal_locked" );

void appliance_convert_examine_actor::load( const JsonObject &jo, const std::string & )
{
    optional( jo, false, "furn_set", furn_set );
    optional( jo, false, "ter_set", ter_set );
    mandatory( jo, false, "item", appliance_item );
}

void appliance_conversion_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "origin", origin );
    out.member( "target", target );
    out.member( "appliance", appliance );
    out.member( "direction", direction );
    out.end_object();
}

void appliance_conversion_selection::deserialize( const JsonObject &data )
{
    data.read( "origin", origin, true );
    data.read( "target", target, true );
    data.read( "appliance", appliance, true );
    data.read( "direction", direction );
}

void appliance_convert_examine_actor::call( Character &you, const tripoint_bub_ms &examp ) const
{
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    appliance_conversion_selection choice{ you.pos_abs(),
                                           tool_activity_target::capture( here, here.get_abs( examp ) ), appliance_item, std::nullopt
                                         };
    const auto still_there = [&]() {
        return lifetime && context && you.pos_abs() == choice.origin && choice.target.matches( here );
    };
    const std::optional<bool> connect_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine_actors::connect_appliance",
            string_format( _( "Connect %s to grid?" ), item::nname( appliance_item ) ) );
    if( !connect_ans || !*connect_ans || !still_there() ) {
        return;
    }
    const vpart_id part = vpart_appliance_from_item( appliance_item );
    if( part.is_valid() && part->has_flag( "HALF_CIRCLE_LIGHT" ) ) {
        ccb::protocol::ChoiceSpec dir_spec = ccb::protocol::ChoiceSpec::target_coord(
                "iexamine_actors::appliance_direction",
                _( "Select facing direction:" ), {}, true );
        dir_spec.prompt_key = "relative_dir";
        dir_spec.suggested_target = ccb::protocol::world_coord{ 1, 0, 0 };
        const ccb::protocol::ChoiceAnswer *const dir_ans = ccb::sim::ChoiceSession::query_active(
                you.world(), std::move( dir_spec ) );
        if( dir_ans == nullptr || dir_ans->cancelled || !dir_ans->target_coord ||
            ( dir_ans->target_coord->x == 0 && dir_ans->target_coord->y == 0 ) ||
            !still_there() ) {
            return;
        }
        const units::angle dir = normalize( atan2(
                                                point( dir_ans->target_coord->x, dir_ans->target_coord->y ) ) );
        choice.direction = units::to_degrees( dir );
    }
    ccb::sim::WorldRuntime *const wr = you.world();
    if( still_there() &&
        ( wr == nullptr || &you != &wr->u() || wr->mp_hooks() == nullptr ||
          !wr->mp_hooks()->client_appliance_conversion( *wr, choice ) ) ) {
        execute( you, here, choice );
    }
}

bool appliance_convert_examine_actor::execute( Character &who, map &here,
        const appliance_conversion_selection &choice )
{
    const tripoint_abs_ms position = choice.target.position;
    const tripoint_abs_ms origin = who.pos_abs();
    const ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() : here.world();
    const craft_reservation_index *const res_idx = try_get_craft_reservations( wr );
    if( who.mind().activity || who.get_moves() <= 0 || who.is_dead_state() || ccb::domains::character::cant_do_mounted( who,  false ) ||
        who.has_effect( efftype_id( "incorporeal" ) ) || origin != choice.origin ||
        origin.z() != position.z() || !here.inbounds( position ) || square_dist( origin, position ) > 1 ||
        ( res_idx != nullptr &&
          ( res_idx->provider_tile_reserved( position ) ||
            res_idx->craft_site_reserved( position ) ) ) ) {
        return false;
    }
    const tripoint_bub_ms tile = here.get_bub( position );
    if( !here.has_loaded_submap( tile ) || here.veh_at( tile ) ||
        ( wr != nullptr && wr->creatures() != nullptr &&
          wr->creatures()->creature_at( position, true ) ) ||
        !choice.target.matches( here ) ) {
        return false;
    }
    const iexamine_actor *examined = here.has_furn( tile ) ?
                                     here.furn( tile )->find_examine_actor( "appliance_convert" ) :
                                     here.ter( tile )->find_examine_actor( "appliance_convert" );
    return examined != nullptr &&
           examined->try_execute_appliance_conversion( who, here, tile, choice );
}

static bool prepare_hydronic_boiler_water( Character &who, map &here, const tripoint_bub_ms &tile,
        const vpart_id &part, const std::optional<furn_id> &furn_set,
        std::optional<item> &base, std::vector<item *> &stored_water )
{
    if( !furn_set || !part->has_flag( "HYDRONIC_BOILER" ) || here.furn( tile )->keg_capacity <= 0_ml ) {
        return true;
    }
    static const itype_id water( "water" );
    static const itype_id clean_water( "water_clean" );
    int charges = 0;
    double temperature_sum = 0.0;
    bool clean = true;
    const ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() : here.world();
    for( item &liquid : here.i_at( tile ) ) {
        if( !liquid.made_of_from_type( phase_id::LIQUID ) || liquid.charges <= 0 ) {
            continue;
        }
        if( liquid.typeId() != water && liquid.typeId() != clean_water ) {
            who.add_msg_if_player( _( "Drain liquids other than water before connecting the heater." ) );
            return false;
        }
        if( craft_reservation::contains_reserved( wr, liquid ) ) {
            who.add_msg_if_player( _( "The stored water is reserved for a craft." ) );
            return false;
        }
        stored_water.push_back( &liquid );
        charges += liquid.charges;
        const double degrees = liquid.temperature > units::from_kelvin( 0 ) ?
                               units::to_celsius( liquid.temperature ) : 15.0;
        temperature_sum += degrees * liquid.charges;
        clean = clean && liquid.typeId() == clean_water && liquid.poison == 0;
    }
    if( charges > 0 ) {
        const int per_liter = ccb::domains::items::charges_per_volume( item( water ), 1000_ml );
        if( per_liter <= 0 ) {
            return false;
        }
        base.emplace( part->base_item );
        store_boiler_water( *base, static_cast<double>( charges ) / per_liter,
                            temperature_sum / charges, clean );
    }
    return true;
}

bool appliance_convert_examine_actor::try_execute_appliance_conversion(
    Character &who, map &here, const tripoint_bub_ms &tile,
    const appliance_conversion_selection &choice ) const
{
    if( appliance_item != choice.appliance || !choice.appliance.is_valid() ||
        ( furn_set && !furn_set->is_valid() ) ||
        ( ter_set && !ter_set->is_valid() ) ) {
        return false;
    }
    const vpart_id part = vpart_appliance_from_item( appliance_item );
    if( !part.is_valid() || part->base_item != appliance_item ||
        part->has_flag( "HALF_CIRCLE_LIGHT" ) != choice.direction.has_value() ||
        ( choice.direction &&
          ( !std::isfinite( *choice.direction ) || *choice.direction < 0 || *choice.direction >= 360 ) ) ) {
        return false;
    }
    const ter_t &terrain = ter_set ? ter_set->obj() : here.ter( tile ).obj();
    if( terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
        terrain.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
        return false;
    }

    const auto direction = choice.direction ? std::make_optional( units::from_degrees(
            *choice.direction ) ) :
                           std::nullopt;
    std::optional<item> base;
    std::vector<item *> stored_water;
    if( !prepare_hydronic_boiler_water( who, here, tile, part, furn_set, base, stored_water ) ) {
        return false;
    }
    if( !place_appliance( here, tile, part, who, base, direction ) ) {
        return false;
    }
    // Install first so a failed placement leaves the original tile and contents intact.
    for( item *const liquid : stored_water ) {
        here.i_rem( tile, liquid );
    }
    if( ter_set ) {
        here.ter_set( tile, *ter_set );
    }
    if( furn_set ) {
        here.furn_set( tile, *furn_set );
    }
    return true;
}

void appliance_convert_examine_actor::finalize() const
{
    if( furn_set && !furn_set->is_valid() ) {
        debugmsg( "Invalid furniture id %s in appliance_convert action", furn_set->str() );
    }
    if( ter_set && !ter_set->is_valid() ) {
        debugmsg( "Invalid terrain id %s in appliance_convert action", ter_set->str() );
    }

    if( !appliance_item.is_valid() ) {
        debugmsg( "Invalid appliance item %s in appliance_convert action", appliance_item.str() );
    } else if( !vpart_appliance_from_item( appliance_item ).is_valid() ) {
        // This will never actually trigger now, but is here if the semantics of vpart_appliance_from_item change
        debugmsg( "In appliance_convert action, %s does not correspond to an appliance",
                  appliance_item.str() );
    }
}

std::unique_ptr<iexamine_actor> appliance_convert_examine_actor::clone() const
{
    return std::make_unique<appliance_convert_examine_actor>( *this );
}

std::optional<item_location> cardreader_examine_actor::select_card_to_consume(
    ccb::sim::WorldRuntime *rt, const std::vector<item_location> &cards ) const
{
    if( !consume || cards.empty() ) {
        return std::nullopt;
    }
    std::vector<item_location> opts;
    for( const item_location &it : cards ) {
        const auto stacks = [&it]( const item_location & compare ) {
            return it->stacks_with( *compare );
        };
        if( std::any_of( opts.begin(), opts.end(), stacks ) ) {
            continue;
        }
        opts.push_back( it );
    }

    if( opts.size() == 1 ) {
        return opts[0];
    }

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( opts.size() );
    for( size_t i = 0; i < opts.size(); ++i ) {
        options.push_back( { std::to_string( i ), opts[i]->tname(), true } );
    }
    const int chosen = ccb::internal::iexamine_split::query_menu_index(
                           rt, "iexamine_actors::consume_card", _( "Use which item?" ),
                           std::move( options ), false );
    if( chosen >= 0 && static_cast<size_t>( chosen ) < opts.size() ) {
        return opts[chosen];
    }
    return std::nullopt;
}

std::vector<item_location> cardreader_examine_actor::get_cards( Character &you,
        const tripoint_bub_ms &examp )const
{
    std::vector<item_location> ret;

    for( const item_location &it : you.all_items_loc() ) {
        const auto has_card_flag = [&it]( const flag_id & flag ) {
            return it->has_flag( flag );
        };
        if( std::none_of( allowed_flags.begin(), allowed_flags.end(), has_card_flag ) ) {
            continue;
        }
        if( omt_allowed_radius ) {
            tripoint_abs_omt cardloc = coords::project_to<coords::omt>(
                                           it->get_var( "spawn_location", tripoint_abs_ms::min ) );
            // Cards without a location are treated as valid
            if( cardloc == tripoint_abs_omt::min ) {
                ret.push_back( it );
                continue;
            }
            int dist = rl_dist( cardloc.xy(),
                                coords::project_to<coords::omt>( target_map( you ).get_abs( examp ) ).xy() );
            if( dist > *omt_allowed_radius ) {
                continue;
            }
        }

        ret.push_back( it );
    }

    return ret;
}

/**
 * Use id/hack reader. Using an id despawns turrets.
 */
void cardreader_examine_actor::call( Character &you, const tripoint_bub_ms &examp ) const
{
    bool open = false;
    map &here = target_map( you );

    std::vector<item_location> cards = get_cards( you, examp );
    std::optional<bool> card_ans = false;
    if( !cards.empty() ) {
        card_ans = ccb::internal::iexamine_split::query_confirm(
                       you.world(), "iexamine_actors::cardreader", _( query_msg ) );
        if( !card_ans ) {
            return;
        }
    }

    if( !cards.empty() && *card_ans ) {
        bool would_open = map_regen;
        if( !would_open ) {
            const tripoint_range<tripoint_bub_ms> points = here.points_in_radius( examp, radius );
            for( const tripoint_bub_ms &tmp : points ) {
                if( terrain_changes.count( here.ter( tmp ).id() ) > 0 ||
                    furn_changes.count( here.furn( tmp ).id() ) > 0 ) {
                    would_open = true;
                    break;
                }
            }
        }
        std::optional<item_location> card_to_consume;
        if( would_open && consume ) {
            card_to_consume = select_card_to_consume( you.world(), cards );
            if( !card_to_consume ) {
                return;
            }
        }

        you.mod_moves( -to_moves<int>( 1_seconds ) );
        if( map_regen ) {
            open = true;
            tripoint_abs_omt omt_pos( coords::project_to<coords::omt>( here.get_abs( examp ) ) );
            const ret_val<void> has_colliding_vehicle = run_mapgen_update_func( here.world(),
                mapgen_id, omt_pos, {}, nullptr, false );
            if( !has_colliding_vehicle.success() ) {
                debugmsg( "Failed to apply magen function %s, collision with %s", mapgen_id.str(),
                          has_colliding_vehicle.str() );
            }
            if( here.world() != nullptr ) {
                set_queued_points( *here.world() );
            }
            here.set_seen_cache_dirty( examp );
            here.set_transparency_cache_dirty( examp.z() );
        } else {
            const tripoint_range<tripoint_bub_ms> points = here.points_in_radius( examp, radius );
            for( const tripoint_bub_ms &tmp : points ) {
                const auto ter_iter = terrain_changes.find( here.ter( tmp ).id() );
                const auto furn_iter = furn_changes.find( here.furn( tmp ).id() );
                if( ter_iter != terrain_changes.end() ) {
                    here.ter_set( tmp, ter_iter->second );
                    open = true;
                }
                if( furn_iter != furn_changes.end() ) {
                    here.furn_set( tmp, furn_iter->second );
                    open = true;
                }
            }
        }
        ccb::sim::WorldRuntime *const wr = you.world() != nullptr ? you.world() : here.world();
        if( despawn_monsters && wr != nullptr && wr->creatures() != nullptr ) {
            std::vector<monster *> to_remove;
            for( monster &critter : wr->creatures()->all_monsters() ) {
                // Check 1) same overmap coords, 2) turret, 3) hostile
                if( coords::project_to<coords::omt>( here.get_abs( critter.pos_bub() ) ) ==
                    coords::project_to<coords::omt>( here.get_abs( examp ) ) &&
                    critter.has_flag( mon_flag_ID_CARD_DESPAWN ) &&
                    critter.attitude_to( you ) == Creature::Attitude::HOSTILE ) {
                    to_remove.push_back( &critter );
                }
            }
            for( monster *critter : to_remove ) {
                wr->creatures()->remove( *critter );
            }
        }
        if( open ) {
            ccb::sim::messages::push( you.world(), m_info, "%s", _( success_msg ) );
            if( card_to_consume ) {
                card_to_consume->remove_item();
            }
        } else {
            ccb::sim::messages::push( you.world(), m_info, "%s", _( redundant_msg ) );
        }
    } else if( allow_hacking && iexamine::can_hack( you ) ) {
        const std::optional<bool> hack_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine_actors::cardreader_hack",
                _( "Attempt to hack this card-reader?" ) );
        if( hack_ans && *hack_ans ) {
            iexamine::try_start_hacking( you, examp );
        }
    } else if( !allow_hacking && iexamine::can_hack( you ) ) {
        ccb::sim::messages::push( you.world(), m_info, "%s", _( "This card-reader cannot be hacked." ) );
    }
}

void cardreader_examine_actor::load( const JsonObject &jo, const std::string & )
{
    mandatory( jo, false, "flags", allowed_flags );
    optional( jo, false, "consume_card", consume, true );
    optional( jo, false, "allow_hacking", allow_hacking, true );
    optional( jo, false, "despawn_monsters", despawn_monsters, true );
    optional( jo, false, "omt_allowed_radius", omt_allowed_radius );
    if( jo.has_string( "mapgen_id" ) ) {
        optional( jo, false, "mapgen_id", mapgen_id );
        map_regen = true;
    } else {
        optional( jo, false, "radius", radius, 3 );
        optional( jo, false, "terrain_changes", terrain_changes );
        optional( jo, false, "furn_changes", furn_changes );
    }
    optional( jo, false, "query", query, true );
    optional( jo, false, "query_msg", query_msg );
    mandatory( jo, false, "success_msg", success_msg );
    mandatory( jo, false, "redundant_msg", redundant_msg );

}

void cardreader_examine_actor::finalize() const
{
    if( allowed_flags.empty() ) {
        debugmsg( "Cardreader examine actor has no allowed card flags." );
    }

    for( const flag_id &flag : allowed_flags ) {
        if( !flag.is_valid() ) {
            debugmsg( "Cardreader uses flag %s that does not exist!", flag.str() );
        }
    }

    if( terrain_changes.empty() && furn_changes.empty() && mapgen_id.is_empty() ) {
        debugmsg( "Cardreader examine actor does not change either terrain or furniture" );
    }

    if( query && query_msg.empty() ) {
        debugmsg( "Cardreader is told to query, yet does not have a query message defined." );
    }

    if( allow_hacking && ( !furn_changes.empty() || terrain_changes.size() != 1 ||
                           terrain_changes.count( ter_t_door_metal_locked ) != 1 ||
                           terrain_changes.at( ter_t_door_metal_locked ) != ter_t_door_metal_c ) ) {
        debugmsg( "Cardreader allows hacking, but activities different that if hacked." );
    }
}

std::unique_ptr<iexamine_actor> cardreader_examine_actor::clone() const
{
    return std::make_unique<cardreader_examine_actor>( *this );
}

namespace
{
class lua_platform_examine_actor final : public iexamine_actor
{
    public:
        lua_platform_examine_actor( std::string target_kind, std::string target_id,
                                    std::string owner, std::string handler,
                                    std::string label ) :
            iexamine_actor( "lua_platform" ), target_kind_( std::move( target_kind ) ),
            target_id_( std::move( target_id ) ), owner_( std::move( owner ) ),
            handler_( std::move( handler ) ) {
            name = no_translation( label.empty() ? "Examine" : label );
        }

        void load( const JsonObject &, const std::string & ) override {}

        void call( Character &character, const tripoint_bub_ms &position ) const override {
            ccb::sim::scripting::active_domain_script_port( character.world() )
            .invoke_examine_handler(
                target_kind_, target_id_, owner_, handler_, character,
                ccb::sim::scripting::to_domain_point3( position ) );
        }

        void finalize() const override {}

        std::unique_ptr<iexamine_actor> clone() const override {
            return std::make_unique<lua_platform_examine_actor>( *this );
        }

    private:
        std::string target_kind_;
        std::string target_id_;
        std::string owner_;
        std::string handler_;
};
} // namespace

std::unique_ptr<iexamine_actor> make_lua_examine_actor( std::string target_kind,
        std::string target_id, std::string owner, std::string handler, std::string label )
{
    return std::make_unique<lua_platform_examine_actor>( std::move( target_kind ),
            std::move( target_id ), std::move( owner ), std::move( handler ), std::move( label ) );
}

void eoc_examine_actor::call( Character &, const tripoint_bub_ms & ) const
{
}

void eoc_examine_actor::load( const JsonObject &jo, const std::string & )
{
    if( jo.has_member( "effect_on_conditions" ) ) {
        static_cast<void>( jo.get_member( "effect_on_conditions" ) );
    }
}

void eoc_examine_actor::finalize() const
{
}

std::unique_ptr<iexamine_actor> eoc_examine_actor::clone() const
{
    return std::make_unique<eoc_examine_actor>( *this );
}

void mortar_examine_actor::call( Character &you, const tripoint_bub_ms &examp ) const
{
    map &here = target_map( you );

    dialogue d( talker::create( you ), nullptr );

    if( has_condition && !condition( d ) ) {
        ccb::sim::messages::push( you.world(),  condition_fail_msg.translated() );
        return;
    }

    item_location loc = ccb::internal::iexamine_split::query_nearby_or_inv_item(
            you, here, "iexamine_actors::mortar_projectile", _( "Fire what?" ),
            pickup_range, _( "You have no valid ammunition to fire!" ),
    [&]( const item_location & cand ) {
        return cand->is_ammo() &&
               std::find( ammo_type.begin(), ammo_type.end(), cand->ammo_type() ) != ammo_type.end();
    },
    true );
    if( !loc ) {
        return;
    }

    if( loc == item_location::nowhere ) {
        return;
    }

    const int aim_range = range / 24;
    const tripoint_abs_omt pos_omt = project_to<coords::omt>( here.get_abs( examp ) );
    const std::optional<ccb::protocol::world_coord> target_wc =
        ccb::sim::prompts::omap_choose_point_from(
            "Pick a target.", { pos_omt.x(), pos_omt.y(), pos_omt.z() }, false, aim_range );
    if( !target_wc ) {
        return;
    }
    const tripoint_abs_omt target( target_wc->x, target_wc->y, target_wc->z );

    if( rl_dist( you.pos_abs_omt(), target ) <=
        std::ceil( static_cast<float>( MAX_VIEW_DISTANCE ) / ( 2 * SEEX ) ) ) {
        ccb::sim::messages::push( you.world(),  _( "Target is too close." ) );
        return;
    }
    time_duration aim_dur = aim_duration.evaluate( d );
    you.assign_activity( ACT_MORTAR_AIMING, to_moves<int>( aim_dur ) );

    tripoint_abs_ms target_abs_ms = project_to<coords::ms>( target );

    const int deviation = ( aim_deviation.evaluate( d ) * rl_dist( you.pos_abs(), target_abs_ms ) / 2 );
    // aim at the center of OMT, but with some deviation
    // we just assume mortar projectiles fall at 90 degrees, duh
    target_abs_ms.x() += rng_float( you.world(),  12 + deviation, 12 - deviation );
    target_abs_ms.y() += rng_float( you.world(),  12 + deviation, 12 - deviation );
    // we can have edge cases with it if, for example, we target radio tower (high building, but with small profile)
    if( you.world() != nullptr && you.world()->overmaps() != nullptr ) {
        target_abs_ms.z() = you.world()->overmaps()->highest_omt_point(
                                project_to<coords::omt>( target_abs_ms ) );
    }

    for( ammo_effect_str_id ammo_eff : ccb::domains::items::ammo_data( *
            ( loc.get_item() ) )->ammo->ammo_effects ) {
        if( ammo_eff.obj().aoe_explosion_data.power > 0 ) {
            ccb::sim::WorldRuntime *const rt = you.world() != nullptr ? you.world() : here.world();
            if( rt != nullptr && rt->timed_events() != nullptr ) {
                rt->timed_events()->add(
                    timed_event_type::EXPLOSION,
                    calendar::now( *rt ) + flight_time.evaluate( d ) + aim_dur,
                    target_abs_ms, ammo_eff.obj().aoe_explosion_data );
            }
        }

    }

    const std::string ammunition_id = loc->typeId().str();
    loc->charges--;
    if( loc->charges <= 0 ) {
        loc.remove_item();
    }

    const tripoint_abs_ms source_abs_ms = here.get_abs( examp );
    ccb::sim::scripting::active_domain_script_port( you.world() ).dispatch_native_hook(
    "on_mortar_fired", {
        { "character", static_cast<const Character *>( &you ) },
        {
            "source", ccb::sim::scripting::DomainCallbackPoint( "abs_ms", source_abs_ms )
        },
        {
            "target", ccb::sim::scripting::DomainCallbackPoint( "abs_ms", target_abs_ms )
        },
        {
            "furniture", ccb::sim::scripting::DomainCallbackId {
                "furniture", here.furn( examp ).id().str()
            }
        },
        {
            "ammunition", ccb::sim::scripting::DomainCallbackId {
                "item", ammunition_id
            }
        }
    } );
}

void mortar_examine_actor::load( const JsonObject &jo, const std::string &src )
{
    mandatory( jo, false, "ammo", ammo_type );
    mandatory( jo, false, "range", range );
    if( jo.has_member( "condition" ) ) {
        read_condition( jo, "condition", condition, false );
        has_condition = true;
    }
    optional( jo, false, "condition_fail_msg", condition_fail_msg,
              to_translation( "You can't use this mortar." ) );

    optional( jo, false, "aim_deviation", aim_deviation, 0.0f );
    optional( jo, false, "aim_duration", aim_duration, 0_seconds );
    optional( jo, false, "flight_time", flight_time, 0_seconds );

    if( const auto marker = jo.get_member_opt( "//ccb_lua_mortar" ) ) {
        if( marker->has_source_file() ) {
            marker->throw_error( "mortar callbacks are reserved for ordered Lua definitions" );
        }
        const JsonObject callbacks = jo.get_object( "//ccb_lua_mortar" );
        if( callbacks.has_string( "condition" ) ) {
            condition = [owner = src, handler = callbacks.get_string( "condition" )](
            const const_dialogue & d ) {
                return ccb::sim::scripting::active_domain_script_port( d.world() )
                       .invoke_mortar_condition_handler( owner, handler, d ).value_or( false );
            };
            has_condition = true;
        }
        if( callbacks.has_string( "aim_duration" ) ) {
            aim_duration.min.val = runtime_duration_provider{
                [owner = src, handler = callbacks.get_string( "aim_duration" )](
                    const const_dialogue & d )
                {
                    const double turns = ccb::sim::scripting::active_domain_script_port( d.world() )
                                         .invoke_mortar_number_handler( owner, handler, d ).value_or( 0.0 );
                    return time_duration::from_turns( std::lround( std::max( 0.0, turns ) ) );
                }
            };
        }
        if( callbacks.has_string( "aim_deviation" ) ) {
            aim_deviation.min.val = runtime_dbl_provider{
                [owner = src, handler = callbacks.get_string( "aim_deviation" )](
                    const const_dialogue & d )
                {
                    return ccb::sim::scripting::active_domain_script_port( d.world() )
                           .invoke_mortar_number_handler( owner, handler, d ).value_or( 0.0 );
                }
            };
        }
    }

    if( jo.has_member( "effect_on_conditions" ) ) {
        static_cast<void>( jo.get_member( "effect_on_conditions" ) );
    }
}

void mortar_examine_actor::finalize() const
{
    for( ammotype ammo : ammo_type ) {
        if( !ammo.is_valid() ) {
            debugmsg( "Invalid ammo type: %s", ammo.str() );
        }
    }
}

std::unique_ptr<iexamine_actor> mortar_examine_actor::clone() const
{
    return std::make_unique<mortar_examine_actor>( *this );
}
