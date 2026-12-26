#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_inventory_ops.h"

static const ammotype ammo_battery( "battery" );
static const ammotype ammo_bolt( "bolt" );
static const item_category_id item_category_spare_parts( "spare_parts" );
static const item_category_id item_category_tools( "tools" );
static const item_category_id item_category_weapons( "weapons" );
static const itype_id itype_bullet_crossbow( "bullet_crossbow" );
static const skill_id skill_archery( "archery" );

static int vert_reach_range( int horizontal_range )
{
    // Some future proofing. If you're debugging this fatal I hope you're the one that changed it!
    const int vertical_tile_math = trig_dist( tripoint::zero, tripoint::above );
    if( vertical_tile_math > 1 ) {
        cata_fatal( "function expects vertical range of one due to hardcoded modifier" );
    }

    // Future vertical distance.
    const int that_hardcoded_modifier = 4;
    // Purposeful integer math, remainder is discarded. e.g. 3 / 4 = 0, not 0.75. Only integers are kept.
    const int vert_res = horizontal_range / that_hardcoded_modifier;
    return vert_res;
}

std::pair<int, int> ccb::domains::items::reach_range( const item &item_self,  const Character &guy )
{
    int res = 1;
    int reach_attack_add = item_self.has_flag( flag_REACH_ATTACK ) ? item_self.has_flag(
                               flag_REACH3 ) ? 2 : 1 : 0;

    res += reach_attack_add;

    if( !item_self.is_gun() ) {
        res = std::max( 1, static_cast<int>( guy.calculate_by_enchantment( res,
                                             enchant_vals::mod::MELEE_RANGE_MODIFIER ) ) );
    }

    // for guns consider any attached gunmods
    if( item_self.is_gun() && !item_self.is_gunmod() ) {
        for( const std::pair<const gun_mode_id, gun_mode> &m : ccb::domains::items::gun_all_modes(
                 item_self ) ) {
            if( !( guy.world() != nullptr &&
                   guy.world()->controls() != nullptr ? guy.world()->controls()->controlled(
                       guy ) : guy.has_native_player_control() ) && m.second.flags.count( "NPC_AVOID" ) ) {
                continue;
            }
            if( m.second.melee() ) {
                res = std::max( {
                    res, 1,
                    static_cast<int>( guy.calculate_by_enchantment( m.second.qty + reach_attack_add,
                                      enchant_vals::mod::MELEE_RANGE_MODIFIER ) )
                } );
            }
        }
    }

    const int vert_res = vert_reach_range( res );

    return std::pair<int, int>( res, vert_res );
}

std::pair<int, int> ccb::domains::items::current_reach_range( const item &item_self,
        const Character &guy )
{
    int res = 1;

    if( item_self.has_flag( flag_REACH_ATTACK ) ) {
        res = item_self.has_flag( flag_REACH3 ) ? 3 : 2;
    } else if( item_self.is_gun() && !item_self.is_gunmod() &&
               ccb::domains::items::gun_current_mode( item_self ).melee() ) {
        res = ccb::domains::items::gun_range( *( ccb::domains::items::gun_current_mode(
                item_self ).target ) );
    }

    if( !item_self.is_gun() || ( item_self.is_gun() && !item_self.is_gunmod() &&
                                 ccb::domains::items::gun_current_mode( item_self ).melee() ) ) {
        res = std::max( 1, static_cast<int>( guy.calculate_by_enchantment( res,
                                             enchant_vals::mod::MELEE_RANGE_MODIFIER ) ) );
    }

    if( item_self.is_gun() && !item_self.is_gunmod() ) {
        gun_mode gun = ccb::domains::items::gun_current_mode( item_self );
        if( !( !( guy.world() != nullptr &&
                  guy.world()->controls() != nullptr ? guy.world()->controls()->controlled(
                      guy ) : guy.has_native_player_control() ) && gun.flags.count( "NPC_AVOID" ) ) && gun.melee() ) {
            res = std::max( res, gun.qty );
        }
    }

    const int vert_res = vert_reach_range( res );

    return std::pair<int, int>( res, vert_res );
}

bool ccb::domains::items::has_technique( const item &item_self,  const matec_id &tech )
{
    return item_self.type->techniques.count( tech ) > 0 ||
           item_self.tags_state().techniques.count( tech ) > 0;
}

void ccb::domains::items::add_technique( item &item_self,  const matec_id &tech )
{
    item_self.tags_state().techniques.insert( tech );
}

bool ccb::domains::items::remove_technique( item &item_self,  const matec_id &tech )
{
    return item_self.tags_state().techniques.erase( tech ) > 0;
}

std::vector<item *> ccb::domains::items::toolmods( item &item_self )
{
    std::vector<item *> res;
    if( item_self.is_tool() ) {
        for( item *e : item_self.get_contents().all_items_top( pocket_type::MOD ) ) {
            if( ccb::domains::items::is_toolmod( *( e ) ) ) {
                res.push_back( e );
            }
        }
    }
    return res;
}

std::vector<const item *> ccb::domains::items::toolmods( const item &item_self )
{
    std::vector<const item *> res;
    if( item_self.is_tool() ) {
        for( const item *e : item_self.get_contents().all_items_top( pocket_type::MOD ) ) {
            if( ccb::domains::items::is_toolmod( *( e ) ) ) {
                res.push_back( e );
            }
        }
    }
    return res;
}

std::set<matec_id> ccb::domains::items::get_techniques( const item &item_self )
{
    std::set<matec_id> result = item_self.type->techniques;
    result.insert( item_self.tags_state().techniques.begin(), item_self.tags_state().techniques.end() );
    return result;
}

bool ccb::domains::items::is_maybe_melee_weapon( const item &item_self )
{
    item_category_id my_cat_id = ccb::domains::items::get_category_shallow( item_self ).id;
    return my_cat_id == item_category_weapons || my_cat_id == item_category_spare_parts ||
           my_cat_id == item_category_tools;
}

bool ccb::domains::items::has_edged_damage( const item &item_self )
{
    for( const damage_type &dt : damage_type::get_all() ) {
        if( dt.edged && item_self.is_melee( dt.id ) ) {
            return true;
        }
    }
    return false;
}

bool item::is_gun() const
{
    return !!type->gun;
}

bool ccb::domains::items::is_firearm( const item &item_self )
{
    return item_self.is_gun() && !item_self.has_flag( flag_PRIMITIVE_RANGED_WEAPON );
}

int ccb::domains::items::get_reload_time( const item &item_self )
{
    if( !item_self.is_gun() && !item_self.is_magazine() ) {
        return 0;
    }
    int reload_time = 0;
    if( item_self.is_gun() ) {
        reload_time = item_self.type->gun->reload_time;
    } else if( item_self.type->magazine ) {
        reload_time = item_self.type->magazine->reload_time;
    } else {
        reload_time = INVENTORY_HANDLING_PENALTY;
    }
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        reload_time = static_cast<int>( reload_time * ( 100 + mod->type->gunmod->reload_modifier ) / 100 );
    }

    return reload_time;
}

bool ccb::domains::items::is_silent( const item &item_self )
{
    return ccb::domains::items::gun_noise( item_self ).volume < 5;
}

bool item::is_gunmod() const
{
    return !!type->gunmod;
}

bool item::is_magazine() const
{
    return !!type->magazine || contents.has_pocket_type( pocket_type::MAGAZINE );
}

bool ccb::domains::items::is_battery( const item &item_self )
{
    return item_self.is_magazine() && ccb::domains::items::ammo_capacity( item_self,  ammo_battery );
}

bool ccb::domains::items::is_vehicle_battery( const item &item_self )
{
    return !!item_self.type->battery;
}

bool ccb::domains::items::is_ammo_belt( const item &item_self )
{
    return item_self.is_magazine() && item_self.has_flag( flag_MAG_BELT );
}

bool item::is_ammo() const
{
    return !!type->ammo;
}

bool ccb::domains::items::is_medical_tool( const item &item_self )
{
    return item_self.type->get_use( "heal" ) != nullptr;
}

bool ccb::domains::items::is_ammo_container( const item &item_self )
{
    return item_self.get_contents().has_any_with(
    []( const item & it ) {
        return it.is_ammo();
    }, pocket_type::CONTAINER );
}

bool item::is_melee() const
{
    for( const damage_type &dt : damage_type::get_all() ) {
        if( is_melee( dt.id ) ) {
            return true;
        }
    }
    return false;
}

bool item::is_melee( const damage_type_id &dt ) const
{
    return ccb::domains::items::damage_melee( *this,  dt ) > MELEE_STAT;
}

bool ccb::domains::items::is_fuel( const item &item_self )
{
    // A fuel is made of only one material
    if( item_self.type->materials.size() != 1 ) {
        return false;
    }
    // and this material has to produce energy
    if( ccb::domains::items::get_base_material( item_self ).get_fuel_data().energy <= 0_J ) {
        return false;
    }
    // and it needs to be have consumable charges
    return item_self.count_by_charges();
}

bool ccb::domains::items::is_toolmod( const item &item_self )
{
    return !item_self.is_gunmod() && item_self.type->mod;
}

units::energy ccb::domains::items::fuel_energy( const item &item_self )
{
    // The odd units and division are to avoid integer rounding errors.
    return ccb::domains::items::get_base_material( item_self ).get_fuel_data().energy *
           units::to_milliliter( ccb::domains::items::base_volume( item_self ) ) / 1000;
}

std::string ccb::domains::items::fuel_pump_terrain( const item &item_self )
{
    return ccb::domains::items::get_base_material( item_self ).get_fuel_data().pump_terrain;
}

bool ccb::domains::items::is_magazine_full( const item &item_self )
{
    return item_self.get_contents().is_magazine_full();
}

bool ccb::domains::items::allows_speedloader( const item &item_self,
        const itype_id &speedloader_id )
{
    return item_self.get_contents().allows_speedloader( speedloader_id );
}

static bool mag_accepts_ammo_type( const itype_id &mag_id, const ammotype &loaded_at )
{
    if( !mag_id->magazine ) {
        return false;
    }
    for( const pocket_data &mp : mag_id->pockets ) {
        if( mp.type == pocket_type::MAGAZINE && mp.ammo_restriction.count( loaded_at ) ) {
            return true;
        }
    }
    return false;
}

static bool any_well_accepts_ammo_type( const item &item_self, const ammotype &loaded_at )
{
    for( const item_pocket *p : item_self.get_contents().get_all_reloadable_pockets() ) {
        if( !p->is_type( pocket_type::MAGAZINE_WELL ) ) {
            continue;
        }
        for( const itype_id &mag_id : p->item_type_restrictions() ) {
            if( mag_accepts_ammo_type( mag_id, loaded_at ) ) {
                return true;
            }
        }
    }
    return false;
}

static bool can_reload_chamber_now( const item &item_self, const item &ammo, bool now )
{
    if( !item_self.is_gun() || !ccb::domains::items::supports_chamber( item_self ) ) {
        return false;
    }
    const int ch_space = ccb::domains::items::chamber_reload_space( item_self );
    if( now && ch_space <= 0 ) {
        return false;
    }
    if( ammo.is_ammo() && item_self.ammo_types().count( ammo.ammo_type() ) != 0 ) {
        return !now || ch_space > 0;
    }
    const bool is_speedloader = ammo.has_flag( flag_SPEEDLOADER );
    const bool is_clip = ammo.has_flag( flag_SPEEDLOADER_CLIP );
    if( ( !is_speedloader && !is_clip ) || ammo.ammo_remaining() <= 0 ||
        !ccb::domains::items::allows_speedloader( item_self, ammo.typeId() ) ) {
        return false;
    }
    const item &clip_ammo = ccb::domains::items::loaded_ammo( ammo );
    if( clip_ammo.is_null() || item_self.ammo_types().count( clip_ammo.ammo_type() ) == 0 ) {
        return false;
    }
    if( !now ) {
        return true;
    }
    const int pocket_free = ccb::domains::items::remaining_ammo_capacity( item_self );
    const int allowed_ch = ccb::domains::items::chamber_topoff_allowance( item_self, pocket_free );
    const int total_free = pocket_free + allowed_ch;
    return is_clip ? ( total_free > 0 ) : ( total_free >= ammo.ammo_remaining() );
}

bool ccb::domains::items::can_reload_with( const item &item_self,  const item &ammo, bool now )
{
    if( item_self.has_flag( flag_NO_RELOAD ) && !item_self.has_flag( flag_VEHICLE ) ) {
        return false; // turrets ignore NO_RELOAD flag
    }

    if( now && ammo.is_magazine() && !ammo.empty() ) {
        const ammotype loaded_at = ammo.get_contents().first_ammo().ammo_type();
        const bool tool_match = item_self.is_tool() && item_self.type->tool->ammo_id.count( loaded_at );
        const bool gun_match = !item_self.is_tool() && item_self.ammo_types().count( loaded_at );
        // Sibling MAGAZINE_WELLs may take auxiliary ammotypes outside the
        // host's declared `ammo` field.
        if( !tool_match && !gun_match && !any_well_accepts_ammo_type( item_self, loaded_at ) ) {
            return false;
        }
    }

    if( can_reload_chamber_now( item_self, ammo, now ) ) {
        return true;
    }

    // Check if the item is in general compatible with any reloadable pocket.
    return item_self.get_contents().can_reload_with( ammo, now );
}

bool item::is_tool() const
{
    return !!type->tool;
}

skill_id ccb::domains::items::gun_skill( const item &item_self )
{
    if( !item_self.is_gun() ) {
        return skill_id::NULL_ID();
    }
    return item_self.type->gun->skill_used;
}

gun_type_type ccb::domains::items::gun_type( const item &item_self )
{
    static skill_id skill_archery( "archery" );

    if( !item_self.is_gun() ) {
        return gun_type_type( std::string() );
    }
    // TODO: move to JSON and remove extraction of this from "GUN" (via skill id)
    //and from "GUNMOD" (via "mod_targets") in lang/extract_json_strings.py
    if( ccb::domains::items::gun_skill( item_self ) == skill_archery ) {
        if( item_self.ammo_types().count( ammo_bolt ) || item_self.typeId() == itype_bullet_crossbow ) {
            return gun_type_type( translate_marker_context( "gun_type_type", "crossbow" ) );
        } else {
            return gun_type_type( translate_marker_context( "gun_type_type", "bow" ) );
        }
    }
    return gun_type_type( ccb::domains::items::gun_skill( item_self ).str() );
}

skill_id ccb::domains::items::melee_skill( const item &item_self )
{
    if( !item_self.is_melee() ) {
        return skill_id::NULL_ID();
    }

    int hi = 0;
    skill_id res = skill_id::NULL_ID();

    for( const damage_type &dt : damage_type::get_all() ) {
        const int val = ccb::domains::items::damage_melee( item_self,  dt.id );
        if( val > hi && !dt.skill.is_null() ) {
            hi = val;
            res = dt.skill;
        }
    }

    return res;
}

int ccb::domains::items::min_cycle_recoil( const item &item_self )
{
    if( !item_self.is_gun() ) {
        return 0;
    }
    int to_cycle = item_self.type->gun->min_cycle_recoil;
    // This should only be used for one mod or it'll mess things up
    // TODO: maybe generalize this so you can have mods for hot loads or whatever
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        // this value defaults to -1
        if( mod->type->gunmod->overwrite_min_cycle_recoil > 0 ) {
            to_cycle = mod->type->gunmod->overwrite_min_cycle_recoil;
        }
    }
    return to_cycle;
}

int ccb::domains::items::gun_dispersion( const item &item_self,
        const ccb::sim::WorldRuntime *world, bool with_ammo, bool with_scaling )
{
    if( !item_self.is_gun() ) {
        return 0;
    }
    int dispersion_sum = item_self.type->gun->dispersion;
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        dispersion_sum += mod->type->gunmod->dispersion;
    }
    int dispPerDamage = options_manager::get_option<int>( ( world != nullptr ? world->options() :
                        nullptr ),  "DISPERSION_PER_GUN_DAMAGE" );
    dispersion_sum += item_self.damage_level() * dispPerDamage;
    dispersion_sum = std::max( dispersion_sum, 0 );
    if( with_ammo && ccb::domains::items::has_ammo( item_self ) ) {
        dispersion_sum += ccb::domains::items::ammo_data( item_self )->ammo->dispersion_considering_length(
                              ccb::domains::items::barrel_length( item_self ) );
    }
    if( !with_scaling ) {
        return dispersion_sum;
    }

    // Dividing dispersion by 15 temporarily as a gross adjustment,
    // will bake that adjustment into individual gun definitions in the future.
    // Absolute minimum gun dispersion is 1.
    double divider = options_manager::get_option<float>( ( world != nullptr ? world->options() :
                     nullptr ),  "GUN_DISPERSION_DIVIDER" );
    dispersion_sum = std::max( static_cast<int>( std::round( dispersion_sum / divider ) ), 1 );

    return dispersion_sum;
}

std::pair<int, int> ccb::domains::items::sight_dispersion( const item &item_self,
        const Character &character )
{
    if( !item_self.is_gun() ) {
        return std::make_pair( 0, 0 );
    }
    int act_disp = item_self.has_flag( flag_DISABLE_SIGHTS ) ? 300 :
                   item_self.type->gun->sight_dispersion;
    int eff_disp = ccb::domains::character::effective_dispersion( character,  act_disp );

    for( const item *e : ccb::domains::items::gunmods( item_self ) ) {
        const islot_gunmod &mod = *e->type->gunmod;
        int e_act_disp = mod.sight_dispersion;
        if( mod.sight_dispersion < 0 || mod.field_of_view <= 0 ) {
            continue;
        }
        int e_eff_disp = ccb::domains::character::effective_dispersion( character,  e_act_disp,
                         e->has_flag( flag_ZOOM ) );
        if( eff_disp > e_eff_disp ) {
            eff_disp = e_eff_disp;
            act_disp = e_act_disp;

        }
    }
    return std::make_pair( act_disp, eff_disp );
}

damage_instance ccb::domains::items::gun_damage( const item &item_self,  bool with_ammo, bool shot )
{
    if( !item_self.is_gun() ) {
        return damage_instance();
    }

    units::length bl = ccb::domains::items::barrel_length( item_self );
    damage_instance ret = item_self.type->gun->damage.di_considering_length( bl );

    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        ret.add( mod->type->gunmod->damage.di_considering_length( bl ) );
    }

    if( with_ammo && ccb::domains::items::has_ammo( item_self ) ) {
        if( shot ) {
            ret.add( ccb::domains::items::ammo_data( item_self )->ammo->shot_damage.di_considering_length(
                         bl ) );
        } else {
            ret.add( ccb::domains::items::ammo_data( item_self )->ammo->damage.di_considering_length( bl ) );
        }
    }

    if( item_self.damage() > 0 ) {
        // TODO: This isn't a good solution for multi-damage guns/ammos
        for( damage_unit &du : ret ) {
            if( du.amount <= 1.0 ) {
                continue;
            }
            du.amount = std::max<float>( 1.0f, ccb::domains::items::damage_adjusted_gun_damage( item_self,
                                         du.amount ) );
        }
    }

    return ret;
}

damage_instance ccb::domains::items::gun_damage( const item &item_self,  itype_id ammo )
{
    if( !item_self.is_gun() ) {
        return damage_instance();
    }

    units::length bl = ccb::domains::items::barrel_length( item_self );
    damage_instance ret = item_self.type->gun->damage.di_considering_length( bl );

    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        ret.add( mod->type->gunmod->damage.di_considering_length( bl ) );
    }

    ret.add( ammo->ammo->damage.di_considering_length( bl ) );

    if( item_self.damage() > 0 ) {
        // TODO: This isn't a good solution for multi-damage guns/ammos
        for( damage_unit &du : ret ) {
            if( du.amount <= 1.0 ) {
                continue;
            }
            du.amount = std::max<float>( 1.0f, ccb::domains::items::damage_adjusted_gun_damage( item_self,
                                         du.amount ) );
        }
    }

    return ret;
}
units::mass ccb::domains::items::gun_base_weight( const item &item_self )
{
    units::mass base_weight = item_self.type->weight;
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        if( !mod->type->mod->ammo_modifier.empty() ) {
            base_weight += mod->type->integral_weight;
        }
    }
    return base_weight;

}
int ccb::domains::items::gun_recoil( const item &item_self,  const Character &p, bool bipod,
                                     bool ideal_strength )
{
    if( !item_self.is_gun() || ( ccb::domains::items::ammo_required( item_self ) &&
                                 !item_self.ammo_remaining( ) ) ) {
        return 0;
    }

    ///\ARM_STR improves the handling of heavier weapons
    // we consider only base weight to avoid exploits
    // now we need to add weight of receiver
    double wt = ideal_strength ? ccb::domains::items::gun_base_weight( item_self ) / 333.0_gram :
                std::min( ccb::domains::items::gun_base_weight( item_self ),
                          ccb::domains::character::get_arm_str( p ) * 333_gram ) / 333.0_gram;

    double handling = item_self.type->gun->handling;
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        if( bipod || !mod->has_flag( flag_BIPOD ) ) {
            handling += mod->type->gunmod->handling;
        }
    }

    // rescale from JSON units which are intentionally specified as integral values
    handling /= 10;

    // algorithm is biased so heavier weapons benefit more from improved handling
    handling = std::pow( wt, 0.8 ) * std::pow( handling, 1.2 );

    int qty = item_self.type->gun->recoil;
    if( ccb::domains::items::has_ammo( item_self ) ) {
        qty += ccb::domains::items::ammo_data( item_self )->ammo->recoil;
    }

    // handling could be either a bonus or penalty dependent upon installed mods
    if( handling > 1.0 ) {
        return qty / handling;
    } else {
        return qty * ( 1.0 + std::abs( handling ) );
    }
}

float ccb::domains::items::gun_shot_spread_multiplier( const item &item_self )
{
    if( !item_self.is_gun() ) {
        return 0;
    }
    float ret = 1.0f;
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        ret += mod->type->gunmod->shot_spread_multiplier_modifier;
    }
    return std::max( ret, 0.0f );
}

int ccb::domains::items::gun_range( const item &item_self,  bool with_ammo )
{
    if( !item_self.is_gun() ) {
        return 0;
    }
    int ret = item_self.type->gun->range;
    float range_multiplier = 1.0;
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        ret += mod->type->gunmod->range;
        range_multiplier *= mod->type->gunmod->range_multiplier;
    }
    if( with_ammo && ccb::domains::items::has_ammo( item_self ) ) {
        const itype *ammo_info = ccb::domains::items::ammo_data( item_self );
        ret += ammo_info->ammo->range;
        range_multiplier *= ammo_info->ammo->range_multiplier;
    }
    ret *= range_multiplier;
    return std::min( std::max( 0, ret ), RANGE_HARD_CAP );
}

int ccb::domains::items::gun_range( const item &item_self,  const Character *p )
{
    int ret = ccb::domains::items::gun_range( item_self,  true );
    if( p == nullptr ) {
        return ret;
    }
    if( !ccb::domains::character::meets_requirements( *p,  item_self ) ) {
        return 0;
    }

    // Reduce bow range until player has twice minimum required strength
    if( item_self.has_flag( flag_STR_DRAW ) ) {
        ret += std::max( 0.0, ( p->get_str() - ccb::domains::items::get_min_str( item_self, *p ) ) * 0.5 );
    }

    ret = p->enchantment_cache->modify_value( enchant_vals::mod::RANGE, ret );

    return std::max( 0, ret );
}
