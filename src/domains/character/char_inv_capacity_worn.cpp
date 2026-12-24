#include <algorithm>
#include <functional>
#include <initializer_list>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/item_source.h"
#include "domains/items/item_move.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/crafting/crafting.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/items/gun_mode.h"
#include "domains/items/handle_liquid.h"
#include "sim/world/world_runtime.h"
#include "domains/items/inventory.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_unload.h"
#include "domains/systems/json.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/morale.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pickup.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/profession.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/game/sim_world.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"


static const itype_id itype_pickaxe( "pickaxe" );
static const itype_id itype_shovel( "shovel" );
static const json_character_flag json_flag_ALARMCLOCK( "ALARMCLOCK" );
static const json_character_flag json_flag_WATCH( "WATCH" );
static const trait_id trait_BURROW( "BURROW" );
static const trait_id trait_BURROWLARGE( "BURROWLARGE" );

bool ccb::domains::character::has_alarm_clock( const Character &char_self )
{
    if( ccb::domains::character::cache_has_item_with_flag( char_self,  flag_ALARMCLOCK, true ) ) {
        return true;
    }
    if( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr ) {
        const map &here = char_self.active_map();
        const optional_vpart_position &vp = here.veh_at( char_self.pos_bub( here ) );
        if( vp && !empty( vp->vehicle().get_avail_parts( "ALARMCLOCK" ) ) ) {
            return true;
        }
    }
    return char_self.has_flag( json_flag_ALARMCLOCK );
}

bool ccb::domains::character::has_watch( const Character &char_self )
{
    if( ccb::domains::character::cache_has_item_with_flag( char_self,  flag_WATCH, true ) ) {
        return true;
    }
    if( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr ) {
        const map &here = char_self.active_map();
        const optional_vpart_position &vp = here.veh_at( char_self.pos_bub( here ) );
        if( vp && !empty( vp->vehicle().get_avail_parts( "WATCH" ) ) ) {
            return true;
        }
    }
    return char_self.has_flag( json_flag_WATCH );
}

bool ccb::domains::character::can_stash( Character &char_self,  const item &it,
        bool ignore_pkt_settings )
{
    return ccb::domains::character::best_pocket( char_self,  it, nullptr,
            ignore_pkt_settings ).second != nullptr;
}

bool ccb::domains::character::can_stash( Character &char_self,  const item &it,
        int &copies_remaining, bool ignore_pkt_settings )
{
    bool stashed_any = false;

    for( item_location loc : ccb::domains::character::top_items_loc( char_self ) ) {
        if( ccb::domains::items::can_contain( *( loc ),  it, copies_remaining, false, false,
                                              ignore_pkt_settings ).success() ) {
            stashed_any = true;
        }
        if( copies_remaining <= 0 ) {
            return stashed_any;
        }
    }
    return stashed_any;
}

bool ccb::domains::character::can_stash_partial( Character &char_self,  const item &it,
        int &copies_remaining, bool ignore_pkt_settings )
{
    item copy = it;
    if( it.count_by_charges() ) {
        copy.charges = 1;
    }

    return ccb::domains::character::can_stash( char_self,  copy, copies_remaining,
            ignore_pkt_settings );
}

bool ccb::domains::character::can_stash_partial( Character &char_self,  const item &it,
        bool ignore_pkt_settings )
{
    item copy = it;
    if( it.count_by_charges() ) {
        copy.charges = 1;
    }

    return ccb::domains::character::can_stash( char_self,  copy, ignore_pkt_settings );
}

void ccb::domains::character::flag_encumbrance( Character &char_self )
{
    char_self.body_state().check_encumbrance = true;
}

void ccb::domains::character::check_item_encumbrance_flag( Character &char_self )
{
    if( char_self.inventory_state().worn.check_item_encumbrance_flag(
            char_self.body_state().check_encumbrance ) ) {
        char_self.calc_encumbrance();
    }
}

bool ccb::domains::character::natural_attack_restricted_on( const Character &char_self,
        const bodypart_id &bp )
{
    return char_self.inventory_state().worn.natural_attack_restricted_on( bp );
}

bool ccb::domains::character::natural_attack_restricted_on( const Character &char_self,
        const sub_bodypart_id &bp )
{
    return char_self.inventory_state().worn.natural_attack_restricted_on( bp );
}

std::vector<const item *> ccb::domains::character::get_pseudo_items( const Character &char_self )
{
    if( !char_self.inventory_state().pseudo_items_valid ) {
        char_self.inventory_state().pseudo_items.clear();

        for( const bionic &bio : *char_self.body_state().my_bionics ) {
            std::vector<const item *> pseudos = bio.get_available_pseudo_items();
            for( const item *pseudo : pseudos ) {
                char_self.inventory_state().pseudo_items.push_back( pseudo );
            }
        }

        char_self.inventory_state().pseudo_items_valid = true;
    }
    return char_self.inventory_state().pseudo_items;
}

std::vector<item> ccb::domains::character::crafting_pseudo_items( const Character &char_self )
{
    const std::vector<const item *> pseudo_items = ccb::domains::character::get_pseudo_items(
                char_self );
    std::vector<item> ret;
    ret.reserve( pseudo_items.size() + 2 );
    for( const item *pseudo : pseudo_items ) {
        ret.push_back( *pseudo );
    }
    if( char_self.has_trait( trait_BURROW ) || char_self.has_trait( trait_BURROWLARGE ) ) {
        ret.emplace_back( itype_pickaxe, calendar::now( char_self.world() ) );
        ret.emplace_back( itype_shovel, calendar::now( char_self.world() ) );
    }
    return ret;
}

std::vector<intrinsic_quality_source> ccb::domains::character::intrinsic_quality_sources(
    const Character &char_self,
    const quality_id &qual, int level )
{
    std::vector<intrinsic_quality_source> ret;

    for( const bionic &bio : *char_self.body_state().my_bionics ) {
        int index = 0;
        // What the bionic actually exposes, which is what a crafting inventory would hold.
        // The weapon has its own arm below, where the direct route reaches it whether or
        // not the bionic is on.
        for( const item *pseudo : bio.get_available_pseudo_items( false ) ) {
            // Crafter-aware, or a charged quality resolves through the avatar.
            const int supplied = provider_quality_level( *pseudo, qual, ( &char_self ),
                                 false );
            if( supplied >= level ) {
                intrinsic_quality_source src;
                src.owner = intrinsic_quality_source::owner_kind::bionic;
                src.bio_uid = bio.get_uid();
                src.slot = intrinsic_quality_source::slot_kind::pseudo;
                src.slot_index = index;
                src.level = supplied;
                ret.push_back( src );
            }
            ++index;
        }
        const item weapon = bio.get_weapon();
        if( !weapon.is_null() ) {
            const int supplied = provider_quality_level( weapon, qual, ( &char_self ),
                                 false );
            if( supplied >= level ) {
                intrinsic_quality_source src;
                src.owner = intrinsic_quality_source::owner_kind::bionic;
                src.bio_uid = bio.get_uid();
                src.slot = intrinsic_quality_source::slot_kind::bionic_weapon;
                src.level = supplied;
                ret.push_back( src );
            }
        }
    }

    if( char_self.has_trait( trait_BURROW ) || char_self.has_trait( trait_BURROWLARGE ) ) {
        int index = 0;
        for( const itype_id &dig : {
                 itype_pickaxe, itype_shovel
             } ) {
            const int supplied = provider_quality_level(
                                     item( dig, calendar::now( char_self.world() ) ), qual, ( &char_self ), false );
            if( supplied >= level ) {
                intrinsic_quality_source src;
                src.owner = intrinsic_quality_source::owner_kind::mutation;
                // One logical pair however many digging traits are present, matching the
                // single pair crafting_pseudo_items exposes; with both traits the
                // attribution is deliberately the first one.
                src.mut = char_self.has_trait( trait_BURROW ) ? trait_BURROW : trait_BURROWLARGE;
                src.slot = intrinsic_quality_source::slot_kind::trait_item;
                src.slot_index = index;
                src.level = supplied;
                ret.push_back( src );
            }
            ++index;
        }
    }

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        const auto &q = mut->provided_qualities.find( qual );
        if( q != mut->provided_qualities.end() && q->second >= level ) {
            intrinsic_quality_source src;
            src.owner = intrinsic_quality_source::owner_kind::mutation;
            src.mut = mut;
            src.slot = intrinsic_quality_source::slot_kind::itemless;
            src.level = q->second;
            ret.push_back( src );
        }
    }

    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        for( const bp_qualities_provided &bp_q : bp->qualities ) {
            if( bp_q.quality == qual && bp_q.level >= level &&
                float( char_self.get_part_hp_cur( bp ) ) / float( char_self.get_part_hp_max( bp ) ) >=
                bp_q.disable_percent ) {
                intrinsic_quality_source src;
                src.owner = intrinsic_quality_source::owner_kind::body_part;
                src.bp = bp.id();
                src.slot = intrinsic_quality_source::slot_kind::itemless;
                src.level = bp_q.level;
                ret.push_back( src );
            }
        }
    }

    return ret;
}

std::list<item> ccb::domains::character::remove_worn_items_with( Character &char_self,
        const std::function<bool( item & )> &filter )
{
    ccb::domains::character::invalidate_inventory_validity_cache( char_self );
    ccb::domains::character::invalidate_leak_level_cache( char_self );
    return char_self.inventory_state().worn.remove_worn_items_with( filter, char_self );
}

void ccb::domains::character::clear_worn( Character &char_self )
{
    char_self.inventory_state().worn.worn_items().clear();
    char_self.inventory_state().inv_search_caches.clear();
}

std::list<item *> ccb::domains::character::get_dependent_worn_items( Character &char_self,
        const item &it )
{
    std::list<item *> dependent;

    if( char_self.is_worn( it ) ) {
        char_self.inventory_state().worn.add_dependent_item( dependent, it );
    }

    return dependent;
}

void ccb::domains::character::remove_mission_items( Character &char_self,  int mission_id )
{
    if( mission_id == -1 ) {
        return;
    }
    char_self.remove_items_with( Character::has_mission_item_filter { mission_id } );
}

units::mass Character::weight_carried() const
{
    if( inventory_.cached_weight_carried ) {
        return *inventory_.cached_weight_carried;
    }
    inventory_.cached_weight_carried = ccb::domains::character::weight_carried_with_tweaks( *this,
                                       item_tweaks() );
    return *inventory_.cached_weight_carried;
}

void Character::invalidate_weight_carried_cache()
{
    inventory_.cached_weight_carried = std::nullopt;
}

units::mass ccb::domains::character::weight_carried_with_tweaks( const Character &char_self,
        const std::vector<std::pair<item_location, int>>
        &locations )
{
    std::map<const item *, int> dropping;
    for( const std::pair<item_location, int> &location_pair : locations ) {
        dropping.emplace( location_pair.first.get_item(), location_pair.second );
    }
    return ccb::domains::character::weight_carried_with_tweaks( char_self,  Character::item_tweaks( { dropping } ) );
}

units::mass ccb::domains::character::weight_carried_with_tweaks( const Character &char_self,
        const Character::item_tweaks &tweaks )
{
    const std::map<const item *, int> empty;
    const std::map<const item *, int> &without = tweaks.without_items ? *tweaks.without_items :
            empty;

    // Worn items
    units::mass ret = char_self.inventory_state().worn.weight_carried_with_tweaks( without );

    // Wielded item
    units::mass weaponweight = 0_gram;
    if( !without.count( &char_self.inventory_state().weapon ) ) {
        weaponweight += char_self.inventory_state().weapon.weight();
        for( const item *i : ccb::domains::items::all_items_ptr( char_self.inventory_state().weapon,
                pocket_type::CONTAINER ) ) {
            if( i->count_by_charges() ) {
                weaponweight -= get_selected_stack_weight( i, without );
            } else if( without.count( i ) ) {
                weaponweight -= i->weight();
            }
        }
    } else if( char_self.inventory_state().weapon.count_by_charges() ) {
        weaponweight += char_self.inventory_state().weapon.weight() - get_selected_stack_weight(
                            &char_self.inventory_state().weapon, without );
    }

    // Exclude wielded item if using lifting tool
    if( ( weaponweight + ret <= char_self.weight_capacity() ) ||
        ( ( char_self.world() != nullptr && char_self.world()->sim_world() != nullptr &&
            char_self.world()->sim_world()->new_game ) ||
          ccb::domains::character::best_nearby_lifting_assist( char_self ) < weaponweight ) ) {
        ret += weaponweight;
        char_self.inventory_state().using_lifting_assist = false;
    } else {
        char_self.inventory_state().using_lifting_assist = true;
    }

    return ret;
}

bool Character::can_pickVolume( const item &it, bool, const item *avoid,
                                const bool ignore_pkt_settings ) const
{
    if( ( avoid == nullptr || &inventory_.weapon != avoid ) &&
        ccb::domains::items::can_contain( inventory_.weapon,  it, false, false,
                                          ignore_pkt_settings ).success() ) {
        return true;
    }
    if( inventory_.worn.can_pickVolume( it, ignore_pkt_settings ) ) {
        return true;
    }
    return false;
}

bool ccb::domains::character::can_pickVolume_partial( const Character &char_self,  const item &it,
        bool, const item *avoid,
        const bool ignore_pkt_settings, const bool ignore_non_container_pocket )
{
    item copy = it;
    if( it.count_by_charges() ) {
        copy.charges = 1;
    }

    if( ( avoid == nullptr || &char_self.inventory_state().weapon != avoid ) &&
        ccb::domains::items::can_contain( char_self.inventory_state().weapon,  copy, false, false,
                                          ignore_pkt_settings, ignore_non_container_pocket
                                        ).success() ) {
        return true;
    }

    return char_self.inventory_state().worn.can_pickVolume( copy, ignore_pkt_settings,
            ignore_non_container_pocket );
}

bool ccb::domains::character::can_pickWeight( const Character &char_self,  const item &it,
        bool safe )
{
    if( !safe ) {
        return ( char_self.weight_carried() + it.weight() <= ccb::domains::character::max_pickup_capacity(
                     char_self ) );
    } else {
        return ( char_self.weight_carried() + it.weight() <= char_self.weight_capacity() );
    }
}

bool ccb::domains::character::can_pickWeight_partial( const Character &char_self,  const item &it,
        bool safe )
{
    item copy = it;
    if( it.count_by_charges() ) {
        copy.charges = 1;
    }

    return ccb::domains::character::can_pickWeight( char_self,  copy, safe );
}

bool ccb::domains::character::has_worn_module_with_flag( Character &char_self,  const flag_id &f )
{
    std::vector<item_location> flag_items = ccb::domains::character::cache_get_items_with( char_self,
                                            f );
    bool has_flag = std::any_of( flag_items.begin(), flag_items.end(),
    [&char_self]( item_location & i ) {
        return ccb::domains::character::is_worn_module( char_self,  *i );
    } );
    return has_flag;
}

void Character::calc_encumbrance()
{
    calc_encumbrance( item() );
}

void Character::calc_encumbrance( const item &new_item )
{
    std::map<bodypart_id, encumbrance_data> enc;
    inventory_.worn.item_encumb( enc, new_item, *this );
    ccb::domains::character::mut_cbm_encumb( *this,  enc );
    ccb::domains::character::calc_bmi_encumb( *this,  enc );

    for( const std::pair<const bodypart_id, encumbrance_data> &elem : enc ) {
        set_part_encumbrance_data( elem.first, elem.second );
    }

}

void layer_details::reset()
{
    *this = layer_details();
}

// The stacking penalty applies by doubling the encumbrance of
// each item except the highest encumbrance one.
// So we add them together and then subtract out the highest.
int layer_details::layer( const int encumbrance, bool conflicts )
{
    /*
     * We should only get to this point with an encumbrance value of 0
     * if the item is 'semitangible'. A normal item has a minimum of
     * 2 encumbrance for layer penalty purposes.
     * ( even if normally its encumbrance is 0 )
     */
    if( encumbrance == 0 ) {
        return total; // skip over the other logic because this item doesn't count
    }

    // if this layer has conflicting pieces then add that information
    if( conflicts ) {
        is_conflicting = true;
    }

    pieces.push_back( encumbrance );

    int current = total;
    if( encumbrance > max ) {
        total += max;   // *now* the old max is counted, just ignore the new max
        max = encumbrance;
    } else {
        total += encumbrance;
    }
    return total - current;
}

body_part_set ccb::domains::character::exclusive_flag_coverage( const Character &char_self,
        const flag_id &flag )
{
    body_part_set ret;
    ret.fill( char_self.get_all_body_parts() );
    return char_self.inventory_state().worn.exclusive_flag_coverage( ret, flag );
}

bool ccb::domains::character::has_mission_item( const Character &char_self,  int mission_id )
{
    return mission_id != -1 && char_self.has_item_with( Character::has_mission_item_filter{ mission_id } );
}

bool ccb::domains::character::covered_with_flag( const Character &char_self,  const flag_id &f,
        const body_part_set &parts )
{
    if( parts.none() ) {
        return true;
    }

    return char_self.inventory_state().worn.covered_with_flag( f, parts );
}

bool ccb::domains::character::is_waterproof( const Character &char_self,
        const body_part_set &parts )
{
    return ccb::domains::character::covered_with_flag( char_self,  flag_WATERPROOF, parts );
}

units::volume ccb::domains::character::free_space( const Character &char_self,
        const std::function<bool( const item_pocket & )>
        &include_pocket,
        const std::function<bool( const item_pocket & )> &check_pocket_tree )
{
    units::volume expansion =
        0_ml; // discarded, currently don't care if the character's held item would need to get bigger
    return ccb::domains::items::get_remaining_volume_recursive( char_self.inventory_state().weapon,
            include_pocket, check_pocket_tree, expansion )
           + char_self.inventory_state().worn.remaining_volume_recursive( include_pocket, check_pocket_tree );
}

units::mass ccb::domains::character::free_weight_capacity( const Character &char_self )
{
    units::mass weight_capacity = 0_gram;
    weight_capacity += ccb::domains::items::get_remaining_weight_capacity(
                           char_self.inventory_state().weapon );
    weight_capacity += char_self.inventory_state().worn.free_weight_capacity();
    return weight_capacity;
}

units::volume ccb::domains::character::volume_capacity( const Character &char_self,
        const std::function<bool( const item_pocket & )>
        &include_pocket )
{
    units::volume volume_capacity = 0_ml;
    volume_capacity += ccb::domains::items::get_volume_capacity( char_self.inventory_state().weapon,
                       include_pocket );
    volume_capacity += char_self.inventory_state().worn.volume_capacity( include_pocket );
    return volume_capacity;
}

units::volume ccb::domains::character::volume_capacity_recursive( const Character &char_self,
        const std::function<bool( const item_pocket & )> &include_pocket,
        const std::function<bool( const item_pocket & )> &check_pocket_tree )
{
    units::volume volume_capacity = 0_ml;
    // discard, currently don't care if inventory has to grow in overall volume
    units::volume expansion = 0_ml;
    volume_capacity += ccb::domains::items::get_volume_capacity_recursive(
                           char_self.inventory_state().weapon,  include_pocket,
                           check_pocket_tree,
                           expansion
                       );
    for( const item &it : char_self.inventory_state().worn.worn_items() ) {
        volume_capacity += ccb::domains::items::get_volume_capacity_recursive( it,  include_pocket,
                           check_pocket_tree,
                           expansion
                                                                             );
    }
    return volume_capacity;
}

units::volume Character::volume_carried() const
{
    units::volume volume = 0_ml;
    volume += inventory_.weapon.volume();
    for( const item &it : inventory_.worn.worn ) {
        volume += it.volume();
    }
    return volume;
}

std::optional<std::list<item>::iterator> Character::wear_item( const item &to_wear,
        bool interactive, bool do_calc_encumbrance, bool do_sort_items, bool quiet )
{
    ccb::domains::character::invalidate_inventory_validity_cache( *this );
    ccb::domains::character::invalidate_leak_level_cache( *this );
    const auto ret = can_wear( to_wear );
    if( !ret.success() ) {
        if( interactive ) {
            add_msg_if_player( m_info, "%s", ret.c_str() );
        }
        return std::nullopt;
    }

    if( world() != nullptr && ( to_wear.runtime_state().world != world() ||
                                !to_wear.uid().is_valid() ) ) {
        item bound_to_wear( to_wear );
        ccb::domains::items::bind_item_world( bound_to_wear, world() );
        return inventory_.worn.wear_item( *this, bound_to_wear, interactive, do_calc_encumbrance,
                                          do_sort_items, quiet );
    }
    return inventory_.worn.wear_item( *this, to_wear, interactive, do_calc_encumbrance, do_sort_items,
                                      quiet );
}

int Character::amount_worn( const itype_id &id ) const
{
    return inventory_.worn.amount_worn( id );
}
