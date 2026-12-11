#include "mon_internal.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"

static const efftype_id effect_monster_armor( "monster_armor" );
static const flag_id json_flag_FILTHY( "FILTHY" );
static const efftype_id effect_ridden( "ridden" );
static const mon_flag_str_id mon_flag_COLDPROOF( "COLDPROOF" );
static const pet_slot_id pet_slot_armor( "armor" );
static const pet_slot_id pet_slot_saddle( "saddle" );
static const pet_slot_id pet_slot_storage( "storage" );
static const species_id species_ZOMBIE( "ZOMBIE" );

int monster::get_worn_armor_val( const damage_type_id &dt ) const
{
    if( !has_effect( effect_monster_armor ) ) {
        return 0;
    }
    if( armor_item ) {
        return ccb::domains::items::resist( *(armor_item),  dt );
    }
    return 0;
}

const item *monster::get_pet_equipment( const pet_slot_id &slot ) const
{
    if( slot == pet_slot_saddle ) {
        return tack_item.get();
    }
    if( slot == pet_slot_armor ) {
        return armor_item.get();
    }
    if( slot == pet_slot_storage ) {
        return storage_item.get();
    }
    const auto iter = custom_pet_equipment.find( slot );
    return iter == custom_pet_equipment.end() ? nullptr : iter->second.get();
}

item *monster::get_pet_equipment( const pet_slot_id &slot )
{
    return const_cast<item *>( std::as_const( *this ).get_pet_equipment( slot ) );
}

const item *monster::get_pet_storage() const
{
    if( storage_item ) {
        return storage_item.get();
    }
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( slot.min_storage > 0_ml ) {
            if( const item *equipment = get_pet_equipment( slot.id ) ) {
                return equipment;
            }
        }
    }
    return nullptr;
}

item *monster::get_pet_storage()
{
    return const_cast<item *>( std::as_const( *this ).get_pet_storage() );
}

std::vector<const item *> monster::get_pet_storages() const
{
    std::vector<const item *> result;
    if( storage_item ) {
        result.push_back( storage_item.get() );
    }
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( slot.id != pet_slot_storage && slot.min_storage > 0_ml ) {
            if( const item *equipment = get_pet_equipment( slot.id ) ) {
                result.push_back( equipment );
            }
        }
    }
    return result;
}

std::vector<item *> monster::get_pet_storages()
{
    std::vector<item *> result;
    for( const item *storage : std::as_const( *this ).get_pet_storages() ) {
        result.push_back( const_cast<item *>( storage ) );
    }
    return result;
}

const item *monster::find_pet_storage( const item &cargo ) const
{
    for( const item *storage : get_pet_storages() ) {
        if( ccb::domains::items::can_contain_directly( *(storage),  cargo ).success() ) {
            return storage;
        }
    }
    return nullptr;
}

item *monster::find_pet_storage( const item &cargo )
{
    return const_cast<item *>( std::as_const( *this ).find_pet_storage( cargo ) );
}

std::optional<pet_slot_id> monster::get_pet_storage_slot() const
{
    if( storage_item ) {
        return pet_slot_storage;
    }
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( slot.id == pet_slot_storage ) {
            continue;
        }
        if( slot.min_storage > 0_ml && has_pet_equipment( slot.id ) ) {
            return slot.id;
        }
    }
    return std::nullopt;
}

int monster::pet_storage_count() const
{
    int result = 0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( slot.min_storage > 0_ml && has_pet_equipment( slot.id ) ) {
            ++result;
        }
    }
    return result;
}

bool monster::has_pet_equipment( const pet_slot_id &slot ) const
{
    return get_pet_equipment( slot ) != nullptr;
}

bool monster::pet_slot_available( const pet_slot_id &slot ) const
{
    if( !slot.is_valid() ) {
        return false;
    }
    const std::optional<pet_slot_id> parent = get_pet_slot_parent( slot );
    return !parent || has_pet_equipment( *parent );
}

bool monster::equip_pet_equipment( const pet_slot_id &slot, const item &equipment )
{
    if( !pet_slot_available( slot ) || has_pet_equipment( slot ) ||
        !slot.obj().accepts( equipment, *this ) ) {
        return false;
    }

    cata::value_ptr<item> equipped = cata::make_value<item>( equipment );
    if( slot == pet_slot_saddle ) {
        tack_item = std::move( equipped );
    } else if( slot == pet_slot_armor ) {
        equipped->set_var( "pet_armor", "true" );
        armor_item = std::move( equipped );
    } else if( slot == pet_slot_storage ) {
        storage_item = std::move( equipped );
    } else {
        custom_pet_equipment[slot] = std::move( equipped );
    }

    std::set<efftype_id> passive_effects( slot.obj().passive_effects.begin(),
                                          slot.obj().passive_effects.end() );
    if( equipment.type->pet_equipment ) {
        passive_effects.insert( equipment.type->pet_equipment->passive_effects.begin(),
                                equipment.type->pet_equipment->passive_effects.end() );
    }
    for( const efftype_id &effect : passive_effects ) {
        add_effect( effect, 1_turns, true );
    }
    return true;
}

cata::value_ptr<item> monster::remove_pet_equipment( const pet_slot_id &slot )
{
    if( !slot.is_valid() || !has_pet_equipment( slot ) ) {
        return {};
    }
    for( const pet_slot_id &child : slot.obj().sub_slots ) {
        if( has_pet_equipment( child ) ) {
            return {};
        }
    }

    const item *installed = get_pet_equipment( slot );
    std::set<efftype_id> removed_effects( slot.obj().passive_effects.begin(),
                                          slot.obj().passive_effects.end() );
    if( installed->type->pet_equipment ) {
        removed_effects.insert( installed->type->pet_equipment->passive_effects.begin(),
                                installed->type->pet_equipment->passive_effects.end() );
    }

    cata::value_ptr<item> removed;
    if( slot == pet_slot_saddle ) {
        removed = std::move( tack_item );
    } else if( slot == pet_slot_armor ) {
        armor_item->erase_var( "pet_armor" );
        removed = std::move( armor_item );
    } else if( slot == pet_slot_storage ) {
        removed = std::move( storage_item );
    } else {
        auto iter = custom_pet_equipment.find( slot );
        removed = std::move( iter->second );
        custom_pet_equipment.erase( iter );
    }

    for( const efftype_id &effect : removed_effects ) {
        const bool supplied_elsewhere = std::any_of(
                                            get_all_pet_slots().begin(), get_all_pet_slots().end(),
        [this, &slot, &effect]( const pet_slot & other ) {
            if( other.id == slot ) {
                return false;
            }
            const item *other_equipment = get_pet_equipment( other.id );
            if( other_equipment == nullptr ) {
                return false;
            }
            if( std::find( other.passive_effects.begin(), other.passive_effects.end(), effect ) !=
                other.passive_effects.end() ) {
                return true;
            }
            const islot_pet_equipment *item_data = other_equipment->type->pet_equipment.get();
            return item_data != nullptr &&
                   std::find( item_data->passive_effects.begin(), item_data->passive_effects.end(),
                              effect ) != item_data->passive_effects.end();
        } );
        if( !supplied_elsewhere ) {
            remove_effect( effect );
        }
    }
    return removed;
}

int monster::pet_equipment_mount_threshold_delta() const
{
    int result = 0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = get_pet_equipment( slot.id ) ) {
            result += slot.mount_threshold_delta;
            if( equipment->type->pet_equipment ) {
                result += equipment->type->pet_equipment->mount_threshold_delta;
            }
        }
    }
    return result;
}

double monster::pet_equipment_melee_hit_multiplier() const
{
    double result = 1.0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = get_pet_equipment( slot.id ) ) {
            result *= slot.melee_hit_multiplier;
            if( equipment->type->pet_equipment ) {
                result *= equipment->type->pet_equipment->melee_hit_multiplier;
            }
        }
    }
    return result;
}

double monster::pet_equipment_melee_damage_multiplier() const
{
    double result = 1.0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = get_pet_equipment( slot.id ) ) {
            result *= slot.melee_damage_multiplier;
            if( equipment->type->pet_equipment ) {
                result *= equipment->type->pet_equipment->melee_damage_multiplier;
            }
        }
    }
    return result;
}

double monster::pet_equipment_fear_multiplier() const
{
    double result = 1.0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = get_pet_equipment( slot.id ) ) {
            result *= slot.fear_multiplier;
            if( equipment->type->pet_equipment ) {
                result *= equipment->type->pet_equipment->fear_multiplier;
            }
        }
    }
    return result;
}

double monster::pet_equipment_spook_multiplier() const
{
    double result = 1.0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = get_pet_equipment( slot.id ) ) {
            result *= slot.fear_multiplier * slot.spook_multiplier;
            if( equipment->type->pet_equipment ) {
                result *= equipment->type->pet_equipment->fear_multiplier;
                result *= equipment->type->pet_equipment->spook_multiplier;
            }
        }
    }
    return std::clamp( result, 0.1, 2.0 );
}

double monster::pet_equipment_mounted_move_cost_multiplier() const
{
    double result = 1.0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = get_pet_equipment( slot.id ) ) {
            result *= slot.mounted_move_cost_multiplier;
            if( equipment->type->pet_equipment ) {
                result *= equipment->type->pet_equipment->mounted_move_cost_multiplier;
            }
        }
    }
    return std::clamp( result, 0.5, 2.0 );
}

units::energy monster::use_mech_power( units::energy amt )
{
    if( is_hallucination() || !has_flag( mon_flag_RIDEABLE_MECH ) || !battery_item ) {
        return 0_kJ;
    }
    const int max_drain = battery_item->ammo_remaining( );
    const int consumption = std::min( static_cast<int>( units::to_kilojoule( amt ) ), max_drain );
    map *const here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                      &world()->current_map() : nullptr;
    ccb::domains::items::ammo_consume( *(battery_item), consumption, here, pos_bub(), nullptr );
    return units::from_kilojoule( static_cast<std::int64_t>( consumption ) );
}

int monster::mech_str_addition() const
{
    return type->mech_str_bonus;
}

bool monster::check_mech_powered() const
{
    if( is_hallucination() || !has_flag( mon_flag_RIDEABLE_MECH ) || !battery_item ) {
        return false;
    }
    if( battery_item->ammo_remaining( ) <= 0 ) {
        return false;
    }
    const itype &type = *battery_item->type;
    if( battery_item->ammo_remaining( ) <= type.magazine->capacity / 10 &&
        ccb::sim::random::chance( world(),  10 ) ) {
        ccb::sim::messages::push( world(),  m_bad,
                                  _( "Your %s emits a beeping noise as its batteries start to get low." ),
                                  get_name() );
    }
    return true;
}

void monster::generate_inventory( bool disableDrops )
{
    if( is_hallucination() ) {
        return;
    }
    if( type->death_drops.is_empty() ) {
        return;
    }

    const north_america::scoped_regional_loot loot( world(), pos_abs().xy() );
    std::vector<item> new_items = item_group::items_from( type->death_drops,
                                  calendar::start_of_cataclysm_for( world() ),
                                  spawn_flags::use_spawn_rate, world() );

    for( item &it : new_items ) {
        if( has_flag( mon_flag_FILTHY ) ) {
            if( ( it.is_armor() || ccb::domains::items::is_pet_armor( it ) ) && !it.is_gun() ) {
                // handle wearable guns as a special case
                it.set_flag( json_flag_FILTHY );
                for( item *pocket : it.get_contents().get_added_pockets_mutable() ) {
                    pocket->set_flag( json_flag_FILTHY );
                }
            }
        }
        inv.push_back( it );
    }
    no_extra_death_drops = disableDrops;
}

void monster::add_item( const item &it )
{
    inv.push_back( it );
}

units::mass monster::get_carried_weight() const
{
    units::mass total_weight = 0_gram;
    if( tack_item ) {
        total_weight += tack_item->weight();
    }
    if( storage_item ) {
        total_weight += storage_item->weight();
    }
    if( armor_item ) {
        total_weight += armor_item->weight();
    }
    for( const auto &[slot, equipment] : custom_pet_equipment ) {
        if( equipment ) {
            total_weight += equipment->weight();
        }
    }
    for( const item &it : inv ) {
        total_weight += it.weight();
    }
    return total_weight;
}

units::mass monster::get_load_weight( const Character *rider ) const
{
    if( rider == nullptr && has_effect( effect_ridden ) ) {
        rider = mounted_player;
    }
    return get_carried_weight() + ( rider != nullptr ? rider->get_weight() : 0_gram );
}

units::volume monster::get_carried_volume() const
{
    units::volume total_volume = 0_ml;
    for( const item &it : inv ) {
        total_volume += it.volume();
    }
    return total_volume;
}

void monster::move_special_item_to_inv( cata::value_ptr<item> &it )
{
    if( it ) {
        add_item( *it );
        it.reset();
    }
}

void monster::init_from_item( item &itm )
{
    if( itm.is_corpse() && in_species( species_ZOMBIE ) &&
        !is_hallucination() && !has_flag( mon_flag_FIREY ) && !has_flag( mon_flag_COLDPROOF.id() ) &&
        itm.temperature > units::from_kelvin( 0 ) ) {
        init_frozen_temperature( units::to_celsius( itm.temperature ) );
    }
    if( itm.is_corpse() ) {
        set_speed_base( get_speed_base() * 0.8 );
        const int burnt_penalty = itm.burnt;
        hp = static_cast<int>( hp * 0.7 );
        if( itm.damage_level() > 0 ) {
            set_speed_base( speed_base / ( itm.damage_level() + 1 ) );
            hp /= itm.damage_level() + 1;
        }

        hp -= burnt_penalty;

        // HP can be 0 or less, in this case revive_corpse will just deactivate the corpse
        if( hp > 0 && type->has_flag( mon_flag_REVIVES_HEALTHY ) ) {
            hp = type->hp;
            set_speed_base( type->speed );
        }
        // if parent corpse is revives healthy *and* dormant, so will the monster
        const mtype *corpse_mtype = ccb::domains::items::get_mtype( itm );
        if( hp > 0 && corpse_mtype->has_flag( mon_flag_REVIVES_HEALTHY ) &&
            corpse_mtype->has_flag( mon_flag_DORMANT ) ) {
            hp = type->hp;
            set_speed_base( type->speed );
        }
        upgrade_time = itm.get_var( "upgrade_time", -1 );
        for( item *it : itm.all_items_top( pocket_type::CONTAINER ) ) {
            if( it->is_armor() ) {
                it->set_flag( json_flag_FILTHY );
                for( item *pocket : it->get_contents().get_added_pockets_mutable() ) {
                    pocket->set_flag( json_flag_FILTHY );
                }
            }
            inv.push_back( *it );
            itm.remove_item( *it );
        }
        //Move dissectables (installed bionics, etc)
        for( item *dissectable : itm.all_items_top( pocket_type::CORPSE ) ) {
            dissectable_inv.push_back( *dissectable );
            itm.remove_item( *dissectable );
        }
    } else {
        // must be a robot
        const int damfac = itm.max_damage() - std::max( 0, itm.damage() ) + 1;
        // One hp at least, everything else would be unfair (happens only to monster with *very* low hp),
        hp = std::max( 1, hp * damfac / ( itm.max_damage() + 1 ) );
    }
}

item monster::to_item() const
{
    if( type->revert_to_itype.is_empty() ) {
        return item();
    }
    // Birthday is wrong, but the item created here does not use it anyway (I hope).
    item result( type->revert_to_itype, calendar::now( world() ) );
    const int damfac = std::max( 1, ( result.max_damage() + 1 ) * hp / type->hp );
    result.set_damage( std::max( 0, ( result.max_damage() + 1 ) - damfac ) );
    return result;
}
