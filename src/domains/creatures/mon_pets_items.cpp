#include "mon_internal.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/npc/npc.h"
#include "domains/creatures/monster.h"

static const efftype_id effect_monster_armor( "monster_armor" );
static const flag_id json_flag_FILTHY( "FILTHY" );
static const efftype_id effect_ridden( "ridden" );
static const mon_flag_str_id mon_flag_COLDPROOF( "COLDPROOF" );
static const pet_slot_id pet_slot_armor( "armor" );
static const pet_slot_id pet_slot_saddle( "saddle" );
static const pet_slot_id pet_slot_storage( "storage" );
static const species_id species_ZOMBIE( "ZOMBIE" );

int ccb::domains::creatures::get_worn_armor_val( const monster &mon,  const damage_type_id &dt )
{
    if( !mon.has_effect( effect_monster_armor ) ) {
        return 0;
    }
    if( mon.armor_item ) {
        return ccb::domains::items::resist( *( mon.armor_item ),  dt );
    }
    return 0;
}

const item *ccb::domains::creatures::get_pet_equipment( const monster &mon,
        const pet_slot_id &slot )
{
    if( slot == pet_slot_saddle ) {
        return mon.tack_item.get();
    }
    if( slot == pet_slot_armor ) {
        return mon.armor_item.get();
    }
    if( slot == pet_slot_storage ) {
        return mon.storage_item.get();
    }
    const auto iter = mon.custom_pet_equipment.find( slot );
    return iter == mon.custom_pet_equipment.end() ? nullptr : iter->second.get();
}

item *ccb::domains::creatures::get_pet_equipment( monster &mon,  const pet_slot_id &slot )
{
    return const_cast<item *>( ccb::domains::creatures::get_pet_equipment( std::as_const( mon ),
                               slot ) );
}

const item *ccb::domains::creatures::get_pet_storage( const monster &mon )
{
    if( mon.storage_item ) {
        return mon.storage_item.get();
    }
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( slot.min_storage > 0_ml ) {
            if( const item *equipment = ccb::domains::creatures::get_pet_equipment( mon, slot.id ) ) {
                return equipment;
            }
        }
    }
    return nullptr;
}

item *ccb::domains::creatures::get_pet_storage( monster &mon )
{
    return const_cast<item *>( ccb::domains::creatures::get_pet_storage( std::as_const( mon ) ) );
}

std::vector<const item *> ccb::domains::creatures::get_pet_storages( const monster &mon )
{
    std::vector<const item *> result;
    if( mon.storage_item ) {
        result.push_back( mon.storage_item.get() );
    }
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( slot.id != pet_slot_storage && slot.min_storage > 0_ml ) {
            if( const item *equipment = ccb::domains::creatures::get_pet_equipment( mon, slot.id ) ) {
                result.push_back( equipment );
            }
        }
    }
    return result;
}

std::vector<item *> ccb::domains::creatures::get_pet_storages( monster &mon )
{
    std::vector<item *> result;
    for( const item *storage : ccb::domains::creatures::get_pet_storages( std::as_const( mon ) ) ) {
        result.push_back( const_cast<item *>( storage ) );
    }
    return result;
}

const item *ccb::domains::creatures::find_pet_storage( const monster &mon,  const item &cargo )
{
    for( const item *storage : ccb::domains::creatures::get_pet_storages( mon ) ) {
        if( ccb::domains::items::can_contain_directly( *( storage ),  cargo ).success() ) {
            return storage;
        }
    }
    return nullptr;
}

item *ccb::domains::creatures::find_pet_storage( monster &mon,  const item &cargo )
{
    return const_cast<item *>( ccb::domains::creatures::find_pet_storage( std::as_const( mon ),
                               cargo ) );
}

std::optional<pet_slot_id> ccb::domains::creatures::get_pet_storage_slot( const monster &mon )
{
    if( mon.storage_item ) {
        return pet_slot_storage;
    }
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( slot.id == pet_slot_storage ) {
            continue;
        }
        if( slot.min_storage > 0_ml && ccb::domains::creatures::has_pet_equipment( mon, slot.id ) ) {
            return slot.id;
        }
    }
    return std::nullopt;
}

int ccb::domains::creatures::pet_storage_count( const monster &mon )
{
    int result = 0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( slot.min_storage > 0_ml && ccb::domains::creatures::has_pet_equipment( mon, slot.id ) ) {
            ++result;
        }
    }
    return result;
}

bool ccb::domains::creatures::has_pet_equipment( const monster &mon,  const pet_slot_id &slot )
{
    return ccb::domains::creatures::get_pet_equipment( mon, slot ) != nullptr;
}

bool ccb::domains::creatures::pet_slot_available( const monster &mon,  const pet_slot_id &slot )
{
    if( !slot.is_valid() ) {
        return false;
    }
    const std::optional<pet_slot_id> parent = get_pet_slot_parent( slot );
    return !parent || ccb::domains::creatures::has_pet_equipment( mon, *parent );
}

bool ccb::domains::creatures::equip_pet_equipment( monster &mon,  const pet_slot_id &slot,
        const item &equipment )
{
    if( !ccb::domains::creatures::pet_slot_available( mon, slot ) ||
        ccb::domains::creatures::has_pet_equipment( mon, slot ) ||
        !slot.obj().accepts( equipment, mon ) ) {
        return false;
    }

    cata::value_ptr<item> equipped = cata::make_value<item>( equipment );
    if( slot == pet_slot_saddle ) {
        mon.tack_item = std::move( equipped );
    } else if( slot == pet_slot_armor ) {
        equipped->set_var( "pet_armor", "true" );
        mon.armor_item = std::move( equipped );
    } else if( slot == pet_slot_storage ) {
        mon.storage_item = std::move( equipped );
    } else {
        mon.custom_pet_equipment[slot] = std::move( equipped );
    }

    std::set<efftype_id> passive_effects( slot.obj().passive_effects.begin(),
                                          slot.obj().passive_effects.end() );
    if( equipment.type->pet_equipment ) {
        passive_effects.insert( equipment.type->pet_equipment->passive_effects.begin(),
                                equipment.type->pet_equipment->passive_effects.end() );
    }
    for( const efftype_id &effect : passive_effects ) {
        mon.add_effect( effect, 1_turns, true );
    }
    return true;
}

cata::value_ptr<item> ccb::domains::creatures::remove_pet_equipment( monster &mon,
        const pet_slot_id &slot )
{
    if( !slot.is_valid() || !ccb::domains::creatures::has_pet_equipment( mon, slot ) ) {
        return {};
    }
    for( const pet_slot_id &child : slot.obj().sub_slots ) {
        if( ccb::domains::creatures::has_pet_equipment( mon, child ) ) {
            return {};
        }
    }

    const item *installed = ccb::domains::creatures::get_pet_equipment( mon, slot );
    std::set<efftype_id> removed_effects( slot.obj().passive_effects.begin(),
                                          slot.obj().passive_effects.end() );
    if( installed->type->pet_equipment ) {
        removed_effects.insert( installed->type->pet_equipment->passive_effects.begin(),
                                installed->type->pet_equipment->passive_effects.end() );
    }

    cata::value_ptr<item> removed;
    if( slot == pet_slot_saddle ) {
        removed = std::move( mon.tack_item );
    } else if( slot == pet_slot_armor ) {
        mon.armor_item->erase_var( "pet_armor" );
        removed = std::move( mon.armor_item );
    } else if( slot == pet_slot_storage ) {
        removed = std::move( mon.storage_item );
    } else {
        auto iter = mon.custom_pet_equipment.find( slot );
        removed = std::move( iter->second );
        mon.custom_pet_equipment.erase( iter );
    }

    for( const efftype_id &effect : removed_effects ) {
        const bool supplied_elsewhere = std::any_of(
                                            get_all_pet_slots().begin(), get_all_pet_slots().end(),
        [&mon, &slot, &effect]( const pet_slot & other ) {
            if( other.id == slot ) {
                return false;
            }
            const item *other_equipment = ccb::domains::creatures::get_pet_equipment( mon, other.id );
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
            mon.remove_effect( effect );
        }
    }
    return removed;
}

int ccb::domains::creatures::pet_equipment_mount_threshold_delta( const monster &mon )
{
    int result = 0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = ccb::domains::creatures::get_pet_equipment( mon, slot.id ) ) {
            result += slot.mount_threshold_delta;
            if( equipment->type->pet_equipment ) {
                result += equipment->type->pet_equipment->mount_threshold_delta;
            }
        }
    }
    return result;
}

double ccb::domains::creatures::pet_equipment_melee_hit_multiplier( const monster &mon )
{
    double result = 1.0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = ccb::domains::creatures::get_pet_equipment( mon, slot.id ) ) {
            result *= slot.melee_hit_multiplier;
            if( equipment->type->pet_equipment ) {
                result *= equipment->type->pet_equipment->melee_hit_multiplier;
            }
        }
    }
    return result;
}

double ccb::domains::creatures::pet_equipment_melee_damage_multiplier( const monster &mon )
{
    double result = 1.0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = ccb::domains::creatures::get_pet_equipment( mon, slot.id ) ) {
            result *= slot.melee_damage_multiplier;
            if( equipment->type->pet_equipment ) {
                result *= equipment->type->pet_equipment->melee_damage_multiplier;
            }
        }
    }
    return result;
}

double ccb::domains::creatures::pet_equipment_fear_multiplier( const monster &mon )
{
    double result = 1.0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = ccb::domains::creatures::get_pet_equipment( mon, slot.id ) ) {
            result *= slot.fear_multiplier;
            if( equipment->type->pet_equipment ) {
                result *= equipment->type->pet_equipment->fear_multiplier;
            }
        }
    }
    return result;
}

double ccb::domains::creatures::pet_equipment_spook_multiplier( const monster &mon )
{
    double result = 1.0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = ccb::domains::creatures::get_pet_equipment( mon, slot.id ) ) {
            result *= slot.fear_multiplier * slot.spook_multiplier;
            if( equipment->type->pet_equipment ) {
                result *= equipment->type->pet_equipment->fear_multiplier;
                result *= equipment->type->pet_equipment->spook_multiplier;
            }
        }
    }
    return std::clamp( result, 0.1, 2.0 );
}

double ccb::domains::creatures::pet_equipment_mounted_move_cost_multiplier( const monster &mon )
{
    double result = 1.0;
    for( const pet_slot &slot : get_all_pet_slots() ) {
        if( const item *equipment = ccb::domains::creatures::get_pet_equipment( mon, slot.id ) ) {
            result *= slot.mounted_move_cost_multiplier;
            if( equipment->type->pet_equipment ) {
                result *= equipment->type->pet_equipment->mounted_move_cost_multiplier;
            }
        }
    }
    return std::clamp( result, 0.5, 2.0 );
}

units::energy ccb::domains::creatures::use_mech_power( monster &mon,  units::energy amt )
{
    if( mon.is_hallucination() || !mon.has_flag( mon_flag_RIDEABLE_MECH ) || !mon.battery_item ) {
        return 0_kJ;
    }
    const int max_drain = mon.battery_item->ammo_remaining( );
    const int consumption = std::min( static_cast<int>( units::to_kilojoule( amt ) ), max_drain );
    map *const here = ( mon.world() != nullptr && mon.world()->active_map_context() != nullptr ) ?
                      &mon.world()->current_map() : nullptr;
    ccb::domains::items::ammo_consume( *( mon.battery_item ), consumption, here, mon.pos_bub(),
                                       nullptr );
    return units::from_kilojoule( static_cast<std::int64_t>( consumption ) );
}

int ccb::domains::creatures::mech_str_addition( const monster &mon )
{
    return mon.type->mech_str_bonus;
}

bool ccb::domains::creatures::check_mech_powered( const monster &mon )
{
    if( mon.is_hallucination() || !mon.has_flag( mon_flag_RIDEABLE_MECH ) || !mon.battery_item ) {
        return false;
    }
    if( mon.battery_item->ammo_remaining( ) <= 0 ) {
        return false;
    }
    const itype &type = *mon.battery_item->type;
    if( mon.battery_item->ammo_remaining( ) <= type.magazine->capacity / 10 &&
        ccb::sim::random::chance( mon.world(),  10 ) ) {
        ccb::sim::messages::push( mon.world(),  m_bad,
                                  _( "Your %s emits a beeping noise as its batteries start to get low." ),
                                  mon.get_name() );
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

units::mass ccb::domains::creatures::get_carried_weight( const monster &mon )
{
    units::mass total_weight = 0_gram;
    if( mon.tack_item ) {
        total_weight += mon.tack_item->weight();
    }
    if( mon.storage_item ) {
        total_weight += mon.storage_item->weight();
    }
    if( mon.armor_item ) {
        total_weight += mon.armor_item->weight();
    }
    for( const auto &[slot, equipment] : mon.custom_pet_equipment ) {
        if( equipment ) {
            total_weight += equipment->weight();
        }
    }
    for( const item &it : mon.inv ) {
        total_weight += it.weight();
    }
    return total_weight;
}

units::mass ccb::domains::creatures::get_load_weight( const monster &mon,  const Character *rider )
{
    if( rider == nullptr && mon.has_effect( effect_ridden ) ) {
        rider = mon.mounted_player;
    }
    return ccb::domains::creatures::get_carried_weight( mon ) + ( rider != nullptr ? rider->get_weight()
            : 0_gram );
}

units::volume ccb::domains::creatures::get_carried_volume( const monster &mon )
{
    units::volume total_volume = 0_ml;
    for( const item &it : mon.inv ) {
        total_volume += it.volume();
    }
    return total_volume;
}

void ccb::domains::creatures::move_special_item_to_inv( monster &mon,  cata::value_ptr<item> &it )
{
    if( it ) {
        mon.add_item( *it );
        it.reset();
    }
}

void monster::init_from_item( item &itm )
{
    if( itm.is_corpse() && in_species( species_ZOMBIE ) &&
        !is_hallucination() && !has_flag( mon_flag_FIREY ) && !has_flag( mon_flag_COLDPROOF.id() ) &&
        itm.temperature > units::from_kelvin( 0 ) ) {
        ccb::domains::creatures::init_frozen_temperature( *this,  units::to_celsius( itm.temperature ) );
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
