#include "domains/items/pickup.h"

#include <algorithm>
#include <array>
#include <vector>

#include "activities/actor_defs_study_loot.h"
#include "activities/player_activity.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/character.h"
#include "domains/game/world_ops.h"
#include "domains/items/auto_pickup.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/options.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "item.h"
#include "sim/world/world_runtime.h"

static const zone_type_id zone_type_NO_AUTO_PICKUP( "NO_AUTO_PICKUP" );

static void autopickup_on_world( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                                 const bool include_rules )
{
    Character &player = wr.player();
    map &local = wr.current_map();

    if( local.i_at( p ).empty() &&
        !options_manager::get_option<bool>( wr.options(), "AUTO_PICKUP_ADJACENT" ) ) {
        return;
    }
    std::vector<item_stack::iterator> here;
    map_stack mapitems = local.i_at( p );
    here.reserve( mapitems.size() );
    for( item_stack::iterator it = mapitems.begin(); it != mapitems.end(); ++it ) {
        here.push_back( it );
    }
    if( options_manager::get_option<bool>( wr.options(), "AUTO_PICKUP_ADJACENT" ) &&
        player.pos_bub() == p ) {
        static constexpr std::array<direction, 8> adjacentDir = {
            direction::NORTH, direction::NORTHEAST, direction::EAST,
            direction::SOUTHEAST, direction::SOUTH, direction::SOUTHWEST,
            direction::WEST, direction::NORTHWEST
        };
        for( const direction &elem : adjacentDir ) {
            const tripoint_rel_ms apos( point_rel_ms( displace_XY( elem ) ), 0 );
            autopickup_on_world( wr, p + apos, include_rules );
        }
    }
    if( ccb::domains::game::check_zone( wr, zone_type_NO_AUTO_PICKUP, tripoint_bub_ms( p ) ) ||
        local.has_flag( ter_furn_flag::TFLAG_SEALED, p ) ) {
        return;
    }
    drop_locations selected_items =
        auto_pickup::select_items( local, here, tripoint_bub_ms( p ), include_rules );
    if( selected_items.empty() ) {
        return;
    }
    std::vector<int> quantities;
    std::vector<item_location> target_items;
    target_items.reserve( selected_items.size() );
    quantities.reserve( selected_items.size() );
    for( drop_location &selected : selected_items ) {
        item *it = selected.first.get_item();
        if( ccb::domains::character::can_pickWeight_partial( player, *it, false ) &&
            ccb::domains::character::can_stash_partial( player, *it, false ) ) {
            target_items.push_back( selected.first );
            const int qty = it->count_by_charges()
                            ? ( selected.second > 0 ? std::min( it->charges, selected.second )
                                : it->charges )
                            : 0;
            quantities.push_back( qty );
        }
    }
    if( target_items.empty() ) {
        return;
    }
    pickup_activity_actor actor( target_items, quantities, player.pos_bub(), true );
    player.assign_activity( actor );
    player.mind().activity.auto_resume = true;
}

void Pickup::autopickup( ccb::sim::WorldRuntime &world, const tripoint_bub_ms &p,
                         const bool include_rules )
{
    autopickup_on_world( world, p, include_rules );
}

int Pickup::cost_to_move_item( const Character &who, const item &it )
{
    int ret = 50;
    if( who.is_armed() ) {
        ret += 20;
    }
    const int delta_weight = units::to_gram( it.weight() - who.weight_capacity() );
    ret += std::max( 0, delta_weight / 100 );
    return std::min( 400, ret );
}

void Pickup::pick_info::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "total_bulk_volume", total_bulk_volume );
    jsout.member( "src_type", static_cast<int>( src_type ) );
    jsout.member( "src_pos", src_pos );
    jsout.member( "src_container", src_container );
    jsout.member( "dst", dst );
    jsout.member( "highlight", highlight );
    jsout.member( "extra_moves_per_distance", extra_moves_per_distance );
    jsout.member( "picked_up_volume", picked_up_volume );
    jsout.member( "max_volume", max_volume );
    jsout.member( "picked_up_mass", picked_up_mass );
    jsout.member( "max_mass", max_mass );
    jsout.end_object();
}

void Pickup::pick_info::deserialize( const JsonObject &jsobj )
{
    int src_type_ = 0;
    jsobj.read( "total_bulk_volume", total_bulk_volume );
    jsobj.read( "src_type", src_type_ );
    src_type = static_cast<item_location::type>( src_type_ );
    jsobj.read( "src_pos", src_pos );
    jsobj.read( "src_container", src_container );
    jsobj.read( "dst", dst );
    jsobj.read( "highlight", highlight );
    jsobj.read( "extra_moves_per_distance", extra_moves_per_distance );
    jsobj.read( "picked_up_volume", picked_up_volume );
    jsobj.read( "max_volume", max_volume );
    jsobj.read( "picked_up_mass", picked_up_mass );
    jsobj.read( "max_mass", max_mass );
}

void Pickup::pick_info::set_src( const map &here, const item_location &src_ )
{
    src_pos = src_.pos_bub( here );
    src_container = src_.parent_item();
    src_type = src_.where();
}

void Pickup::pick_info::set_dst( const item_location &dst_ )
{
    dst = dst_;
}

bool Pickup::give_item( Character &giver, Character &receiver, item_location source )
{
    if( &giver == &receiver || !source || !source.held_by( giver ) ||
        giver.posz() != receiver.posz() || rl_dist( giver.pos_abs(), receiver.pos_abs() ) > 1 ||
        source->made_of( phase_id::LIQUID ) ||
        ( !ccb::domains::character::can_stash( receiver, *source ) &&
          ( receiver.has_weapon() || !receiver.can_wield( *source ).success() ) ) ) {
        return false;
    }
    const int receiver_moves = receiver.get_moves();
    const on_out_of_scope restore_receiver_moves( [&]() {
        receiver.set_moves( receiver_moves );
    } );
    if( !source.obtain( receiver ) ) {
        return false;
    }
    giver.mod_moves( -100 );
    return true;
}
