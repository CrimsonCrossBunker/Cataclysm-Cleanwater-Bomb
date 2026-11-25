#include "item.h"

#include <cata_lazy.h>
#include <crafting_enums.h>
#include <global_vars.h>
#include <item_components.h>
#include <item_contents.h>
#include <item_location.h>
#include <item_pocket.h>
#include <item_uid.h>
#include <math_parser_diag_value.h>
#include <safe_reference.h>
#include <type_id.h>
#include <visitable.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "activity_actor_definitions.h"
#include "ammo.h"
#include "avatar.h"
#include "bionics.h"
#include "butchery.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "color.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "craft_command.h"
#include "creature.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enum_bitset.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h"
#include "game.h"
#include "game_constants.h"
#include "iexamine.h"
#include "smoking_rack.h"
#include "mill.h"
#include "item_category.h"
#include "item_factory.h"
#include "item_group.h"
#include "item_tname.h"
#include "item_transformation.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "martialarts.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "relic.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "stomach.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "text_snippets.h"
#include "trait_group.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"
#include "weighted_list.h"


static const itype_id itype_barrel_small( "barrel_small" );

bool item::display_stacked_with( const item &rhs, bool check_components ) const
{
    return !count_by_charges() && stacks_with( rhs, check_components );
}

bool item::can_combine( const item &rhs ) const
{
    if( damage_ != rhs.damage_ ) {
        return false;
    }
    if( !contents.empty() || !rhs.contents.empty() ) {
        return false;
    }
    if( !count_by_charges() ) {
        return false;
    }
    if( !stacks_with( rhs, true, true ) ) {
        return false;
    }
    return true;
}

bool item::combine( const item &rhs )
{
    if( !can_combine( rhs ) ) {
        return false;
    }
    if( made_of_from_type( phase_id::LIQUID ) ) {
        // A liquid batch without ownership can mix with an owned batch.
        // Keep the available record regardless of which batch was in the tank first.
        if( owner.is_null() ) {
            owner = rhs.owner;
        }
        if( old_owner.is_null() ) {
            old_owner = rhs.old_owner;
        }
    }
    if( has_temperature() ) {
        if( goes_bad() ) {
            //use maximum rot between the two
            set_relative_rot( std::max( get_relative_rot(),
                                        rhs.get_relative_rot() ) );
        }
        const float lhs_energy = get_item_thermal_energy();
        const float rhs_energy = rhs.get_item_thermal_energy();
        if( rhs_energy > 0 && lhs_energy > 0 ) {
            const float combined_specific_energy = ( lhs_energy + rhs_energy ) / ( to_gram(
                    weight() ) + to_gram( rhs.weight() ) );
            set_item_specific_energy( units::from_joule_per_gram( combined_specific_energy ) );
        }

        if( item_counter > 0 || rhs.item_counter > 0 ) {
            item_counter = ( static_cast<double>( item_counter ) * charges + static_cast<double>
                             ( rhs.item_counter ) * rhs.charges ) / ( charges + rhs.charges );
        }
    }
    charges += rhs.charges;
    if( !rhs.has_flag( flag_NO_PARASITES ) ) {
        unset_flag( flag_NO_PARASITES );
    }
    return true;
}

bool item::same_for_rle( const item &rhs ) const
{
    if( type != rhs.type ) {
        return false;
    }
    if( charges != rhs.charges ) {
        return false;
    }
    if( !contents.empty_with_no_mods() || !rhs.contents.empty_with_no_mods() ) {
        return false;
    }
    if( has_itype_variant( false ) != rhs.has_itype_variant( false ) ||
        ( has_itype_variant( false ) && rhs.has_itype_variant( false ) &&
          itype_variant().id != rhs.itype_variant().id ) ) {
        return false;
    }
    return stacks_with( rhs, true, false, false, 0, 999, true );
}

namespace
{

bool _stacks_whiteblacklist( item const &lhs, item const &rhs )
{
    bool wbl = false;
    if( lhs.get_contents().size() == rhs.get_contents().size() ) {
        std::vector<item_pocket const *> const lpkts = lhs.get_container_pockets();
        std::vector<item_pocket const *> const rpkts = rhs.get_container_pockets();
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
    item const *const lb = lhs.is_gun() ? lhs.gunmod_find( itype_barrel_small ) : nullptr;
    item const *const rb = rhs.is_gun() ? rhs.gunmod_find( itype_barrel_small ) : nullptr;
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
        const tripoint_abs_ms player_loc( get_player_character().pos_abs() );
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
        const tripoint_abs_omt this_omt = project_to<coords::omt>( this_loc );
        const tripoint_abs_sm this_sm = project_to<coords::sm>( this_omt );
        const city_reference this_city = overmap_buffer.closest_city( this_sm );

        const tripoint_abs_omt that_omt = project_to<coords::omt>( that_loc );
        const tripoint_abs_sm that_sm = project_to<coords::sm>( that_omt );
        const city_reference that_city = overmap_buffer.closest_city( that_sm );

        return this_city.city == that_city.city;
    }
    return false;
}

bool _stacks_rot( item const &lhs, item const &rhs, bool combine_liquid )
{
    // Stack items that fall into the same "bucket" of freshness.
    // Distant buckets are larger than near ones.
    std::pair<int, clipped_unit> my_clipped_time_to_rot =
        clipped_time( std::max( lhs.get_shelf_life() - lhs.get_rot(), 0_seconds ) );
    std::pair<int, clipped_unit> other_clipped_time_to_rot =
        clipped_time( std::max( rhs.get_shelf_life() - rhs.get_rot(), 0_seconds ) );

    return ( ( combine_liquid && lhs.made_of_from_type( phase_id::LIQUID ) &&
               rhs.made_of_from_type( phase_id::LIQUID ) ) ||
             my_clipped_time_to_rot == other_clipped_time_to_rot ) &&
           lhs.rotten() == rhs.rotten();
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
    return ( lhs.is_fresh() == rhs.is_fresh() || lhs.is_going_bad() == rhs.is_going_bad() ||
             lhs.rotten() == rhs.rotten() ) &&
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
           ( lhs.is_food() && rhs.is_food() && lhs.goes_bad() == rhs.goes_bad() &&
             ( lhs.combined_hot_flags() & bit ) == ( rhs.combined_hot_flags() & bit ) );
}

bool _stacks_clothing_size( item const &lhs, item const &rhs )
{
    avatar &u = get_avatar();
    item::sizing const u_sizing = lhs.get_sizing( u );
    constexpr uint64_t mask = static_cast<uint64_t>( hot_flag_bit::FIT ) |
                              static_cast<uint64_t>( hot_flag_bit::VARSIZE );
    return u_sizing == rhs.get_sizing( u ) &&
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
    return ( !lhs.is_bionic() && !rhs.is_bionic() ) ||
           ( lhs.is_bionic() && rhs.is_bionic() &&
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
    const std::vector<const item *> this_mods = lhs.mods();
    const std::vector<const item *> that_mods = rhs.mods();
    if( lhs.is_armor() && rhs.is_armor() && lhs.has_clothing_mod() != rhs.has_clothing_mod() ) {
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
    return ( !lhs.has_itype_variant() && !rhs.has_itype_variant() ) ||
           ( lhs.has_itype_variant() && rhs.has_itype_variant() &&
             lhs.itype_variant().id == rhs.itype_variant().id );
}

bool _stacks_components( item const &lhs, item const &rhs, bool check_components )
{
    return ( !check_components && !lhs.is_comestible() && !lhs.is_craft() ) ||
           // Only check if at least one item isn't using the default recipe or is comestible
           ( lhs.components.empty() && rhs.components.empty() ) ||
           ( lhs.get_uncraft_components() == rhs.get_uncraft_components() );
}

} // namespace

stacking_info item::stacks_with( const item &rhs, bool check_components, bool combine_liquid,
                                 bool check_cat, int depth, int maxdepth, bool precise ) const
{
    // A mixed liquid can retain the sole non-null ownership record. Conflicting
    // records and ordinary item stacks still need identical ownership.
    if( owner != rhs.owner || old_owner != rhs.old_owner ) {
        if( !combine_liquid || type != rhs.type || !made_of_from_type( phase_id::LIQUID ) ||
            ( !owner.is_null() && !rhs.owner.is_null() && owner != rhs.owner ) ||
            ( !old_owner.is_null() && !rhs.old_owner.is_null() && old_owner != rhs.old_owner ) ) {
            return {};
        }
    }
    if( count_by_charges() && ( !container_type_pockets_empty() ||
                                !rhs.container_type_pockets_empty() ) ) {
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
              get_category_of_contents( depth, maxdepth ).get_id() ==
              rhs.get_category_of_contents( depth, maxdepth ).get_id() );

    if( check_cat && bits.none() ) {
        return {};
    }

    bits.set( tname::segments::VARIANT, _stacks_variant( *this, rhs ) );
    bool const same_type = bits[tname::segments::TYPE] && bits[tname::segments::VARIANT];

    bits.set( tname::segments::RELIC, is_same_relic( rhs ) );

    // This function is also used to test whether items counted by charges should be merged, for that
    // check the, the charges must be ignored. In all other cases (tools/guns), the charges are important.
    bits.set( tname::segments::CHARGES,
              same_type && ( count_by_charges() || charges == rhs.charges ) );
    bits.set( tname::segments::FAVORITE_PRE, is_favorite == rhs.is_favorite );
    bits.set( tname::segments::FAVORITE_POST, is_favorite == rhs.is_favorite );
    bits.set( tname::segments::DURABILITY,
              damage_level( precise ) == rhs.damage_level( precise ) && degradation_ == rhs.degradation_ );
    bits.set( tname::segments::BURN, burnt == rhs.burnt );
    bits.set( tname::segments::ACTIVE, active == rhs.active );
    const bool both_empty_vars = item_vars.empty() && rhs.item_vars.empty();
    bits.set( tname::segments::ACTIVITY_OCCUPANCY,
              both_empty_vars ||
              ( get_var( "activity_var", "" ) == rhs.get_var( "activity_var", "" ) &&
                get_var( "activity_owner_id", "" ) == rhs.get_var( "activity_owner_id", "" ) ) );
    bits.set( tname::segments::FILTHY, is_filthy() == rhs.is_filthy() );
    bits.set( tname::segments::WETNESS, _stacks_wetness( *this, rhs, precise ) );
    bits.set( tname::segments::WEAPON_MODS, _stacks_weapon_mods( *this, rhs ) );

    if( combine_liquid && same_type && has_temperature() && made_of_from_type( phase_id::LIQUID ) ) {
        // we can combine liquids of same type and different temperatures
        bits.set( tname::segments::TAGS, equal_ignoring_elements( rhs.get_flags(), get_flags(),
        { flag_COLD, flag_FROZEN, flag_HOT, flag_NO_PARASITES, flag_FROM_FROZEN_LIQUID } ) );
        bits.set( tname::segments::TEMPERATURE );
    } else {
        bits.set( tname::segments::TEMPERATURE, is_same_temperature( rhs ) );
        bits.set( tname::segments::TAGS, item_tags == rhs.item_tags );
    }

    bits.set( tname::segments::CUSTOM_ITEM_PREFIX, bits[tname::segments::TAGS] );
    bits.set( tname::segments::CUSTOM_ITEM_SUFFIX, bits[tname::segments::TAGS] );

    bits.set( tname::segments::FAULTS, faults == rhs.faults );
    bits.set( tname::segments::FAULTS_SUFFIX, faults == rhs.faults );
    bits.set( tname::segments::TECHNIQUES, techniques == rhs.techniques );
    bits.set( tname::segments::OVERHEAT, overheat_symbol() == rhs.overheat_symbol() );
    bits.set( tname::segments::DIRT,
              both_empty_vars || get_var( "dirt", 0 ) == rhs.get_var( "dirt", 0 ) );
    bits.set( tname::segments::SEALED, all_pockets_sealed() == rhs.all_pockets_sealed() );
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
              map_equal_ignoring_keys( item_vars, rhs.item_vars, ignore_keys ) );
    bits.set( tname::segments::ETHEREAL, _stacks_ethereal( *this, rhs ) );
    bits.set( tname::segments::LOCATION_HINT, _stacks_location_hint( *this, rhs ) );
    bits.set( tname::segments::LOCATION_PRECISE_CLOSEST_CITY,
              _stacks_location_precise_closest_city( *this, rhs ) );

    bool const this_goes_bad = goes_bad();
    bool const that_goes_bad = rhs.goes_bad();
    if( this_goes_bad && that_goes_bad ) {
        if( same_type ) {
            bits.set( tname::segments::FOOD_STATUS,
                      _stacks_rot( *this, rhs, combine_liquid ) && _stacks_mushy_dirty( *this, rhs ) );

        } else {
            bits.set( tname::segments::FOOD_STATUS, _stacks_food_status( *this, rhs ) );
        }
        bits.set( tname::segments::FOOD_IRRADIATED, _stacks_food_irradiated( *this, rhs ) );
    } else if( !this_goes_bad && !that_goes_bad ) {
        bits.set( tname::segments::FOOD_STATUS );
        bits.set( tname::segments::FOOD_IRRADIATED );
    }

    bits.set( tname::segments::FOOD_TRAITS, _stacks_food_traits( *this, rhs ) );
    bits.set( tname::segments::CORPSE,
              ( corpse == nullptr && rhs.corpse == nullptr ) ||
              ( corpse != nullptr && rhs.corpse != nullptr && corpse->id == rhs.corpse->id &&
                corpse_name == rhs.corpse_name ) );
    bits.set( tname::segments::FOOD_PERISHABLE, _stacks_food_perishable( *this, rhs, check_cat ) );
    bits.set( tname::segments::CLOTHING_SIZE, _stacks_clothing_size( *this, rhs ) );
    bits.set( tname::segments::BROKEN, is_broken() == rhs.is_broken() );
    // In-progress crafts are always distinct items. Easier to handle for the player,
    // and there shouldn't be that many items of this type around anyway.
    bits.set( tname::segments::CRAFT, !craft_data_ && !rhs.craft_data_ );
    bits.set( tname::segments::COMPONENTS, same_type &&
              _stacks_components( *this, rhs, check_components ) );
    bits.set( tname::segments::LINK,
              link_length() == rhs.link_length() && max_link_length() == rhs.max_link_length() );
    bits.set( tname::segments::MODS, _stacks_mods( *this, rhs ) );
    //checking browsed status is not necessary, equal vars are checked earlier
    const bool lhs_estorage = is_estorage();
    const bool rhs_estorage = rhs.is_estorage();
    // Non-estorage pairs short-circuit true (printer skips segment); mixed pairs
    // stay false so aggregated headers drop free-mem when grouped with non-estorage.
    bits.set( tname::segments::EMEMORY,
              lhs_estorage == rhs_estorage &&
              ( !lhs_estorage ||
                ( occupied_ememory() == rhs.occupied_ememory() &&
                  total_ememory() == rhs.total_ememory() ) ) );
    bits.set( tname::segments::last_segment );

    // only check contents if everything else matches
    bool const b_contents =
        ( bits | tname::tname_contents ).all() && contents.stacks_with( rhs.contents, depth, maxdepth );
    bits.set( tname::segments::CONTENTS, b_contents );
    bits.set( tname::segments::CONTENTS_FULL, b_contents );
    bits.set( tname::segments::CONTENTS_ABREV, b_contents );
    bits.set( tname::segments::CONTENTS_COUNT, b_contents );
    return { bits };
}

bool item::merge_charges( const item &rhs )
{
    // Display grouping may round damage and ignore crafting components, but
    // destructive merging must not replace either item's physical state.
    if( !count_by_charges() || damage_ != rhs.damage_ || !stacks_with( rhs, true ) ) {
        return false;
    }
    // Prevent overflow when either item has "near infinite" charges.
    if( charges >= INFINITE_CHARGES / 2 || rhs.charges >= INFINITE_CHARGES / 2 ) {
        charges = INFINITE_CHARGES;
        return true;
    }
    // We'll just hope that the item counter represents the same thing for both items
    if( item_counter > 0 || rhs.item_counter > 0 ) {
        item_counter = ( static_cast<double>( item_counter ) * charges + static_cast<double>
                         ( rhs.item_counter ) * rhs.charges ) / ( charges + rhs.charges );
    }
    charges += rhs.charges;
    return true;
}
