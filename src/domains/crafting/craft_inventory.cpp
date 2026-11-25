#include "crafting.h"

#include <item_wakeup.h>

#define MP_ENABLED
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "activity_liquid_handling.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character.h"
#include "mp_client_conn.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_id.h"
#include "color.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "craft_reservation_search.h"
#include "crafting_enums.h"
#include "crafting_gui.h"
#include "creature.h"
#include "debug.h"
#include "disassembly.h"
#include "dialogue.h"
#include "effect_on_condition.h"
#include "enum_traits.h"
#include "enums.h"
#include "faction.h"
#include "finite_water.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "input_popup.h"
#include "iexamine.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_pocket.h"
#include "item_location.h"
#include "item_uid.h"
#include "itype.h"
#include "iuse.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "safe_reference.h"
#include "item_unload.h"
#include "mp_inventory_activity.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
#endif

#include "domains/crafting/crafting_internal.h"

static const itype_id itype_pickaxe( "pickaxe" );
static const itype_id itype_shovel( "shovel" );
static const quality_id qual_BOIL( "BOIL" );
static const trait_id trait_BURROW( "BURROW" );
static const trait_id trait_BURROWLARGE( "BURROWLARGE" );

bool Character::check_eligible_containers_for_crafting( const recipe &rec, int batch_size ) const
{
    std::vector<const item *> conts = get_eligible_containers_for_crafting();
    const std::vector<item> res = rec.create_results( batch_size );
    const std::vector<item> bps = rec.create_byproducts( batch_size );
    std::vector<item> all;
    all.reserve( res.size() + bps.size() );
    all.insert( all.end(), res.begin(), res.end() );
    all.insert( all.end(), bps.begin(), bps.end() );

    map &here = get_map();
    for( const item &prod : all ) {
        if( !prod.made_of( phase_id::LIQUID ) ) {
            continue;
        }

        // we go through half-filled containers first, then go through empty containers if we need
        std::sort( conts.begin(), conts.end(), item_ptr_compare_by_charges );

        int charges_to_store = prod.charges;
        for( const item *cont : conts ) {
            if( charges_to_store <= 0 ) {
                break;
            }

            charges_to_store -= cont->get_remaining_capacity_for_liquid( prod, true );
        }

        // also check if we're currently in a vehicle that has the necessary storage
        if( charges_to_store > 0 ) {
            if( optional_vpart_position vp = here.veh_at( pos_bub( here ) ) ) {
                const itype_id &ftype = prod.typeId();
                int fuel_cap = vp->vehicle().fuel_capacity( here, ftype );
                int fuel_amnt = vp->vehicle().fuel_left( here, ftype );

                if( fuel_cap >= 0 ) {
                    int fuel_space_left = fuel_cap - fuel_amnt;
                    charges_to_store -= fuel_space_left;
                }
            }
        }

        if( charges_to_store > 0 ) {
            const std::string msg = string_format(
                                        _( "You don't have anything in which to store %s and may have to pour it out as soon as it is prepared!  Proceed?" ),
                                        prod.tname() );
            const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "crafting::check_eligible_containers", msg );
            if( ans ? !*ans : !query_yn( msg ) ) {
                return false;
            }
        }
    }

    return true;
}

static bool is_container_eligible_for_crafting( const item &cont, bool allow_bucket )
{
    if( cont.is_watertight_container() && cont.num_item_stacks() <= 1 && ( allow_bucket ||
            !cont.will_spill() ) ) {
        return !cont.is_container_full( allow_bucket );
    }
    return false;
}

static std::vector<const item *> get_eligible_containers_recursive( const item &cont,
        bool allow_bucket )
{
    std::vector<const item *> ret;

    if( is_container_eligible_for_crafting( cont, allow_bucket ) ) {
        ret.push_back( &cont );
    }
    for( const item *it : cont.all_items_top( pocket_type::CONTAINER ) ) {
        //buckets are never allowed when inside another container
        std::vector<const item *> inside = get_eligible_containers_recursive( *it, false );
        ret.insert( ret.end(), inside.begin(), inside.end() );
    }
    return ret;
}

void outfit::get_eligible_containers_for_crafting( std::vector<const item *> &conts ) const
{
    for( const item &it : worn ) {
        std::vector<const item *> eligible = get_eligible_containers_recursive( it, false );
        conts.insert( conts.begin(), eligible.begin(), eligible.end() );
    }
}

std::vector<const item *> Character::get_eligible_containers_for_crafting() const
{
    std::vector<const item *> conts;
    const item_location weapon = get_wielded_item();
    if( weapon ) {
        conts = get_eligible_containers_recursive( *weapon, true );
    }

    worn.get_eligible_containers_for_crafting( conts );

    map &here = get_map();
    // get all potential containers within pickup_range tiles including vehicles
    for( const tripoint_bub_ms &loc : closest_points_first( pos_bub(),
            pickup_range ) ) {
        // can not reach this -> can not access its contents
        if( pos_bub() != loc &&
            !here.clear_path( pos_bub(), loc, pickup_range, 1, 100 ) ) {
            continue;
        }
        if( here.accessible_items( loc ) ) {
            for( const item &it : here.i_at( loc ) ) {
                std::vector<const item *> eligible = get_eligible_containers_recursive( it, true );
                conts.insert( conts.begin(), eligible.begin(), eligible.end() );
            }
        }

        if( const std::optional<vpart_reference> vp = here.veh_at( loc ).cargo() ) {
            for( const item &it : vp->items() ) {
                std::vector<const item *> eligible = get_eligible_containers_recursive( it, true );
                conts.insert( conts.begin(), eligible.begin(), eligible.end() );
            }
        }
    }

    return conts;
}

bool Character::can_make( const recipe *r, int batch_size ) const
{
    const temp_crafting_inventory &crafting_inv = crafting_inventory();

    if( !has_recipe( r ) ) {
        return false;
    }

    if( !r->character_has_required_proficiencies( *this ) ||
        !r->character_meets_requirements( *this ) ) {
        return false;
    }

    return r->deduped_requirements().can_make_with_inventory(
               this, crafting_inv, r->get_component_filter(), batch_size );
}

bool Character::can_start_craft( const recipe *rec, recipe_filter_flags flags,
                                 int batch_size ) const
{
    if( !rec ) {
        return false;
    }

    if( !rec->character_has_required_proficiencies( *this ) ||
        !rec->character_meets_requirements( *this ) ) {
        return false;
    }

    const temp_crafting_inventory &inv = crafting_inventory();
    return rec->deduped_requirements().can_make_with_inventory(
               this, inv, rec->get_component_filter( flags ), batch_size, craft_flags::start_only );
}

const temp_crafting_inventory &Character::crafting_inventory( bool clear_path ) const
{
    return crafting_inventory( tripoint_bub_ms::zero, pickup_range, clear_path );
}

const temp_crafting_inventory &Character::crafting_inventory( const tripoint_bub_ms &src_pos,
        int radius,
        bool clear_path ) const
{
    return Character::crafting_inventory( &get_map(), src_pos, radius, clear_path );
}

const temp_crafting_inventory &Character::crafting_inventory( map *here,
        const tripoint_bub_ms &src_pos,
        int radius,
        bool clear_path ) const
{
    tripoint_bub_ms inv_pos = src_pos;
    if( src_pos == tripoint_bub_ms::zero ) {
        inv_pos = pos_bub( *here );
    }
    const uint64_t reservation_generation = get_craft_reservations().generation();
    if( crafting_cache.valid
        && moves == crafting_cache.moves
        && radius == crafting_cache.radius
        && calendar::turn == crafting_cache.time
        && inv_pos == crafting_cache.position
        && reservation_generation == crafting_cache.reservation_generation
      ) {
        return *crafting_cache.crafting_inventory;
    }
    crafting_cache.crafting_inventory->clear();
    if( radius >= 0 ) {
        crafting_cache.crafting_inventory->form_from_map( here, inv_pos, radius, this, clear_path );
    }

    std::map<itype_id, int> tmp_liq_list;

    visit_items(
    [&]( item * it, item * ) {
        // Worn storage is a carrier, not one indivisible tool unit. Its
        // independent contents stay available while a claimed tool and its
        // attached contents remain hidden together.
        if( get_craft_reservations().is_reserved_uid( it->uid().get_value() ) ) {
            return VisitResponse::SKIP;
        }
        if( craft_reservation::contains_reserved( *it ) ) {
            return is_worn( *it ) ? VisitResponse::NEXT : VisitResponse::SKIP;
        }
        if( !it->empty_container() ) {
            // is the non-empty container used for BOIL?
            if( !it->is_watertight_container() || it->get_quality( qual_BOIL, false ) <= 0 ) {
                item tmp = item( it->typeId(), it->birthday() );
                tmp.is_favorite = it->is_favorite;
                crafting_cache.crafting_inventory->add_item_copy( tmp );
            }
            return VisitResponse::NEXT;
        } else if( it->is_watertight_container() ) {
            const int count = it->count_by_charges() ? it->charges : 1;
            tmp_liq_list[it->typeId()] += count;
        }
        crafting_cache.crafting_inventory->add_item_copy( *it );
        return VisitResponse::SKIP;
    }
    );
    crafting_cache.crafting_inventory->replace_liq_container_count( tmp_liq_list, true );


    if( has_trait( trait_BURROW ) || has_trait( trait_BURROWLARGE ) ) {
        crafting_cache.crafting_inventory->add_pseudo_item( itype_pickaxe );
        crafting_cache.crafting_inventory->add_pseudo_item( itype_shovel );
    }

    crafting_cache.valid = true;
    crafting_cache.reservation_generation = reservation_generation;
    crafting_cache.moves = moves;
    crafting_cache.time = calendar::turn;
    crafting_cache.position = inv_pos;
    crafting_cache.radius = radius;
    return *crafting_cache.crafting_inventory;
}

void Character::invalidate_crafting_inventory()
{
    crafting_cache.valid = false;
    crafting_cache.crafting_inventory->clear();
}

book_proficiency_bonuses Character::book_bonuses_nearby( int radius ) const
{
    book_proficiency_bonuses result;
    // Deduplicate by item type to match inventory stacking behavior --
    // multiple copies of the same book should not compound mitigation.
    std::set<itype_id> seen;

    auto collect = [&]( const item & it ) {
        if( seen.insert( it.typeId() ).second ) {
            result += it.get_book_proficiency_bonuses();
        }
    };

    // Character inventory (wielded, worn, carried -- includes e-readers)
    for( const item_location &it :
         const_cast<Character *>( this )->all_items_loc() ) {
        collect( *it );
    }

    // Map items in range (shared reachability/accessibility/vehicle logic)
    get_map().for_each_reachable_item( pos_bub(), radius, this, collect );

    return result;
}

void Character::make_craft( const recipe_id &id_to_make, int batch_size,
                            const std::optional<tripoint_bub_ms> &loc )
{
    make_craft_with_command( id_to_make, batch_size, false, loc );
}

void Character::make_all_craft( const recipe_id &id_to_make, int batch_size,
                                const std::optional<tripoint_bub_ms> &loc )
{
    make_craft_with_command( id_to_make, batch_size, true, loc );
}

void Character::make_craft_with_command( const recipe_id &id_to_make, int batch_size, bool is_long,
        const std::optional<tripoint_bub_ms> &loc )
{
    const recipe &recipe_to_make = *id_to_make;

    if( !recipe_to_make ) {
        return;
    }

    *last_craft = craft_command( &recipe_to_make, batch_size, is_long, this, loc );
    last_craft->execute();
}
