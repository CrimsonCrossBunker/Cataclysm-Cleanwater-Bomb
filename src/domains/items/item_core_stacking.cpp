
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include <algorithm>
#include <cstdlib>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enum_bitset.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/iexamine/iexamine.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/mill.h"
#include "domains/items/item_category.h"
#include "domains/items/item_group.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_transformation.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"


static const itype_id itype_barrel_small( "barrel_small" );

bool ccb::domains::items::display_stacked_with( const item &item_self,  const item &rhs,
        bool check_components )
{
    return !item_self.count_by_charges() && item_self.stacks_with( rhs, check_components );
}

bool ccb::domains::items::can_combine( const item &item_self,  const item &rhs )
{
    if( item_self.runtime_state().damage_ != rhs.runtime_state().damage_ ) {
        return false;
    }
    if( !item_self.get_contents().empty() || !rhs.get_contents().empty() ) {
        return false;
    }
    if( !item_self.count_by_charges() ) {
        return false;
    }
    if( !item_self.stacks_with( rhs, true, true ) ) {
        return false;
    }
    return true;
}

bool ccb::domains::items::combine( item &item_self,  const item &rhs )
{
    if( !ccb::domains::items::can_combine( item_self,  rhs ) ) {
        return false;
    }
    if( item_self.made_of_from_type( phase_id::LIQUID ) ) {
        // A liquid batch without ownership can mix with an owned batch.
        // Keep the available record regardless of which batch was in the tank first.
        if( item_self.runtime_state().owner.is_null() ) {
            item_self.runtime_state().owner = rhs.runtime_state().owner;
        }
        if( item_self.runtime_state().old_owner.is_null() ) {
            item_self.runtime_state().old_owner = rhs.runtime_state().old_owner;
        }
    }
    if( ccb::domains::items::has_temperature( item_self ) ) {
        if( ccb::domains::items::goes_bad( item_self ) ) {
            //use maximum rot between the two
            const time_point lhs_stamp = item_self.runtime_state().last_temp_check != calendar::turn_zero
                                         ? item_self.runtime_state().last_temp_check
                                         : ccb::domains::items::birthday( item_self );
            const time_point rhs_stamp = rhs.runtime_state().last_temp_check != calendar::turn_zero
                                         ? rhs.runtime_state().last_temp_check
                                         : ccb::domains::items::birthday( rhs );
            ccb::domains::items::set_relative_rot( item_self,
                                                   std::max( ccb::domains::items::get_relative_rot( item_self ),
                                                           ccb::domains::items::get_relative_rot( rhs ) ), std::max( lhs_stamp, rhs_stamp ) );
        }
        const float lhs_energy = ccb::domains::items::get_item_thermal_energy( item_self );
        const float rhs_energy = ccb::domains::items::get_item_thermal_energy( rhs );
        if( rhs_energy > 0 && lhs_energy > 0 ) {
            const float combined_specific_energy = ( lhs_energy + rhs_energy ) / ( to_gram(
                    item_self.weight() ) + to_gram( rhs.weight() ) );
            ccb::domains::items::set_item_specific_energy( item_self,
                    units::from_joule_per_gram( combined_specific_energy ) );
        }

        if( item_self.item_counter > 0 || rhs.item_counter > 0 ) {
            item_self.item_counter = ( static_cast<double>( item_self.item_counter ) * item_self.charges +
                                       static_cast<double>
                                       ( rhs.item_counter ) * rhs.charges ) / ( item_self.charges + rhs.charges );
        }
    }
    item_self.charges += rhs.charges;
    if( !rhs.has_flag( flag_NO_PARASITES ) ) {
        item_self.unset_flag( flag_NO_PARASITES );
    }
    return true;
}

bool ccb::domains::items::same_for_rle( const item &item_self,  const item &rhs )
{
    if( item_self.type != rhs.type ) {
        return false;
    }
    if( item_self.charges != rhs.charges ) {
        return false;
    }
    if( !item_self.get_contents().empty_with_no_mods() || !rhs.get_contents().empty_with_no_mods() ) {
        return false;
    }
    if( ccb::domains::items::has_link_data( item_self ) ||
        ccb::domains::items::has_link_data( rhs ) ) {
        return false;
    }
    if( ccb::domains::items::has_itype_variant( item_self,
            false ) != ccb::domains::items::has_itype_variant( rhs,  false ) ||
        ( ccb::domains::items::has_itype_variant( item_self,  false ) &&
          ccb::domains::items::has_itype_variant( rhs,  false ) &&
          ccb::domains::items::itype_variant( item_self ).id != ccb::domains::items::itype_variant(
              rhs ).id ) ) {
        return false;
    }
    return item_self.stacks_with( rhs, true, false, false, 0, 999, true );
}

namespace
{

bool _stacks_whiteblacklist( item const &lhs, item const &rhs )
{
    bool wbl = false;
    if( lhs.get_contents().size() == rhs.get_contents().size() ) {
        std::vector<item_pocket const *> const lpkts = ccb::domains::items::get_container_pockets( lhs );
        std::vector<item_pocket const *> const rpkts = ccb::domains::items::get_container_pockets( rhs );
        if( lpkts.size() == rpkts.size() ) {
            wbl = true;
            for( std::size_t i = 0; i < lpkts.size(); i++ ) {
                wbl &= lpkts[i]->settings.get_item_whitelist() == rpkts[i]->settings.get_item_whitelist() &&
                       lpkts[i]->settings.get_item_blacklist() == rpkts[i]->settings.get_item_blacklist() &&
                       lpkts[i]->settings.get_category_whitelist() == rpkts[i]->settings.get_category_whitelist() &&
                       lpkts[i]->settings.get_category_blacklist() == rpkts[i]->settings.get_category_blacklist();
                if( !wbl ) {
                    break;
                }
            }
        }
    }
    return wbl;
}

bool _stacks_weapon_mods( item const &lhs, item const &rhs )
{
    item const *const lb = lhs.is_gun() ? ccb::domains::items::gunmod_find( lhs,
                           itype_barrel_small ) : nullptr;
    item const *const rb = rhs.is_gun() ? ccb::domains::items::gunmod_find( rhs,
                           itype_barrel_small ) : nullptr;
    constexpr uint64_t mask = static_cast<uint64_t>( hot_flag_bit::REMOVED_STOCK ) |
                              static_cast<uint64_t>( hot_flag_bit::DIAMOND );
    return ( ( lb && rb ) || ( !lb && !rb ) ) &&
           ( lhs.combined_hot_flags() & mask ) == ( rhs.combined_hot_flags() & mask );
}

bool _stacks_location_hint( item const &lhs, item const &rhs )
{
    static const std::string omt_loc_var = "spawn_location";
    const tripoint_abs_ms this_loc( lhs.get_var( omt_loc_var, tripoint_abs_ms::max ) );
    const tripoint_abs_ms that_loc( rhs.get_var( omt_loc_var, tripoint_abs_ms::max ) );
    if( this_loc == that_loc ) {
        return true;
    } else if( this_loc != tripoint_abs_ms::max && that_loc != tripoint_abs_ms::max ) {
        const ccb::sim::WorldRuntime *const world =
            lhs.runtime_state().world != nullptr ? lhs.runtime_state().world
            : rhs.runtime_state().world;
        if( world == nullptr || world->primary_avatar() == nullptr ) {
            return false;
        }
        const tripoint_abs_ms player_loc( world->player().pos_abs() );
        const int this_dist = rl_dist( player_loc, this_loc );
        const int that_dist = rl_dist( player_loc, that_loc );
        static const auto get_bucket = []( const int dist ) {
            if( dist < 1 ) {
                return 0;
            } else if( dist < 6 ) {
                return 1;
            } else if( dist < 30 ) {
                return 2;
            } else {
                return 3;
            }
        };
        return get_bucket( this_dist ) == get_bucket( that_dist );
    }
    return false;
}

bool _stacks_location_precise_closest_city( item const &lhs, item const &rhs )
{
    // Skip the closest_city sort unless both items can actually display the segment.
    constexpr uint64_t bit = static_cast<uint64_t>( hot_flag_bit::LOC_CITY );
    if( !( lhs.combined_hot_flags() & bit ) || !( rhs.combined_hot_flags() & bit ) ) {
        return true;
    }
    static const std::string omt_loc_var = "spawn_location";
    const tripoint_abs_ms this_loc( lhs.get_var( omt_loc_var, tripoint_abs_ms::invalid ) );
    const tripoint_abs_ms that_loc( rhs.get_var( omt_loc_var, tripoint_abs_ms::invalid ) );
    if( this_loc == that_loc ) {
        return true;
    } else if( this_loc != tripoint_abs_ms::invalid && that_loc != tripoint_abs_ms::invalid ) {
        const ccb::sim::WorldRuntime *const world =
            lhs.runtime_state().world != nullptr ? lhs.runtime_state().world
            : rhs.runtime_state().world;
        if( world == nullptr || world->overmaps() == nullptr ) {
            return false;
        }
        overmapbuffer &omb = *world->overmaps();
        const tripoint_abs_omt this_omt = project_to<coords::omt>( this_loc );
        const tripoint_abs_sm this_sm = project_to<coords::sm>( this_omt );
        const city_reference this_city = omb.closest_city( this_sm );

        const tripoint_abs_omt that_omt = project_to<coords::omt>( that_loc );
        const tripoint_abs_sm that_sm = project_to<coords::sm>( that_omt );
        const city_reference that_city = omb.closest_city( that_sm );

        return this_city.city == that_city.city;
    }
    return false;
}

bool _stacks_rot( item const &lhs, item const &rhs, bool combine_liquid )
{
    // Stack items that fall into the same "bucket" of freshness.
    // Distant buckets are larger than near ones.
    const ccb::sim::WorldRuntime *const world = lhs.runtime_state().world != nullptr
            ? lhs.runtime_state().world
            : rhs.runtime_state().world;
    std::pair<int, clipped_unit> my_clipped_time_to_rot =
        clipped_time( world, std::max( ccb::domains::items::get_shelf_life( lhs ) -
                                       ccb::domains::items::get_rot( lhs ),
                                       0_seconds ) );
    std::pair<int, clipped_unit> other_clipped_time_to_rot =
        clipped_time( world, std::max( ccb::domains::items::get_shelf_life( rhs ) -
                                       ccb::domains::items::get_rot( rhs ),
                                       0_seconds ) );

    return ( ( combine_liquid && lhs.made_of_from_type( phase_id::LIQUID ) &&
               rhs.made_of_from_type( phase_id::LIQUID ) ) ||
             my_clipped_time_to_rot == other_clipped_time_to_rot ) &&
           ccb::domains::items::rotten( lhs ) == ccb::domains::items::rotten( rhs );
}

bool _stacks_mushy_dirty( item const &lhs, item const &rhs )
{
    constexpr uint64_t mushy = static_cast<uint64_t>( hot_flag_bit::MUSHY );
    constexpr uint64_t dirty = static_cast<uint64_t>( hot_flag_bit::DIRTY );
    return ( lhs.combined_hot_flags() & mushy ) == ( rhs.combined_hot_flags() & mushy ) &&
           ( lhs.own_hot_flags() & dirty ) == ( rhs.own_hot_flags() & dirty );
}

bool _stacks_food_status( item const &lhs, item const &rhs )
{
    return ( ccb::domains::items::is_fresh( lhs ) == ccb::domains::items::is_fresh( rhs ) ||
             ccb::domains::items::is_going_bad( lhs ) == ccb::domains::items::is_going_bad( rhs ) ||
             ccb::domains::items::rotten( lhs ) == ccb::domains::items::rotten( rhs ) ) &&
           _stacks_mushy_dirty( lhs, rhs );
}

bool _stacks_food_traits( item const &lhs, item const &rhs )
{
    constexpr uint64_t mask = static_cast<uint64_t>( hot_flag_bit::HIDDEN_POISON ) |
                              static_cast<uint64_t>( hot_flag_bit::HIDDEN_HALLU );
    return ( !lhs.is_food() && !rhs.is_food() ) ||
           ( lhs.is_food() && rhs.is_food() &&
             ( lhs.combined_hot_flags() & mask ) == ( rhs.combined_hot_flags() & mask ) );
}

bool _stacks_food_irradiated( item const &lhs, item const &rhs )
{
    constexpr uint64_t bit = static_cast<uint64_t>( hot_flag_bit::IRRADIATED );
    return ( lhs.combined_hot_flags() & bit ) == ( rhs.combined_hot_flags() & bit );
}

bool _stacks_food_perishable( item const &lhs, item const &rhs, bool check_cat )
{
    constexpr uint64_t bit = static_cast<uint64_t>( hot_flag_bit::INEDIBLE );
    return !check_cat || ( !lhs.is_food() && !rhs.is_food() ) ||
           ( lhs.is_food() && rhs.is_food() &&
             ccb::domains::items::goes_bad( lhs ) == ccb::domains::items::goes_bad( rhs ) &&
             ( lhs.combined_hot_flags() & bit ) == ( rhs.combined_hot_flags() & bit ) );
}

bool _stacks_clothing_size( item const &lhs, item const &rhs )
{
    constexpr uint64_t mask = static_cast<uint64_t>( hot_flag_bit::FIT ) |
                              static_cast<uint64_t>( hot_flag_bit::VARSIZE );
    const ccb::sim::WorldRuntime *const world =
        lhs.runtime_state().world != nullptr ? lhs.runtime_state().world
        : rhs.runtime_state().world;
    if( world == nullptr || world->primary_avatar() == nullptr ) {
        return ( lhs.combined_hot_flags() & mask ) == ( rhs.combined_hot_flags() & mask );
    }
    Character &u = world->u();
    item::sizing const u_sizing = ccb::domains::items::get_sizing( lhs,  u );
    return u_sizing == ccb::domains::items::get_sizing( rhs,  u ) &&
           ( u_sizing == item::sizing::ignore ||
             ( lhs.combined_hot_flags() & mask ) == ( rhs.combined_hot_flags() & mask ) );
}

bool _stacks_wetness( item const &lhs, item const &rhs, bool precise )
{
    return lhs.wetness == rhs.wetness || ( !precise && ( lhs.wetness > 0 ) == ( rhs.wetness > 0 ) );
}

bool _stacks_cbm_status( item const &lhs, item const &rhs )
{
    constexpr uint64_t mask = static_cast<uint64_t>( hot_flag_bit::NO_PACKED ) |
                              static_cast<uint64_t>( hot_flag_bit::NO_STERILE );
    return ( !ccb::domains::items::is_bionic( lhs ) && !ccb::domains::items::is_bionic( rhs ) ) ||
           ( ccb::domains::items::is_bionic( lhs ) && ccb::domains::items::is_bionic( rhs ) &&
             ( lhs.combined_hot_flags() & mask ) == ( rhs.combined_hot_flags() & mask ) );
}

bool _stacks_ethereal( item const &lhs, item const &rhs )
{
    static const std::string varname( "ethereal" );
    return ( !lhs.ethereal && !rhs.ethereal ) ||
           ( lhs. ethereal && rhs.ethereal && lhs.get_var( varname, 0 ) == rhs.get_var( varname, 0 ) );
}

bool _stacks_ups( item const &lhs, item const &rhs )
{
    constexpr uint64_t bit = static_cast<uint64_t>( hot_flag_bit::USE_UPS );
    return ( !lhs.is_tool() && !rhs.is_tool() ) ||
           ( lhs.is_tool() && rhs.is_tool() &&
             ( lhs.combined_hot_flags() & bit ) == ( rhs.combined_hot_flags() & bit ) );
}

bool _stacks_mods( item const &lhs, item const &rhs )
{
    const std::vector<const item *> this_mods = ccb::domains::items::mods( lhs );
    const std::vector<const item *> that_mods = ccb::domains::items::mods( rhs );
    if( lhs.is_armor() && rhs.is_armor() &&
        ccb::domains::items::has_clothing_mod( lhs ) != ccb::domains::items::has_clothing_mod( rhs ) ) {
        return false;
    }
    if( this_mods.size() != that_mods.size() ) {
        return false;
    }
    for( const item *it1 : this_mods ) {
        bool match = false;
        const bool i1_isnull = it1 == nullptr;
        for( const item *it2 : that_mods ) {
            const bool i2_isnull = it2 == nullptr;
            if( i1_isnull != i2_isnull ) {
                continue;
            } else if( it1 == it2 || it1->typeId() == it2->typeId() ) {
                match = true;
                break;
            }
        }
        if( !match ) {
            return false;
        }
    }
    return true;
}

bool _stacks_variant( item const &lhs, item const &rhs )
{
    return ( !ccb::domains::items::has_itype_variant( lhs ) &&
             !ccb::domains::items::has_itype_variant( rhs ) ) ||
           ( ccb::domains::items::has_itype_variant( lhs ) && ccb::domains::items::has_itype_variant( rhs ) &&
             ccb::domains::items::itype_variant( lhs ).id == ccb::domains::items::itype_variant( rhs ).id );
}

bool _stacks_components( item const &lhs, item const &rhs, bool check_components )
{
    return ( !check_components && !lhs.is_comestible() && !lhs.is_craft() ) ||
           // Only check if at least one item isn't using the default recipe or is comestible
           ( lhs.components.empty() && rhs.components.empty() ) ||
           ( ccb::domains::items::get_uncraft_components( lhs ) == ccb::domains::items::get_uncraft_components(
                 rhs ) );
}

void _stacks_apply_tail_segments( const item &lhs, const item &rhs, bool same_type,
                                  bool combine_liquid, bool check_cat, bool check_components,
                                  tname::segment_bitset &bits )
{
    const bool this_goes_bad = ccb::domains::items::goes_bad( lhs );
    const bool that_goes_bad = ccb::domains::items::goes_bad( rhs );
    if( this_goes_bad && that_goes_bad ) {
        if( same_type ) {
            bits.set( tname::segments::FOOD_STATUS,
                      _stacks_rot( lhs, rhs, combine_liquid ) && _stacks_mushy_dirty( lhs, rhs ) );
        } else {
            bits.set( tname::segments::FOOD_STATUS, _stacks_food_status( lhs, rhs ) );
        }
        bits.set( tname::segments::FOOD_IRRADIATED, _stacks_food_irradiated( lhs, rhs ) );
    } else if( !this_goes_bad && !that_goes_bad ) {
        bits.set( tname::segments::FOOD_STATUS );
        bits.set( tname::segments::FOOD_IRRADIATED );
    }

    bits.set( tname::segments::FOOD_TRAITS, _stacks_food_traits( lhs, rhs ) );
    bits.set( tname::segments::CORPSE,
              ( lhs.runtime_state().corpse_ptr() == nullptr && rhs.runtime_state().corpse_ptr() == nullptr ) ||
              ( lhs.runtime_state().corpse_ptr() != nullptr && rhs.runtime_state().corpse_ptr() != nullptr &&
                lhs.runtime_state().corpse_ptr()->id == rhs.runtime_state().corpse_ptr()->id &&
                lhs.runtime_state().corpse_name_ref() == rhs.runtime_state().corpse_name_ref() ) );
    bits.set( tname::segments::FOOD_PERISHABLE, _stacks_food_perishable( lhs, rhs, check_cat ) );
    bits.set( tname::segments::CLOTHING_SIZE, _stacks_clothing_size( lhs, rhs ) );
    bits.set( tname::segments::BROKEN, lhs.is_broken() == rhs.is_broken() );
    // In-progress crafts are always distinct items. Easier to handle for the player,
    // and there shouldn't be that many items of this type around anyway.
    bits.set( tname::segments::CRAFT, !lhs.runtime_state().craft_data_ &&
              !rhs.runtime_state().craft_data_ );
    bits.set( tname::segments::COMPONENTS, same_type &&
              _stacks_components( lhs, rhs, check_components ) );
    bits.set( tname::segments::LINK,
              ccb::domains::items::link_length( lhs ) == ccb::domains::items::link_length( rhs ) &&
              ccb::domains::items::max_link_length( lhs ) == ccb::domains::items::max_link_length( rhs ) );
    bits.set( tname::segments::MODS, _stacks_mods( lhs, rhs ) );
    // checking browsed status is not necessary, equal vars are checked earlier
    const bool lhs_estorage = ccb::domains::items::is_estorage( lhs );
    const bool rhs_estorage = ccb::domains::items::is_estorage( rhs );
    // Non-estorage pairs short-circuit true (printer skips segment); mixed pairs
    // stay false so aggregated headers drop free-mem when grouped with non-estorage.
    bits.set( tname::segments::EMEMORY,
              lhs_estorage == rhs_estorage &&
              ( !lhs_estorage ||
                ( ccb::domains::items::occupied_ememory( lhs ) == ccb::domains::items::occupied_ememory( rhs ) &&
                  ccb::domains::items::total_ememory( lhs ) == ccb::domains::items::total_ememory( rhs ) ) ) );
    bits.set( tname::segments::last_segment );
}

} // namespace

stacking_info item::stacks_with( const item &rhs, bool check_components, bool combine_liquid,
                                 bool check_cat, int depth, int maxdepth, bool precise ) const
{
    // A mixed liquid can retain the sole non-null ownership record. Conflicting
    // records and ordinary item stacks still need identical ownership.
    if( runtime_state_.owner != rhs.runtime_state().owner ||
        runtime_state_.old_owner != rhs.runtime_state().old_owner ) {
        if( !combine_liquid || type != rhs.type || !made_of_from_type( phase_id::LIQUID ) ||
            ( !runtime_state_.owner.is_null() && !rhs.runtime_state().owner.is_null() &&
              runtime_state_.owner != rhs.runtime_state().owner ) ||
            ( !runtime_state_.old_owner.is_null() && !rhs.runtime_state().old_owner.is_null() &&
              runtime_state_.old_owner != rhs.runtime_state().old_owner ) ) {
            return {};
        }
    }
    if( count_by_charges() && ( !ccb::domains::items::container_type_pockets_empty( *this ) ||
                                !ccb::domains::items::container_type_pockets_empty( rhs ) ) ) {
        return {};
    }

    if( runtime_state_.color_grading_override != rhs.runtime_state().color_grading_override ) {
        return {};
    }

    // Type mismatch cannot stack without a CATEGORY check.
    if( type != rhs.type && !check_cat ) {
        return {};
    }

    tname::segment_bitset bits;
    if( type == rhs.type ) {
        bits.set( tname::segments::TYPE );
        bits.set( tname::segments::WHEEL_DIAMETER );
        bits.set( tname::segments::WHITEBLACKLIST, _stacks_whiteblacklist( *this, rhs ) );
    }

    bits.set( tname::segments::CATEGORY,
              !check_cat ||
              ccb::domains::items::get_category_of_contents( *this,  depth, maxdepth ).get_id() ==
              ccb::domains::items::get_category_of_contents( rhs,  depth, maxdepth ).get_id() );

    if( check_cat && bits.none() ) {
        return {};
    }

    bits.set( tname::segments::VARIANT, _stacks_variant( *this, rhs ) );
    bool const same_type = bits[tname::segments::TYPE] && bits[tname::segments::VARIANT];

    bits.set( tname::segments::RELIC, ccb::domains::items::is_same_relic( *this,  rhs ) );

    // This function is also used to test whether items counted by charges should be merged, for that
    // check the, the charges must be ignored. In all other cases (tools/guns), the charges are important.
    bits.set( tname::segments::CHARGES,
              same_type && ( count_by_charges() || charges == rhs.charges ) );
    bits.set( tname::segments::FAVORITE_PRE, is_favorite == rhs.is_favorite );
    bits.set( tname::segments::FAVORITE_POST, is_favorite == rhs.is_favorite );
    bits.set( tname::segments::DURABILITY,
              damage_level( precise ) == rhs.damage_level( precise ) &&
              runtime_state_.degradation_ == rhs.runtime_state().degradation_ );
    bits.set( tname::segments::BURN, burnt == rhs.burnt );
    bits.set( tname::segments::ACTIVE, active == rhs.active );
    const bool both_empty_vars = tags_state_.item_vars.empty() && rhs.tags_state().item_vars.empty();
    bits.set( tname::segments::ACTIVITY_OCCUPANCY,
              both_empty_vars ||
              ( get_var( "activity_var", "" ) == rhs.get_var( "activity_var", "" ) &&
                get_var( "activity_owner_id", "" ) == rhs.get_var( "activity_owner_id", "" ) ) );
    bits.set( tname::segments::FILTHY, is_filthy() == rhs.is_filthy() );
    bits.set( tname::segments::WETNESS, _stacks_wetness( *this, rhs, precise ) );
    bits.set( tname::segments::WEAPON_MODS, _stacks_weapon_mods( *this, rhs ) );

    if( combine_liquid && same_type && ccb::domains::items::has_temperature( *this ) &&
        made_of_from_type( phase_id::LIQUID ) ) {
        // we can combine liquids of same type and different temperatures
        bits.set( tname::segments::TAGS, equal_ignoring_elements( rhs.get_flags(), get_flags(),
        { flag_COLD, flag_FROZEN, flag_HOT, flag_NO_PARASITES, flag_FROM_FROZEN_LIQUID } ) );
        bits.set( tname::segments::TEMPERATURE );
    } else {
        bits.set( tname::segments::TEMPERATURE, ccb::domains::items::is_same_temperature( *this,  rhs ) );
        bits.set( tname::segments::TAGS, tags_state_.item_tags == rhs.tags_state().item_tags );
    }

    bits.set( tname::segments::CUSTOM_ITEM_PREFIX, bits[tname::segments::TAGS] );
    bits.set( tname::segments::CUSTOM_ITEM_SUFFIX, bits[tname::segments::TAGS] );

    bits.set( tname::segments::FAULTS, faults == rhs.faults );
    bits.set( tname::segments::FAULTS_SUFFIX, faults == rhs.faults );
    bits.set( tname::segments::TECHNIQUES, tags_state_.techniques == rhs.tags_state().techniques );
    bits.set( tname::segments::OVERHEAT,
              ccb::domains::items::overheat_symbol( *this ) == ccb::domains::items::overheat_symbol( rhs ) );
    bits.set( tname::segments::DIRT,
              both_empty_vars || get_var( "dirt", 0 ) == rhs.get_var( "dirt", 0 ) );
    bits.set( tname::segments::SEALED,
              ccb::domains::items::all_pockets_sealed( *this ) == ccb::domains::items::all_pockets_sealed(
                  rhs ) );
    bits.set( tname::segments::CBM_STATUS, _stacks_cbm_status( *this, rhs ) );
    bits.set( tname::segments::BROKEN, is_broken() == rhs.is_broken() );
    bits.set( tname::segments::UPS, _stacks_ups( *this, rhs ) );
    // Guns that differ only by dirt, shot count, or firing cadence can still stack,
    // but other item_vars such as label/note will prevent stacking.
    // CAMERA_*_PHOTOS_count and EIPC_RECIPES_count are derived caches; not part of identity.
    static const std::set<std::string> ignore_keys = { "dirt", "shot_counter", "gun_rpm_fired_turn", "spawn_location", "ethereal", "last_act_by_char_id", "activity_var", "activity_owner_id", "CAMERA_EXTENDED_PHOTOS_count", "CAMERA_MONSTER_PHOTOS_count", "EIPC_RECIPES_count" };
    bits.set( tname::segments::TRAITS, template_traits == rhs.template_traits );
    bits.set( tname::segments::VARS,
              both_empty_vars ||
              map_equal_ignoring_keys( *tags_state_.item_vars, *rhs.tags_state().item_vars, ignore_keys ) );
    bits.set( tname::segments::ETHEREAL, _stacks_ethereal( *this, rhs ) );
    bits.set( tname::segments::LOCATION_HINT, _stacks_location_hint( *this, rhs ) );
    bits.set( tname::segments::LOCATION_PRECISE_CLOSEST_CITY,
              _stacks_location_precise_closest_city( *this, rhs ) );

    _stacks_apply_tail_segments( *this, rhs, same_type, combine_liquid, check_cat, check_components,
                                 bits );

    // only check contents if everything else matches
    bool const b_contents =
        ( bits | tname::tname_contents ).all() && contents.stacks_with( rhs.contents, depth, maxdepth );
    bits.set( tname::segments::CONTENTS, b_contents );
    bits.set( tname::segments::CONTENTS_FULL, b_contents );
    bits.set( tname::segments::CONTENTS_ABREV, b_contents );
    bits.set( tname::segments::CONTENTS_COUNT, b_contents );
    return { bits };
}

namespace
{

bool same_components_snapshot( const item_components &lhs, const item_components &rhs,
                               int depth, int maxdepth )
{
    if( lhs.empty() && rhs.empty() ) {
        return true;
    }
    if( lhs.size() != rhs.size() ) {
        return false;
    }
    auto lhs_it = lhs.begin();
    auto rhs_it = rhs.begin();
    for( ; lhs_it != lhs.end() && rhs_it != rhs.end(); ++lhs_it, ++rhs_it ) {
        if( lhs_it->first != rhs_it->first ||
            lhs_it->second.size() != rhs_it->second.size() ) {
            return false;
        }
        for( size_t i = 0; i < lhs_it->second.size(); ++i ) {
            if( depth >= maxdepth ||
                !ccb::domains::items::same_snapshot(
                    lhs_it->second[i], rhs_it->second[i], depth + 1, maxdepth ) ) {
                return false;
            }
        }
    }
    return lhs_it == lhs.end() && rhs_it == rhs.end();
}

bool same_pocket_snapshot( const item_pocket &lhs, const item_pocket &rhs,
                           int depth, int maxdepth )
{
    if( lhs.sealed() != rhs.sealed() ) {
        return false;
    }
    if( lhs.empty() && rhs.empty() ) {
        return true;
    }
    const std::list<const item *> lhs_items = lhs.all_items_top();
    const std::list<const item *> rhs_items = rhs.all_items_top();
    if( lhs_items.size() != rhs_items.size() ) {
        return false;
    }
    return std::equal( lhs_items.begin(), lhs_items.end(), rhs_items.begin(), rhs_items.end(),
    [depth, maxdepth]( const item * a, const item * b ) {
        return depth < maxdepth && a != nullptr && b != nullptr &&
               ccb::domains::items::same_snapshot( *a, *b, depth + 1, maxdepth );
    } );
}

bool same_contents_snapshot( const item_contents &lhs, const item_contents &rhs,
                             int depth, int maxdepth )
{
    const auto all_pockets = []( const item_pocket & ) {
        return true;
    };
    const std::vector<const item_pocket *> lhs_pockets = lhs.get_pockets( all_pockets );
    const std::vector<const item_pocket *> rhs_pockets = rhs.get_pockets( all_pockets );
    if( lhs_pockets.size() != rhs_pockets.size() ) {
        return false;
    }
    if( lhs.empty() && rhs.empty() ) {
        return true;
    }
    return std::equal( lhs_pockets.begin(), lhs_pockets.end(),
                       rhs_pockets.begin(), rhs_pockets.end(),
    [depth, maxdepth]( const item_pocket * a, const item_pocket * b ) {
        return a != nullptr && b != nullptr &&
               same_pocket_snapshot( *a, *b, depth, maxdepth );
    } );
}

bool same_craft_data_snapshot( const item &lhs, const item &rhs )
{
    const auto &lhs_craft = lhs.runtime_state().craft_data_;
    const auto &rhs_craft = rhs.runtime_state().craft_data_;
    if( static_cast<bool>( lhs_craft ) != static_cast<bool>( rhs_craft ) ) {
        return false;
    }
    if( !lhs_craft ) {
        return true;
    }
    if( ( lhs_craft->making == nullptr ) != ( rhs_craft->making == nullptr ) ) {
        return false;
    }
    if( lhs_craft->making != nullptr ) {
        return ::serialize( *lhs_craft ) == ::serialize( *rhs_craft );
    }
    return lhs_craft->disassembly == rhs_craft->disassembly &&
           lhs_craft->batch_size == rhs_craft->batch_size;
}

} // namespace

bool ccb::domains::items::same_snapshot( const item &item_self, const item &rhs,
        int depth, int maxdepth )
{
    if( item_self.count() != rhs.count() || item_self.item_counter != rhs.item_counter ) {
        return false;
    }
    if( !same_craft_data_snapshot( item_self, rhs ) ) {
        return false;
    }
    if( !same_components_snapshot( item_self.components, rhs.components, depth, maxdepth ) ) {
        return false;
    }
    tname::segment_bitset bits =
        item_self.stacks_with( rhs, true, false, false, 0, 0, true ).bits;
    // stacks_with clears CRAFT for in-progress crafts/disassemblies so they never stack
    // in inventory (which also suppresses CONTENTS).  craft_data_ and components are
    // checked above and contents are compared recursively with same_snapshot below.
    bits.set( tname::segments::CRAFT );
    bits |= tname::tname_contents;
    if( !bits.all() ) {
        return false;
    }
    return same_contents_snapshot( item_self.get_contents(), rhs.get_contents(), depth, maxdepth );
}

bool ccb::domains::items::merge_charges( item &item_self,  const item &rhs )
{
    // Display grouping may round damage and ignore crafting components, but
    // destructive merging must not replace either item's physical state.
    if( !item_self.count_by_charges() ||
        item_self.runtime_state().damage_ != rhs.runtime_state().damage_ ||
        !item_self.stacks_with( rhs, true ) ) {
        return false;
    }
    // Prevent overflow when either item has "near infinite" charges.
    if( item_self.charges >= item::INFINITE_CHARGES / 2 || rhs.charges >= item::INFINITE_CHARGES / 2 ) {
        item_self.charges = item::INFINITE_CHARGES;
        return true;
    }
    // We'll just hope that the item counter represents the same thing for both items
    if( item_self.item_counter > 0 || rhs.item_counter > 0 ) {
        item_self.item_counter = ( static_cast<double>( item_self.item_counter ) * item_self.charges +
                                   static_cast<double>
                                   ( rhs.item_counter ) * rhs.charges ) / ( item_self.charges + rhs.charges );
    }
    item_self.charges += rhs.charges;
    return true;
}
