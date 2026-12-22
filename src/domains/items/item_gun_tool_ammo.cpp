#include <algorithm>
#include <array>
#include <initializer_list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/items/gun_mode.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

static const damage_type_id damage_bash( "bash" );
static const fault_id fault_overheat_safety( "fault_overheat_safety" );
static const itype_id itype_barrel_small( "barrel_small" );
static const matec_id RAPID( "RAPID" );
static const mtype_id mon_zombie_smoker( "mon_zombie_smoker" );
static const mtype_id mon_zombie_soldier_no_weakpoints( "mon_zombie_soldier_no_weakpoints" );
static const mtype_id mon_zombie_survivor_no_weakpoints( "mon_zombie_survivor_no_weakpoints" );
static const mtype_id pseudo_debug_mon( "pseudo_debug_mon" );

namespace
{
itype_id select_best_fitting_magazine(
    const item &weapon, const std::set<itype_id> &mags, const ammotype &ammo_type,
    const itype_id &ammo, const int qty, const ccb::sim::WorldRuntime *const world )
{
    std::vector<item> opts;
    for( const itype_id &mag_type : mags ) {
        if( mag_type->magazine->type.count( ammo_type ) ) {
            opts.emplace_back( mag_type );
        }
    }
    if( opts.empty() ) {
        const std::string magazines_str = enumerate_as_string( mags, []( const itype_id & mag ) {
            const std::string ammotype_str = enumerate_as_string( mag->magazine->type,
            []( const ammotype & a ) {
                return a.str();
            } );
            return string_format( _( "%s (taking %s)" ), mag.str(), ammotype_str );
        } );
        debugmsg( "Cannot find magazine fitting %s with any capacity for ammo %s "
                  "(ammotype %s).  Magazines considered were %s",
                  weapon.typeId().str(), ammo.str(), ammo_type.str(), magazines_str );
        return itype_id::NULL_ID();
    }
    std::sort( opts.begin(), opts.end(), [world, &ammo_type]( const item & lhs, const item & rhs ) {
        return ccb::domains::items::ammo_capacity( lhs, ammo_type, false, world ) <
               ccb::domains::items::ammo_capacity( rhs, ammo_type, false, world );
    } );
    const auto iter = std::find_if( opts.begin(), opts.end(),
    [world, &qty, &ammo_type]( const item & mag ) {
        return ccb::domains::items::ammo_capacity( mag, ammo_type, false, world ) >= qty;
    } );
    return iter != opts.end() ? iter->typeId() : opts.back().typeId();
}
} // namespace

item &null_item_reference()
{
    thread_local item instance;
    // Reset in case a caller mutated the returned dummy item.
    instance = item();
    return instance;
}

namespace
{
struct dps_comp_data {
    mtype_id mon_id;
    bool display;
    bool evaluate;
};
} // namespace

units::energy ccb::domains::items::mod_energy( item &item_self,  const units::energy &qty )
{
    if( !ccb::domains::items::is_vehicle_battery( item_self ) ) {
        debugmsg( "Tried to set energy of non-battery item" );
        return 0_J;
    }

    units::energy val = ccb::domains::items::energy_remaining( item_self,  nullptr ) + qty;
    if( val < 0_J ) {
        return val;
    } else if( val > item_self.type->battery->max_capacity ) {
        item_self.energy = item_self.type->battery->max_capacity;
    } else {
        item_self.energy = val;
    }
    return 0_J;
}

item &item::ammo_set( const itype_id &ammo, int qty )
{
    if( !ammo->ammo ) {
        if( !has_flag( flag_USES_BIONIC_POWER ) ) {
            debugmsg( "can't set ammo %s in %s as it is not an ammo", ammo.c_str(), type_name() );
        }
        return *this;
    }
    const ammotype &ammo_type = ammo->ammo->type;
    if( qty < 0 ) {
        // completely fill an integral or existing magazine
        //if( magazine_current() ) then we need capacity of the magazine instead of the item maybe?
        if( ccb::domains::items::magazine_integral( *this ) || ccb::domains::items::magazine_current( *this ) ) {
            qty = ccb::domains::items::ammo_capacity( *this, ammo_type, false, runtime_state_.world );

            // else try to add a magazine using default ammo count property if set
        } else if( !ccb::domains::items::magazine_default( *this,  true ).is_null() ) {
            item mag( ccb::domains::items::magazine_default( *this, true ),
                      calendar::turn_zero, -1, runtime_state_.world );
            if( mag.type->magazine->count > 0 ) {
                qty = mag.type->magazine->count;
            } else {
                qty = ccb::domains::items::ammo_capacity( mag, ammo_type, false, runtime_state_.world );
            }
        }
    }

    if( qty <= 0 ) {
        ccb::domains::items::ammo_unset( *this );
        return *this;
    }

    // handle reloadable tools and guns with no specific ammo type as special case
    if( ammo.is_null() && ammo_types().empty() ) {
        if( ccb::domains::items::magazine_integral( *this ) ) {
            if( is_tool() ) {
                charges = std::min( qty, ccb::domains::items::ammo_capacity( *this, ammo_type, false,
                                    runtime_state_.world ) );
            } else if( is_gun() ) {
                const item temp_ammo( ammo_default(), ccb::domains::items::birthday( *this ),
                                      std::min( qty, ccb::domains::items::ammo_capacity( *this, ammo_type, false,
                                                runtime_state_.world ) ),
                                      runtime_state_.world );
                put_in( temp_ammo, pocket_type::MAGAZINE );
            }
        }
        return *this;
    }

    // check ammo is valid for the item
    std::set<itype_id> mags = ccb::domains::items::magazine_compatible( *this );
    if( ammo_types().count( ammo_type ) == 0 && !( ccb::domains::items::magazine_current( *this ) &&
            ccb::domains::items::magazine_current( *this )->ammo_types().count( ammo_type ) ) &&
    !std::any_of( mags.begin(), mags.end(), [&ammo_type]( const itype_id & mag ) {
    return mag->magazine->type.count( ammo_type );
    } ) ) {
        debugmsg( "Tried to set invalid ammo of %s for %s", ammo.c_str(), typeId().c_str() );
        return *this;
    }

    if( is_magazine() ) {
        ccb::domains::items::ammo_unset( *this );
        const int cap = ccb::domains::items::ammo_capacity( *this, ammo_type, false,
                        runtime_state_.world );
        const int mag_qty = std::min( qty, cap );
        if( mag_qty > 0 ) {
            item set_ammo( ammo, ccb::domains::items::birthday( *this ), mag_qty,
                           runtime_state_.world );
            if( has_flag( flag_NO_UNLOAD ) ) {
                set_ammo.set_flag( flag_NO_DROP );
                set_ammo.set_flag( flag_IRREMOVABLE );
            }
            put_in( set_ammo, pocket_type::MAGAZINE );
        }
        if( is_gun() && qty > mag_qty && ccb::domains::items::supports_chamber( *this ) ) {
            ccb::domains::items::load_round_into_chamber( *this, ammo );
        }

    } else {
        if( !ccb::domains::items::magazine_current( *this ) ) {
            itype_id mag = ccb::domains::items::magazine_default( *this );
            if( !mag->magazine ) {
                debugmsg( "Tried to set ammo of %s without suitable magazine for %s",
                          ammo.c_str(), typeId().c_str() );
                return *this;
            }

            item mag_item( mag, calendar::turn_zero, -1, runtime_state_.world );
            if( ccb::domains::items::ammo_capacity( mag_item, ammo_type, false, runtime_state_.world ) < qty ) {
                mag = select_best_fitting_magazine( *this, mags, ammo_type, ammo, qty, runtime_state_.world );
                if( mag.is_null() ) {
                    return *this;
                }
            }
            put_in( item( mag, calendar::turn_zero, -1, runtime_state_.world ), pocket_type::MAGAZINE_WELL );
        }
        if( item *const mag_cur = ccb::domains::items::magazine_current( *this ) ) {
            if( is_gun() ) {
                ccb::domains::items::clear_chamber( *this );
            }
            mag_cur->ammo_set( ammo, qty );
        }
    }
    return *this;
}

item &ccb::domains::items::ammo_unset( item &item_self )
{
    if( !item_self.is_tool() && !item_self.is_gun() && !item_self.is_magazine() ) {
        // do nothing
    } else if( item_self.is_magazine() ) {
        if( ccb::domains::items::is_money( item_self ) ) { // charges are set wrong on cash cards.
            item_self.charges = 0;
        }
        item_self.get_contents().clear_magazines();
        if( item_self.is_gun() ) {
            item_self.charges = 0;
            ccb::domains::items::clear_chamber( item_self );
        }
    } else if( ccb::domains::items::magazine_integral( item_self ) ) {
        item_self.charges = 0;
        if( item_self.is_gun() ) {
            item_self.get_contents().clear_magazines();
            ccb::domains::items::clear_chamber( item_self );
        }
    } else if( ccb::domains::items::magazine_current( item_self ) ) {
        ccb::domains::items::ammo_unset( *( ccb::domains::items::magazine_current( item_self ) ) );
        if( item_self.is_gun() ) {
            ccb::domains::items::clear_chamber( item_self );
        }
    } else if( item_self.is_gun() ) {
        ccb::domains::items::clear_chamber( item_self );
    }

    return item_self;
}

/*
 * 0 based lookup table of accuracy - monster defense converted into number of hits per 10000
 * attacks
 * data painstakingly looked up at http://onlinestatbook.com/2/calculators/normal_dist.html
 */
static constexpr std::array<double, 41> hits_by_accuracy = {
    0,    1,   2,   3,   7, // -20 to -16
    13,   26,  47,   82,  139, // -15 to -11
    228,   359,  548,  808, 1151, // -10 to -6
    1587, 2119, 2743, 3446, 4207, // -5 to -1
    5000,  // 0
    5793, 6554, 7257, 7881, 8413, // 1 to 5
    8849, 9192, 9452, 9641, 9772, // 6 to 10
    9861, 9918, 9953, 9974, 9987, // 11 to 15
    9993, 9997, 9998, 9999, 10000 // 16 to 20
};

double ccb::domains::items::effective_dps( const item &item_self,  const Character &guy, Creature &mon )
{
    const float mon_dodge = mon.get_dodge();
    float base_hit = guy.get_dex() / 4.0f + ccb::domains::character::get_hit_weapon( guy,  item_self );
    base_hit *= std::max( 0.25f, 1.0f - ccb::domains::character::avg_encumb_of_limb_type( guy,  bp_type::torso ) /
                          100.0f );
    float mon_defense = mon_dodge + mon.size_melee_penalty() / 5.0f;
    constexpr double hit_trials = 10000.0;
    const int rng_mean = std::max( std::min( static_cast<int>( base_hit - mon_defense ), 20 ),
                                   -20 ) + 20;
    double num_all_hits = hits_by_accuracy[ rng_mean ];
    /* critical hits have two chances to occur: triple critical hits happen much less frequently,
     * and double critical hits can only occur if a hit roll is more than 1.5 * monster dodge.
     * Not the hit roll used to determine the attack, another one.
     * the way the math works, some percentage of the total hits are eligible to be double
     * critical hits, and the rest are eligible to be triple critical hits, but in each case,
     * only some small percent of them actually become critical hits.
     */
    const int rng_high_mean = std::max( std::min( static_cast<int>( base_hit - 1.5 * mon_dodge ),
        20 ), -20 ) + 20;
    double num_high_hits = hits_by_accuracy[ rng_high_mean ] * num_all_hits / hit_trials;
    double double_crit_chance = ccb::domains::character::crit_chance( guy,  4, 0, item_self );
    double crit_chance = ccb::domains::character::crit_chance( guy,  0, 0, item_self );
    double num_low_hits = std::max( 0.0, num_all_hits - num_high_hits );

    double moves_per_attack = guy.attack_speed( item_self );
    // attacks that miss do no damage but take time
    double total_moves = ( hit_trials - num_all_hits ) * moves_per_attack;
    double total_damage = 0.0;
    double num_crits = std::min( num_low_hits * crit_chance + num_high_hits * double_crit_chance,
                                 num_all_hits );
    // critical hits are counted separately
    double num_hits = num_all_hits - num_crits;
    // sum average damage past armor and return the number of moves required to achieve
    // that damage
    const auto calc_effective_damage = [ &, moves_per_attack]( const double num_strikes,
    const bool crit, const Character & guy, Creature & mon ) {
        bodypart_id bp = bodypart_id( "torso" );
        Creature *temp_mon = &mon;
        double subtotal_damage = 0;
        damage_instance base_damage;
        ccb::domains::character::roll_all_damage( guy,  crit, base_damage, true, item_self, attack_vector_id::NULL_ID(),
                             sub_bodypart_str_id::NULL_ID(), &mon, bp );
        damage_instance dealt_damage = base_damage;
        dealt_damage = guy.modify_damage_dealt_with_enchantments( dealt_damage );
        // TODO: Modify DPS calculation to consider weakpoints.
        resistances r = resistances( *static_cast<monster *>( temp_mon ) );
        for( damage_unit &dmg_unit : dealt_damage.damage_units ) {
            dmg_unit.amount -= std::min( r.get_effective_resist( dmg_unit ), dmg_unit.amount );
        }

        dealt_damage_instance dealt_dams;
        for( const damage_unit &dmg_unit : dealt_damage.damage_units ) {
            int cur_damage = 0;
            int total_pain = 0;
            temp_mon->deal_damage_handle_type( effect_source::empty(), dmg_unit, bp,
                                               cur_damage, total_pain );
            if( cur_damage > 0 ) {
                dealt_dams.dealt_dams[dmg_unit.type] += cur_damage;
            }
        }
        double damage_per_hit = dealt_dams.total_damage();
        subtotal_damage = damage_per_hit * num_strikes;
        double subtotal_moves = moves_per_attack * num_strikes;

        if( ccb::domains::items::has_technique( item_self,  RAPID ) ) {
            Creature *temp_rs_mon = &mon;
            damage_instance rs_base_damage;
            ccb::domains::character::roll_all_damage( guy,  crit, rs_base_damage, true, item_self, attack_vector_id::NULL_ID(),
                                 sub_bodypart_str_id::NULL_ID(), &mon, bp );
            damage_instance dealt_rs_damage = rs_base_damage;
            for( damage_unit &dmg_unit : dealt_rs_damage.damage_units ) {
                dmg_unit.damage_multiplier *= 0.66;
            }
            // TODO: Modify DPS calculation to consider weakpoints.
            resistances rs_r = resistances( *static_cast<monster *>( temp_rs_mon ) );
            for( damage_unit &dmg_unit : dealt_rs_damage.damage_units ) {
                dmg_unit.amount -= std::min( rs_r.get_effective_resist( dmg_unit ), dmg_unit.amount );
            }
            dealt_damage_instance rs_dealt_dams;
            for( const damage_unit &dmg_unit : dealt_rs_damage.damage_units ) {
                int cur_damage = 0;
                int total_pain = 0;
                temp_rs_mon->deal_damage_handle_type( effect_source::empty(), dmg_unit, bp,
                                                      cur_damage, total_pain );
                if( cur_damage > 0 ) {
                    rs_dealt_dams.dealt_dams[dmg_unit.type] += cur_damage;
                }
            }
            double rs_damage_per_hit = rs_dealt_dams.total_damage();
            subtotal_moves *= 0.5;
            subtotal_damage *= 0.5;
            subtotal_moves += moves_per_attack * num_strikes * 0.33;
            subtotal_damage += rs_damage_per_hit * num_strikes * 0.5;
        }
        return std::make_pair( subtotal_moves, subtotal_damage );
    };
    std::pair<double, double> crit_summary = calc_effective_damage( num_crits, true, guy, mon );
    total_moves += crit_summary.first;
    total_damage += crit_summary.second;
    std::pair<double, double> summary = calc_effective_damage( num_hits, false, guy, mon );
    total_moves += summary.first;
    total_damage += summary.second;
    return total_damage * to_moves<double>( 1_seconds ) / total_moves;
}

static const std::vector<std::pair<translation, dps_comp_data>> dps_comp_monsters = {
    { to_translation( "Best" ), { pseudo_debug_mon, true, false } },
    { to_translation( "Vs. Agile" ), { mon_zombie_smoker, true, true } },
    { to_translation( "Vs. Armored" ), { mon_zombie_soldier_no_weakpoints, true, true } },
    { to_translation( "Vs. Mixed" ), { mon_zombie_survivor_no_weakpoints, false, true } },
};

std::map<std::string, double> ccb::domains::items::dps( const item &item_self,  const bool for_display, const bool for_calc,
        const Character &guy )
{
    std::map<std::string, double> results;
    for( const std::pair<translation, dps_comp_data> &comp_mon : dps_comp_monsters ) {
        if( ( comp_mon.second.display != for_display ) &&
            ( comp_mon.second.evaluate != for_calc ) ) {
            continue;
        }
        monster test_mon = monster( comp_mon.second.mon_id );
        test_mon.bind_world( guy.world() );
        results[ comp_mon.first.translated() ] = ccb::domains::items::effective_dps( item_self,  guy, test_mon );
    }
    return results;
}

double ccb::domains::items::average_dps( const item &item_self,  const Character &guy )
{
    double dmg_count = 0.0;
    const std::map<std::string, double> &dps_data = ccb::domains::items::dps( item_self,  false, true, guy );
    for( const std::pair<const std::string, double> &dps_entry : dps_data ) {
        dmg_count += dps_entry.second;
    }
    return dmg_count / dps_data.size();
}

std::map<gunmod_location, int> ccb::domains::items::get_mod_locations( const item &item_self )
{
    std::map<gunmod_location, int> mod_locations = item_self.type->gun->valid_mod_locations;

    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        if( !mod->type->gunmod->add_mod.empty() ) {
            std::map<gunmod_location, int> add_locations = mod->type->gunmod->add_mod;

            for( const std::pair<const gunmod_location, int> &add_location : add_locations ) {
                mod_locations[add_location.first] += add_location.second;
            }
        }
    }

    // A support and a foregrip can share the lower mounting surface without
    // allowing two foregrips or two underbarrel weapons.  Explicit capacities
    // take precedence, including a zero capacity that disables the support.
    const gunmod_location bipod( "bipod" );
    if( mod_locations.count( bipod ) == 0 ) {
        for( const char *mount : {
                 "underbarrel", "underbarrel mount"
             } ) {
            const auto found = mod_locations.find( gunmod_location( mount ) );
            if( found != mod_locations.end() && found->second > 0 ) {
                mod_locations.emplace( bipod, 1 );
                break;
            }
        }
    }

    return mod_locations;
}

int ccb::domains::items::get_free_mod_locations( const item &item_self,  const gunmod_location &location )
{
    if( !item_self.is_gun() ) {
        return 0;
    }

    std::map<gunmod_location, int> mod_locations = ccb::domains::items::get_mod_locations( item_self );

    const auto loc = mod_locations.find( location );
    if( loc == mod_locations.end() ) {
        return 0;
    }
    int result = loc->second;
    for( const item *elem : item_self.get_contents().all_items_top( pocket_type::MOD ) ) {
        const cata::value_ptr<islot_gunmod> &mod = elem->type->gunmod;
        if( mod && mod->location == location ) {
            result--;
        }
    }
    return result;
}

int ccb::domains::items::on_wield_cost( const item &item_self,  const Character &you )
{
    int mv = 0;
    // weapons with bayonet/bipod or other generic "unhandiness"
    if( item_self.has_flag( flag_SLOW_WIELD ) && !item_self.is_gunmod() ) {
        float d = 32.0f; // arbitrary linear scaling factor
        if( item_self.is_gun() ) {
            d /= std::max( you.get_skill_level( ccb::domains::items::gun_skill( item_self ) ), 1.0f );
        } else if( item_self.is_melee() ) {
            d /= std::max( you.get_skill_level( ccb::domains::items::melee_skill( item_self ) ), 1.0f );
        }

        int penalty = item_self.get_var( "volume", item_self.volume() / 250_ml ) * d;
        // arbitrary no more than 7 second of penalty
        mv += std::min( penalty, 700 );
    }

    // firearms with a folding stock or tool/melee without collapse/retract iuse
    if( item_self.has_flag( flag_NEEDS_UNFOLD ) && !item_self.is_gunmod() ) {
        int penalty = 50; // 200-300 for guns, 50-150 for melee, 50 as fallback
        if( item_self.is_gun() ) {
            penalty = std::max( 0, 300 - static_cast<int>( you.get_skill_level( ccb::domains::items::gun_skill( item_self ) ) * 10 ) );
        } else if( item_self.is_melee() ) {
            penalty = std::max( 0, 150 - static_cast<int>( you.get_skill_level( ccb::domains::items::melee_skill( item_self ) ) * 10 ) );
        }

        mv += penalty;
    }
    return mv;
}

void ccb::domains::items::on_wield( item &item_self,  Character &you, bool combat )
{
    int wield_cost = ccb::domains::items::on_wield_cost( item_self,  you );
    you.mod_moves( -wield_cost );

    std::string msg;

    msg = _( "You wield your %s." );

    // if game is loaded - don't want ownership assigned during char creation
    if( you.world() != nullptr && you.world()->primary_avatar() != nullptr &&
        you.world()->player().getID().is_valid() ) {
        ccb::domains::items::handle_pickup_ownership( item_self,  you );
    }
    you.add_msg_if_player( m_neutral, msg, item_self.tname() );

    if( combat && !you.progression().martial_arts_data->selected_is_none() ) {
        you.progression().martial_arts_data->martialart_use_message( you );
    }

    // Update encumbrance and discomfort in case we were wearing it
    ccb::domains::character::flag_encumbrance( you );
    ccb::domains::character::calc_discomfort( you );
    ccb::domains::character::on_item_acquire( you,  item_self );
}

std::string ccb::domains::items::dirt_symbol( const item &item_self )
{
    // these symbols are unicode square characters of different heights, representing a rough
    // estimation of fouling in a gun. This appears instead of "faulty" since most guns will
    // have some level of fouling in them, and usually it is not a big deal.
    switch( static_cast<int>( item_self.get_var( "dirt", 0 ) / 2000 ) ) {
        // *INDENT-OFF*
        case 1:  return "<color_white>\u2581</color>";
        case 2:  return "<color_light_gray>\u2583</color>";
        case 3:  return "<color_light_gray>\u2585</color>";
        case 4:  return "<color_dark_gray>\u2587</color>";
        case 5:  return "<color_brown>\u2588</color>";
        default: return "";
        // *INDENT-ON*
    }
}

std::string ccb::domains::items::overheat_symbol( const item &item_self )
{

    if( !item_self.is_gun() || item_self.type->gun->overheat_threshold <= 0.0 ) {
        return "";
    }
    double modifier = 0;
    float multiplier = 1.0f;
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        modifier += mod->type->gunmod->overheat_threshold_modifier;
        multiplier *= mod->type->gunmod->overheat_threshold_multiplier;
    }
    if( ccb::domains::items::has_fault( item_self,  fault_overheat_safety ) ) {
        return string_format( _( "<color_light_green>\u2588VNT </color>" ) );
    }
    switch( std::min( 5, static_cast<int>( item_self.get_var( "gun_heat",
            0 ) / std::max( item_self.type->gun->overheat_threshold * multiplier + modifier, 5.0 ) * 5.0 ) ) ) {
        case 1:
            return "";
        case 2:
            return string_format( _( "<color_yellow>\u2583HEAT </color>" ) );
        case 3:
            return string_format( _( "<color_light_red>\u2585HEAT </color>" ) );
        case 4:
            return string_format( _( "<color_red>\u2587HEAT! </color>" ) ); // NOLINT(cata-text-style)
        case 5:
            return string_format( _( "<color_pink>\u2588HEAT!! </color>" ) ); // NOLINT(cata-text-style)
        default:
            return "";
    }
}

units::length ccb::domains::items::sawn_off_reduction( const item &item_self )
{
    int barrel_percentage = item_self.type->gun->barrel_volume / ( item_self.type->volume / 100 );
    return item_self.type->longest_side * barrel_percentage / 100;
}

units::length ccb::domains::items::barrel_length( const item &item_self )
{
    if( item_self.is_gun() ) {
        units::length l = item_self.type->gun->barrel_length;
        for( const item *mod : ccb::domains::items::mods( item_self ) ) {
            // if a gun has a barrel length specifying mod then use that length for sure
            if( !mod->is_gun() && mod->type->gunmod->barrel_length > 0_mm ) {
                l = mod->type->gunmod->barrel_length;
                // if we find an explicit barrel mod then use that and quit the loop
                break;
            }
        }
        // if we've sawn off the barrel reduce the damage
        if( ccb::domains::items::gunmod_find( item_self,  itype_barrel_small ) ) {
            l = l - ccb::domains::items::sawn_off_reduction( item_self );
        }

        return l;
    } else {
        return 0_mm;
    }
}

int ccb::domains::items::attack_time( const item &item_self,  const Character &you )
{
    int ret = 65 + ( item_self.volume() / 62.5_ml + item_self.weight() / 60_gram ) / item_self.count();
    ret = ccb::domains::items::calculate_by_enchantment_wield( item_self,  you, ret, enchant_vals::mod::ITEM_ATTACK_SPEED,
                                          true );
    return ret;
}

int ccb::domains::items::damage_melee( const item &item_self,  const damage_type_id &dt )
{
    if( item_self.is_null() ) {
        return 0;
    }

    // effectiveness is reduced by 10% per damage level
    int res = 0;
    if( item_self.type->melee.damage_map.count( dt ) > 0 ) {
        res = item_self.type->melee.damage_map.at( dt );
    }
    res = ccb::domains::items::damage_adjusted_melee_weapon_damage( item_self,  res, dt );

    // apply type specific flags
    // FIXME: Hardcoded damage types
    if( dt == damage_bash && item_self.has_flag( flag_REDUCED_BASHING ) ) {
        res *= 0.5;
    }
    if( dt->edged && item_self.has_flag( flag_DIAMOND ) ) {
        res *= 1.3;
    }

    // consider any attached bayonets
    if( item_self.is_gun() ) {
        std::vector<int> opts = { res };
        for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
            if( mod->type->gunmod->is_bayonet ) {
                opts.push_back( ccb::domains::items::damage_melee( *(mod),  dt ) );
            }
        }
        return *std::max_element( opts.begin(), opts.end() );

    }

    return std::max( res, 0 );
}

damage_instance ccb::domains::items::base_damage_melee( const item &item_self )
{
    // TODO: Caching
    damage_instance ret;
    for( const damage_type &dt : damage_type::get_all() ) {
        int dam = ccb::domains::items::damage_melee( item_self,  dt.id );
        if( dam > 0 ) {
            ret.add_damage( dt.id, dam );
        }
    }

    return ret;
}

damage_instance ccb::domains::items::base_damage_thrown( const item &item_self )
{
    // TODO: Create a separate cache for individual items (for modifiers like diamond etc.)
    return item_self.type->thrown_damage;
}
