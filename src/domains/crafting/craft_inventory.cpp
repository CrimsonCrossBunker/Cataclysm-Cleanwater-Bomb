#include "domains/crafting/crafting.h"

#include "domains/items/item_wakeup.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_reservation_search.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/crafting/disassembly.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/clzones.h"
#include "domains/map/finite_water.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/choice_session.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/items/item_unload.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

static const itype_id itype_pickaxe( "pickaxe" );
static const itype_id itype_shovel( "shovel" );
static const quality_id qual_BOIL( "BOIL" );
static const trait_id trait_BURROW( "BURROW" );
static const trait_id trait_BURROWLARGE( "BURROWLARGE" );

bool ccb::domains::character::check_eligible_containers_for_crafting( const Character &char_self,
        const recipe &rec, int batch_size )
{
    std::vector<const item *> conts = ccb::domains::character::get_eligible_containers_for_crafting(
                                          char_self );
    const time_point now = calendar::now( char_self.world() );
    const std::vector<item> res = rec.create_results( batch_size, nullptr, now );
    const std::vector<item> bps = rec.create_byproducts( batch_size, now );
    std::vector<item> all;
    all.reserve( res.size() + bps.size() );
    all.insert( all.end(), res.begin(), res.end() );
    all.insert( all.end(), bps.begin(), bps.end() );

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

            charges_to_store -= ccb::domains::items::get_remaining_capacity_for_liquid( *( cont ),  prod,
                                true );
        }

        // also check if we're currently in a vehicle that has the necessary storage
        if( charges_to_store > 0 && char_self.world() != nullptr &&
            char_self.world()->active_map_context() != nullptr ) {
            map &here = char_self.world()->current_map();
            if( optional_vpart_position vp = here.veh_at( char_self.pos_bub( here ) ) ) {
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
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                        char_self.world(),
                        ccb::protocol::ChoiceSpec::confirm( "crafting::check_eligible_containers", msg ) );
            if( ans == nullptr || !ans->confirmed || ans->cancelled ) {
                return false;
            }
        }
    }

    return true;
}

static bool is_container_eligible_for_crafting( const item &cont, bool allow_bucket )
{
    if( ccb::domains::items::is_watertight_container( cont ) &&
        ccb::domains::items::num_item_stacks( cont ) <= 1 && ( allow_bucket ||
                !ccb::domains::items::will_spill( cont ) ) ) {
        return !ccb::domains::items::is_container_full( cont,  allow_bucket );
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

std::vector<const item *> ccb::domains::character::get_eligible_containers_for_crafting(
    const Character &char_self )
{
    std::vector<const item *> conts;
    const item_location weapon = char_self.get_wielded_item();
    if( weapon ) {
        conts = get_eligible_containers_recursive( *weapon, true );
    }

    char_self.inventory_state().worn.get_eligible_containers_for_crafting( conts );

    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return conts;
    }
    map &here = char_self.world()->current_map();
    std::set<std::pair<const vehicle *, int>> seen_cargo;
    std::vector<tripoint_bub_ms> candidate_pts;
    // get all potential containers within pickup_range tiles including vehicles
    for( const tripoint_bub_ms &loc : closest_points_first( char_self.pos_bub(),
            pickup_range ) ) {
        // can not reach this -> can not access its contents
        if( char_self.pos_bub() != loc &&
            !here.clear_path( char_self.pos_bub(), loc, pickup_range, 1, 100 ) ) {
            continue;
        }
        candidate_pts.push_back( loc );
    }
    ccb::domains::maps::append_crafting_storage_zone_points(
        here, char_self.pos_bub(), pickup_range, &char_self, candidate_pts );
    for( const tripoint_bub_ms &loc : candidate_pts ) {
        if( ccb::domains::maps::accessible_items( here,  loc ) ) {
            for( const item &it : here.i_at( loc ) ) {
                std::vector<const item *> eligible = get_eligible_containers_recursive( it, true );
                conts.insert( conts.begin(), eligible.begin(), eligible.end() );
            }
        }

        for( const vpart_reference &vp : here.veh_at( loc ).cargo_parts( true, true ) ) {
            if( !seen_cargo.emplace( &vp.vehicle(), static_cast<int>( vp.part_index() ) ).second ) {
                continue;
            }
            for( const item &it : vp.items() ) {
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
               this, crafting_inv, r->get_component_filter(), batch_size,
               craft_flags::stop_on_failure );
}

bool ccb::domains::character::can_start_craft( const Character &char_self,  const recipe *rec,
        recipe_filter_flags flags,
        int batch_size )
{
    if( !rec ) {
        return false;
    }

    if( !rec->character_has_required_proficiencies( char_self ) ||
        !rec->character_meets_requirements( char_self ) ) {
        return false;
    }

    const temp_crafting_inventory &inv = char_self.crafting_inventory();
    return rec->deduped_requirements().can_make_with_inventory(
               &char_self, inv, rec->get_component_filter( flags ), batch_size,
               craft_flags::start_only | craft_flags::stop_on_failure );
}

const temp_crafting_inventory &Character::crafting_inventory( bool clear_path ) const
{
    return crafting_inventory( tripoint_bub_ms::zero, pickup_range, clear_path );
}

const temp_crafting_inventory &Character::crafting_inventory( const tripoint_bub_ms &src_pos,
        int radius,
        bool clear_path ) const
{
    map *here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                &world()->current_map() : nullptr;
    return Character::crafting_inventory( here, src_pos, radius, clear_path );
}

const temp_crafting_inventory &Character::crafting_inventory( map *here,
        const tripoint_bub_ms &src_pos,
        int radius,
        bool clear_path ) const
{
    tripoint_bub_ms inv_pos = src_pos;
    if( src_pos == tripoint_bub_ms::zero ) {
        inv_pos = here != nullptr ? pos_bub( *here ) : tripoint_bub_ms::zero;
    }
    const ccb::sim::WorldRuntime *const wr = world() != nullptr ? world()
            : ( here != nullptr ? here->world() : nullptr );
    const craft_reservation_index *const idx = try_get_craft_reservations( wr );
    const uint64_t reservation_generation = idx != nullptr ? idx->generation() : 0;
    const uint64_t zone_revision =
        ( wr != nullptr && wr->zones() != nullptr ) ? wr->zones()->revision() : 0;
    const time_point now = calendar::now( wr );
    if( inventory_.crafting_cache.valid
        && moves == inventory_.crafting_cache.moves
        && radius == inventory_.crafting_cache.radius
        && now == inventory_.crafting_cache.time
        && inv_pos == inventory_.crafting_cache.position
        && reservation_generation == inventory_.crafting_cache.reservation_generation
        && zone_revision == inventory_.crafting_cache.zone_revision
      ) {
        return *inventory_.crafting_cache.crafting_inventory;
    }
    inventory_.crafting_cache.crafting_inventory->clear();
    if( here != nullptr && radius >= 0 ) {
        inventory_.crafting_cache.crafting_inventory->form_from_map( here, inv_pos, radius, this,
                clear_path );
    }

    std::map<itype_id, int> tmp_liq_list;

    visit_items(
    [&]( item * it, item * ) {
        // Worn storage is a carrier, not one indivisible tool unit. Its
        // independent contents stay available while a claimed tool and its
        // attached contents remain hidden together.
        if( idx != nullptr && idx->is_reserved_uid( it->uid().get_value() ) ) {
            return VisitResponse::SKIP;
        }
        if( craft_reservation::contains_reserved( wr, *it ) ) {
            return is_worn( *it ) ? VisitResponse::NEXT : VisitResponse::SKIP;
        }
        if( !ccb::domains::items::empty_container( *( it ) ) ) {
            // is the non-empty container used for BOIL?
            if( !ccb::domains::items::is_watertight_container( *( it ) ) ||
                ccb::domains::items::get_quality( *( it ),  qual_BOIL, false ) <= 0 ) {
                item tmp = item( it->typeId(), ccb::domains::items::birthday( *( it ) ) );
                tmp.is_favorite = it->is_favorite;
                inventory_.crafting_cache.crafting_inventory->add_item_copy( tmp );
            }
            return VisitResponse::NEXT;
        } else if( ccb::domains::items::is_watertight_container( *( it ) ) ) {
            const int count = it->count_by_charges() ? it->charges : 1;
            tmp_liq_list[it->typeId()] += count;
        }
        inventory_.crafting_cache.crafting_inventory->add_item_copy( *it );
        return VisitResponse::SKIP;
    }
    );
    inventory_.crafting_cache.crafting_inventory->replace_liq_container_count( tmp_liq_list, true );


    if( has_trait( trait_BURROW ) || has_trait( trait_BURROWLARGE ) ) {
        inventory_.crafting_cache.crafting_inventory->add_pseudo_item( itype_pickaxe );
        inventory_.crafting_cache.crafting_inventory->add_pseudo_item( itype_shovel );
    }

    inventory_.crafting_cache.valid = true;
    inventory_.crafting_cache.reservation_generation = reservation_generation;
    inventory_.crafting_cache.zone_revision = zone_revision;
    inventory_.crafting_cache.moves = moves;
    inventory_.crafting_cache.time = now;
    inventory_.crafting_cache.position = inv_pos;
    inventory_.crafting_cache.radius = radius;
    return *inventory_.crafting_cache.crafting_inventory;
}

void Character::invalidate_crafting_inventory()
{
    inventory_.crafting_cache.valid = false;
    inventory_.crafting_cache.crafting_inventory->clear();
}

book_proficiency_bonuses ccb::domains::character::book_bonuses_nearby( const Character &char_self,
        int radius )
{
    book_proficiency_bonuses result;
    // Deduplicate by item type to match inventory stacking behavior --
    // multiple copies of the same book should not compound mitigation.
    std::set<itype_id> seen;

    auto collect = [&]( const item & it ) {
        if( seen.insert( it.typeId() ).second ) {
            result += ccb::domains::items::get_book_proficiency_bonuses( it );
        }
    };

    // Character inventory (wielded, worn, carried -- includes e-readers)
    for( const item_location &it :
         const_cast<Character *>( ( &char_self ) )->all_items_loc() ) {
        collect( *it );
    }

    // Map items in range (shared reachability/accessibility/vehicle logic)
    if( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr ) {
        map &here = char_self.world()->current_map();
        ccb::domains::maps::for_each_reachable_item( here,  char_self.pos_bub(), radius, ( &char_self ),
                collect );
    }

    return result;
}

void ccb::domains::character::make_craft( Character &char_self,  const recipe_id &id_to_make,
        int batch_size,
        const std::optional<tripoint_bub_ms> &loc )
{
    ccb::domains::character::make_craft_with_command( char_self,  id_to_make, batch_size, false, loc );
}

void ccb::domains::character::make_all_craft( Character &char_self,  const recipe_id &id_to_make,
        int batch_size,
        const std::optional<tripoint_bub_ms> &loc )
{
    ccb::domains::character::make_craft_with_command( char_self,  id_to_make, batch_size, true, loc );
}

void ccb::domains::character::make_craft_with_command( Character &char_self,
        const recipe_id &id_to_make, int batch_size, bool is_long,
        const std::optional<tripoint_bub_ms> &loc )
{
    const recipe &recipe_to_make = *id_to_make;

    if( !recipe_to_make ) {
        return;
    }

    *char_self.inventory_state().last_craft = craft_command( &recipe_to_make, batch_size, is_long,
            ( &char_self ), loc );
    char_self.inventory_state().last_craft->execute();
}
