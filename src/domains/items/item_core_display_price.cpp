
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
#include "map_scale_constants.h"
#include "mapdata.h"
#include "martialarts.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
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
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"


namespace
{
constexpr std::string_view internal_plutonium_fuel_var = "internal_plutonium_fuel";
} // namespace

static const ammotype ammo_plutonium( "plutonium" );
static const itype_id itype_barrel_small( "barrel_small" );
static const itype_id itype_stock_none( "stock_none" );
static const std::string flag_NO_SELL( "NO_SELL" );
static const int PRICE_FILTHY_MALUS = 100;  // cents

std::string item::tname( unsigned int quantity, bool with_prefix, bool color_faults ) const
{
    return tname( quantity, with_prefix ? tname::default_tname : tname::unprefixed_tname,
                  color_faults );
}

std::string item::tname( unsigned int quantity, const tname::segment_bitset &segments,
                         bool color_faults ) const
{
    std::string ret;
    size_t fault_color_start = 0;

    for( tname::segments idx : tname::get_tname_set() ) {
        if( !segments[idx] ) {
            continue;
        }
        ret += tname::print_segment( idx, *this, quantity, segments );

        if( idx == tname::segments::DURABILITY ) {
            fault_color_start = ret.size();
        }
    }

    if( color_faults ) {
        const nc_color fault_color = ccb::domains::items::get_fault_color( *this,  c_white );
        if( fault_color != c_white ) {
            ret = ret.substr( 0, fault_color_start ) +
                  colorize( ret.substr( fault_color_start ), fault_color );
        }
    }

    if( tags_state_.item_vars.find( "item_note" ) != tags_state_.item_vars.end() ) {
        //~ %s is an item name. This style is used to denote items with notes.
        return string_format( _( "*%s*" ), ret );
    }

    return ret;
}

std::string ccb::domains::items::display_money( const item &item_self,  unsigned int quantity, unsigned int total,
                                 const std::optional<unsigned int> &selected )
{
    if( selected ) {
        //~ This is a string to display the selected and total amount of money in a stack of cash cards.
        //~ %1$s is the display name of cash cards.
        //~ %2$s is the total amount of money.
        //~ %3$s is the selected amount of money.
        //~ Example: "cash cards $15.35 of $20.48"
        return string_format( pgettext( "cash card and money", "%1$s %3$s of %2$s" ), item_self.tname( quantity ),
                              format_money( total ), format_money( *selected ) );
    } else {
        //~ This is a string to display the total amount of money in a stack of cash cards.
        //~ %1$s is the display name of cash cards.
        //~ %2$s is the total amount of money on the cash cards.
        //~ Example: "cash cards $20.48"
        return string_format( pgettext( "cash card and money", "%1$s %2$s" ), item_self.tname( quantity ),
                              format_money( total ) );
    }
}

std::string ccb::domains::items::display_name_with_count( const item &item_self,  unsigned int quantity, bool color_faults )
{
    const std::string name = item_self.display_name( quantity, color_faults, false );
    if( item_self.count_by_charges() ) {
        return ccb::domains::items::has_infinite_charges( item_self ) ? name :
               string_format( "%s (%s)", name, item_self.type->item_measure_prefix( quantity ) );
    }
    return quantity > 1 ?
           string_format( "%s %s", item_self.type->item_measure_prefix( quantity ), name ) : name;
}

std::string item::display_name( unsigned int quantity, bool color_faults,
                                bool show_stack_count ) const
{
    std::string name = tname( quantity, tname::default_tname, color_faults );
    std::string sidetxt;
    std::string amt;
    std::string cable;

    switch( ccb::domains::items::get_side( *this ) ) {
        case side::BOTH:
        case side::num_sides:
            break;
        case side::LEFT:
            sidetxt = string_format( " (%s)", _( "left" ) );
            break;
        case side::RIGHT:
            sidetxt = string_format( " (%s)", _( "right" ) );
            break;
    }
    avatar &player_character = get_avatar();
    int amount = 0;
    int max_amount = 0;
    bool show_amt = false;
    bool amt_built_for_multimag = false;
    // We should handle infinite charges properly in all cases.
    if( is_book() && ccb::domains::items::get_chapters( *this ) > 0 ) {
        // a book which has remaining unread chapters
        amount = ccb::domains::items::get_remaining_chapters( *this,  player_character );
    } else if( ccb::domains::items::magazine_current( *this ) || ccb::domains::items::get_pockets( *this,  []( const item_pocket & p ) {
    return p.is_type( pocket_type::MAGAZINE_WELL );
    } ).size() > 1 || ( ccb::domains::items::uses_firing_requirements( *this ) && ccb::domains::items::get_pockets( *this,  []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE_WELL ) ||
               p.is_type( pocket_type::MAGAZINE );
    } ).size() > 1 ) ) {
        const std::vector<const item_pocket *> well_pockets = ccb::domains::items::get_pockets( *this, 
        []( const item_pocket & p ) {
            return p.is_type( pocket_type::MAGAZINE_WELL );
        } );
        // Multimag hosts also segment integral MAGAZINE pockets.
        const bool multimag = ccb::domains::items::uses_firing_requirements( *this );
        const std::vector<const item_pocket *> ammo_pockets = multimag
        ? ccb::domains::items::get_pockets( *this,  []( const item_pocket & p ) {
            return p.is_type( pocket_type::MAGAZINE_WELL ) ||
                   p.is_type( pocket_type::MAGAZINE );
        } )
            : well_pockets;
        if( ammo_pockets.size() > 1 ) {
            // Distinct ammotypes share the host, so per-pocket ammo names
            // always render regardless of AMMO_IN_NAMES.
            const bool show_ammo_name = true;
            std::vector<std::string> segments;
            for( const item_pocket *p : ammo_pockets ) {
                int well_amount = 0;
                int well_max = 0;
                const itype *ammo_for_name = nullptr;
                itype_id ammo_id_for_name;
                if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
                    const item *mag = p->magazine_current();
                    if( mag != nullptr ) {
                        well_amount = mag->ammo_remaining();
                        const itype *adata = ccb::domains::items::ammo_data( *(mag) );
                        if( adata ) {
                            well_max = ccb::domains::items::ammo_capacity( *(mag),  adata->ammo->type );
                        } else if( !mag->ammo_default().is_null() ) {
                            const itype *tmpl = item_controller->find_template( mag->ammo_default() );
                            if( tmpl && tmpl->ammo ) {
                                well_max = ccb::domains::items::ammo_capacity( *(mag),  tmpl->ammo->type );
                            }
                        }
                        ammo_for_name = adata;
                        ammo_id_for_name = mag->ammo_current();
                        if( ammo_id_for_name.is_null() ) {
                            ammo_id_for_name = mag->ammo_default();
                        }
                    } else {
                        const itype_id default_mag = p->magazine_default();
                        if( !default_mag.is_null() && default_mag->magazine ) {
                            const itype_id &default_ammo = default_mag->magazine->default_ammo;
                            if( !default_ammo.is_null() && default_ammo->ammo ) {
                                well_max = default_mag->magazine->capacity;
                                ammo_for_name = &*default_ammo;
                                ammo_id_for_name = default_ammo;
                            }
                        }
                    }
                } else {
                    // Integral MAGAZINE: capacity is per-ammotype. With
                    // alternative-ammo pockets, summing entries overstates
                    // the real cap; pick the loaded ammo's entry instead.
                    ammotype loaded_ammotype;
                    bool has_loaded_ammo = false;
                    for( const item *e : p->all_items_top() ) {
                        if( e->has_flag( flag_CASING ) ) {
                            continue;
                        }
                        well_amount += e->charges > 0 ? e->charges : 1;
                        if( ammo_for_name == nullptr && e->is_ammo() ) {
                            ammo_for_name = e->type;
                            ammo_id_for_name = e->typeId();
                            loaded_ammotype = e->ammo_type();
                            has_loaded_ammo = true;
                        }
                    }
                    if( p->get_pocket_data() != nullptr ) {
                        const std::map<ammotype, int> &restrictions =
                            p->get_pocket_data()->ammo_restriction;
                        if( has_loaded_ammo ) {
                            const auto it = restrictions.find( loaded_ammotype );
                            if( it != restrictions.end() ) {
                                // honor capacity_mods scaling
                                well_max = p->ammo_capacity( loaded_ammotype );
                            }
                        } else if( !restrictions.empty() ) {
                            const std::pair<const ammotype, int> &first = *restrictions.begin();
                            well_max = p->ammo_capacity( first.first );
                            ammo_id_for_name = first.first->default_ammotype();
                            if( !ammo_id_for_name.is_null() &&
                                !ammo_id_for_name.is_empty() &&
                                item::type_is_defined( ammo_id_for_name ) ) {
                                ammo_for_name = &*ammo_id_for_name;
                            }
                        }
                    }
                }
                nc_color color = c_white;
                if( well_amount == 0 ) {
                    color = c_light_red;
                } else if( well_max > 0 && well_amount < well_max ) {
                    const double ratio = static_cast<double>( well_amount ) /
                                         static_cast<double>( well_max );
                    if( ratio < 1.0 / 3.0 ) {
                        color = c_red;
                    } else if( ratio < 2.0 / 3.0 ) {
                        color = c_yellow;
                    } else {
                        color = c_light_green;
                    }
                }
                std::string segment = colorize( string_format( "%i/%i", well_amount, well_max ),
                                                color );
                if( show_ammo_name && !ammo_id_for_name.is_null() &&
                    !ammo_id_for_name.is_empty() ) {
                    std::string ammoname = ammo_id_for_name->nname( 1 );
                    if( ammoname.empty() && ammo_for_name && ammo_for_name->ammo ) {
                        ammoname = ammo_for_name->ammo->type->name();
                    }
                    if( !ammoname.empty() ) {
                        segment += " " + ammoname;
                    }
                }
                segments.emplace_back( segment );
            }
            std::string joined;
            for( size_t i = 0; i < segments.size(); ++i ) {
                if( i > 0 ) {
                    joined += ", ";
                }
                joined += segments[i];
            }
            amt = " (" + joined + ")";
            amt_built_for_multimag = true;
        } else {
            show_amt = true;
            const item *mag = ccb::domains::items::magazine_current( *this );
            amount = ammo_remaining( );
            const itype *adata = ccb::domains::items::ammo_data( *(mag) );
            if( adata ) {
                max_amount = ccb::domains::items::ammo_capacity( *(mag),  adata->ammo->type );
            } else if( !mag->ammo_default().is_null() ) {
                const itype *tmpl = item_controller->find_template( mag->ammo_default() );
                if( tmpl && tmpl->ammo ) {
                    max_amount = ccb::domains::items::ammo_capacity( *(mag),  tmpl->ammo->type );
                }
            }
        }
    } else if( is_tool() && has_flag( flag_USES_NEARBY_AMMO ) ) {
        show_amt = true;
        amount = ammo_remaining( player_character.as_character() );
    } else if( !ammo_types().empty() ) {
        // anything that can be reloaded including tools, magazines, guns and auxiliary gunmods
        // but excluding bows etc., which have ammo, but can't be reloaded
        amount = ammo_remaining( );
        const itype *adata = ccb::domains::items::ammo_data( *this );
        if( adata ) {
            max_amount = ccb::domains::items::ammo_capacity( *this,  adata->ammo->type );
        } else if( !ammo_default().is_null() ) {
            // Barrel-swappable guns ("ammo": [ "NULL" ]) resolve to a
            // template with a null ammo slot.
            const itype *tmpl = item_controller->find_template( ammo_default() );
            if( tmpl && tmpl->ammo ) {
                max_amount = ccb::domains::items::ammo_capacity( *this,  tmpl->ammo->type );
            }
        }
        show_amt = !has_flag( flag_RELOAD_AND_SHOOT );
    } else if( show_stack_count && count_by_charges() && !ccb::domains::items::has_infinite_charges( *this ) ) {
        // A chargeable item
        amount = charges;
        const itype *adata = ccb::domains::items::ammo_data( *this );
        if( adata ) {
            max_amount = ccb::domains::items::ammo_capacity( *this,  adata->ammo->type );
        } else if( const std::optional<ammotype> at = ccb::domains::items::ammotype_of( ammo_default() ) ) {
            max_amount = ccb::domains::items::ammo_capacity( *this,  *at );
        }
    } else if( ccb::domains::items::is_vehicle_battery( *this ) ) {
        show_amt = true;
        amount = to_joule( ccb::domains::items::energy_remaining( *this,  nullptr ) );
        max_amount = to_joule( type->battery->max_capacity );
    }

    std::string ammotext;
    if( !is_ammo() && ( ( is_gun() && ccb::domains::items::needs_charges_to_use( *this ) ) || is_magazine() ) &&
        get_option<bool>( "AMMO_IN_NAMES" ) ) {
        if( !ammo_current().is_null() ) {
            // Loaded with ammo
            ammotext = ammo_current()->nname( 1 );
        } else if( !ammo_types().empty() ) {
            // Is not loaded but can be loaded
            ammotext = ammotype( *ammo_types().begin() )->name();
        } else if( ccb::domains::items::magazine_current( *this ) ) {
            // Is not loaded but has magazine that can be loaded
            ammotext = ccb::domains::items::magazine_current( *this )->ammo_default()->ammo->type->name();
        } else if( !ccb::domains::items::magazine_default( *this ).is_null() ) {
            // Is not loaded and doesn't have magazine but can use magazines that could be loaded
            item tmp_mag( ccb::domains::items::magazine_default( *this ) );
            ammotext = tmp_mag.ammo_default()->ammo->type->name();
        }
    }

    if( !amt_built_for_multimag ) {
        if( ( amount || show_amt ) && !has_flag( flag_PSEUDO ) ) {
            if( ccb::domains::items::is_money( *this ) ) {
                amt = " " + format_money( amount );
            } else {
                if( !ammotext.empty() ) {
                    ammotext = " " + ammotext;
                }

                if( max_amount != 0 ) {
                    const double ratio = static_cast<double>( amount ) / static_cast<double>( max_amount );
                    nc_color charges_color;
                    if( amount == 0 ) {
                        charges_color = c_light_red;
                    } else if( amount == max_amount ) {
                        charges_color = c_white;
                    } else if( ratio < 1.0 / 3.0 ) {
                        charges_color = c_red;
                    } else if( ratio < 2.0 / 3.0 ) {
                        charges_color = c_yellow;
                    } else {
                        charges_color = c_light_green;
                    }
                    amt = string_format( " (%s%s)",
                                         colorize( string_format( "%s/%s",
                                             type->item_measure_prefix( amount ),
                                             type->item_measure_prefix( max_amount ) ),
                                                   charges_color ),
                                         ammotext );
                } else  {
                    amt = string_format( " (%s%s)", type->item_measure_prefix( amount ), ammotext );
                }
            }
        } else if( !ammotext.empty() ) {
            amt = " (" + ammotext + ")";
        }
    }

    if( ccb::domains::items::has_link_data( *this ) ) {
        std::string extensions = ccb::domains::items::cables( *this ).empty() ? "" : string_format( "+%d", ccb::domains::items::cables( *this ).size() );
        const int link_len = ccb::domains::items::link_length( *this );
        const int link_max_len = ccb::domains::items::max_link_length( *this );
        if( link_len <= -2 ) {
            cable = string_format( _( " (-/%1$d cable%2$s)" ), link_max_len, extensions );
        } else if( link_len == -1 ) {
            cable = string_format( _( " (%1$s cable%2$s)" ),
                                   colorize( string_format( "×/%d", link_max_len ), c_light_red ), extensions );
        } else {
            nc_color cable_color;
            const double ratio = static_cast<double>( link_len ) / static_cast<double>( link_max_len );
            if( ratio < 1.0 / 3.0 ) {
                cable_color = c_light_green;
            } else if( ratio < 2.0 / 3.0 ) {
                cable_color = c_yellow;
            } else {
                cable_color = c_red;
            }
            cable = string_format( " (%s)", colorize( string_format( _( "%d/%d cable%s" ),
                link_max_len - link_len, link_max_len, extensions ), cable_color ) );
        }
    }

    return string_format( "%s%s%s%s", name, sidetxt, amt, cable );
}

nc_color item::color() const
{
    if( is_null() ) {
        return c_black;
    }
    if( is_corpse() ) {
        return runtime_state_.corpse_ptr()->color;
    }
    if( ccb::domains::items::has_itype_variant( *this ) && runtime_state_._itype_variant->alt_color ) {
        return *runtime_state_._itype_variant->alt_color;
    }
    return type->color;
}

int ccb::domains::items::price( const item &item_self,  bool practical )
{
    int res = 0;

    item_self.visit_items( [&res, practical]( const item * e, item * ) {
        res += ccb::domains::items::price_no_contents( *(e),  practical );
        return VisitResponse::NEXT;
    } );

    if( item_self.is_gun() ) {
        for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
            res += ccb::domains::items::price_no_contents( *(mod),  practical );
        }
    } else if( item_self.is_tool() ) {
        for( const item *mod : ccb::domains::items::toolmods( item_self ) ) {
            res += ccb::domains::items::price_no_contents( *(mod),  practical );
        }
    }

    return res;
}

int ccb::domains::items::price_no_contents( const item &item_self,  bool practical, std::optional<int> price_override )
{
    if( ccb::domains::items::rotten( item_self ) ) {
        return 0;
    }
    int price = price_override ? *price_override
                : units::to_cent( practical ? item_self.type->price_post : item_self.type->price );
    if( item_self.damage() > 0 ) {
        // maximal damage level is 5, maximal reduction is 80% of the value.
        price -= price * static_cast<double>( std::max( 0, item_self.damage_level() - 1 ) ) / 5;
    }

    if( item_self.count_by_charges() || item_self.made_of( phase_id::LIQUID ) ) {
        // price from json data is for default-sized stack
        price *= item_self.charges / static_cast< double >( item_self.type->stack_size );

    } else if( item_self.is_tool() && item_self.type->tool->max_charges != 0 ) {
        // if tool has no ammo (e.g. spray can) reduce price proportional to remaining charges
        price *= item_self.ammo_remaining( ) / static_cast< double >( std::max( item_self.type->charges_default(), 1 ) );

    }

    // Nominal price for perfectly fresh food, decreasing linearly as it gets closer to expiry
    if( item_self.is_food() ) {
        price *= ( 1.0 - ccb::domains::items::get_relative_rot( item_self ) );
    }

    if( item_self.is_filthy() ) {
        // Filthy items receieve a fixed price malus. This means common clothing ends up
        // with no value (it's *everywhere*), but valuable items retain most of their value.
        // https://github.com/CleverRaven/Cataclysm-DDA/issues/49469
        price = std::max( price - PRICE_FILTHY_MALUS, 0 );
    }

    for( fault_id fault : item_self.faults ) {
        price *= fault->price_mod();
    }

    if( item_self.is_food() && item_self.get_comestible() ) {
        const nutrients &nutrients_value = default_character_compute_effective_nutrients( item_self );
        for( const std::pair<const vitamin_id, int> &vit_pair : nutrients_value.vitamins() ) {
            if( vit_pair.second > 0 && vit_pair.first->has_flag( flag_NO_SELL ) ) {
                price = 0.0;
            }
        }
    }

    return price;
}

// TODO: MATERIALS add a density field to materials.json
units::mass item::weight( bool include_contents, bool integral ) const
{
    if( is_null() ) {
        return 0_gram;
    }

    const uint64_t hot = combined_hot_flags();

    // Items that don't drop aren't really there, they're items just for ease of implementation
    if( hot & static_cast<uint64_t>( hot_flag_bit::NO_DROP ) ) {
        return 0_gram;
    }

    if( is_craft() ) {
        if( !runtime_state_.craft_data_->cached_weight ) {
            units::mass ret = 0_gram;
            for( const item_components::type_vector_pair &tvp : components ) {
                for( const item &it : tvp.second ) {
                    ret += it.weight();
                }
            }
            runtime_state_.craft_data_->cached_weight = ret;
        }
        return *runtime_state_.craft_data_->cached_weight;
    }

    units::mass ret;
    double ret_mul = 1.0;
    diag_value const &local_mass = get_value( integral ? "integral_weight" : "weight" );
    if( local_mass.is_empty() ) {
        ret = integral ? type->integral_weight : type->weight;
    } else {
        ret = units::from_milligram( local_mass.dbl() );
    }

    if( hot & static_cast<uint64_t>( hot_flag_bit::REDUCED_WEIGHT ) ) {
        ret_mul *= 0.75;
    }

    // if this is a gun apply all of its gunmods' weight multipliers
    if( type->gun ) {
        for( const item *mod : ccb::domains::items::gunmods( *this ) ) {
            ret_mul *= mod->type->gunmod->weight_multiplier;
        }
    }

    if( count_by_charges() ) {
        if( ccb::domains::items::is_internal_plutonium_fuel( *this ) ) {
            // Internally, one plutonium cell is represented by
            // PLUTONIUM_CHARGES energy charges.  Keep the physical item's
            // mass proportional to the number of cells, not the raw charge
            // count.
            ret_mul *= static_cast<double>( charges ) / PLUTONIUM_CHARGES;
        } else {
            ret_mul *= charges;
        }

    } else if( ( hot & static_cast<uint64_t>( hot_flag_bit::CORPSE ) ) && runtime_state_.corpse_ptr() != nullptr ) {
        ret = runtime_state_.corpse_ptr()->weight;
        ret_mul = 1.0;
        constexpr uint64_t field_dress_any = static_cast<uint64_t>( hot_flag_bit::FIELD_DRESS ) |
                                             static_cast<uint64_t>( hot_flag_bit::FIELD_DRESS_FAILED );
        if( hot & field_dress_any ) {
            ret_mul *= 0.75;
        }
        if( hot & static_cast<uint64_t>( hot_flag_bit::GIBBED ) ) {
            ret_mul *= 0.85;
        }
        if( hot & static_cast<uint64_t>( hot_flag_bit::SKINNED ) ) {
            ret_mul *= 0.85;
        }
        if( hot & static_cast<uint64_t>( hot_flag_bit::QUARTERED ) ) {
            ret_mul *= 0.25;
        }

    }

    // prevent units::mass::max() * 1.0, which results in -units::mass::max()
    if( ret_mul != 1 ) {
        ret *= ret_mul;
    }

    // if it has additional pockets include the mass of those
    if( contents.has_additional_pockets() ) {
        ret += contents.get_additional_weight();
    }

    if( include_contents ) {
        ret += contents.item_weight_modifier();
    }

    // if this is an ammo belt add the weight of any implicitly contained linkages
    if( type->magazine && type->magazine->linkage ) {
        item links( *type->magazine->linkage );
        links.charges = ammo_remaining( );
        ret += links.weight();
    }

    // Sawn-off barrel/stock are gun-only gunmods, so only guns need these checks;
    // querying them for non-guns would build a throwaway gunmods() vector on hot
    // paths like fire processing.
    if( type->gun ) {
        // reduce weight for sawn-off barrel capped to the apportioned weight of the barrel
        if( ccb::domains::items::gunmod_find( *this,  itype_barrel_small ) ) {
            const units::volume b = type->gun->barrel_volume;
            const units::mass max_barrel_weight = units::from_gram( to_milliliter( b ) );
            const units::mass barrel_weight = units::from_gram( b.value() * type->weight.value() /
                type->volume.value() );
            ret -= std::min( max_barrel_weight, barrel_weight );
        }

        // reduce weight for sawn-off stock
        if( ccb::domains::items::gunmod_find( *this,  itype_stock_none ) ) {
            // Length taken from item::length(), height and width are "average" values
            const float stock_dimensions = 0.26f * 0.11f * 0.04f; // length * height * width = 0.00114 m3.
            // density of 'wood' material
            const int density = 850;
            ret -= units::from_kilogram( stock_dimensions * density );
        }
    }

    return ret;
}

bool ccb::domains::items::is_internal_plutonium_fuel( const item &item_self )
{
    return item_self.ammo_type() == ammo_plutonium && item_self.has_var( internal_plutonium_fuel_var );
}

void ccb::domains::items::mark_internal_plutonium_fuel( item &item_self )
{
    item_self.set_var( std::string( internal_plutonium_fuel_var ), true );
}

bool ccb::domains::items::normalize_plutonium_fuel( item &item_self,  const bool allow_legacy_representation )
{
    // A running legacy reactor can leave fewer than one cell's worth of
    // internal charges behind, so any positive charge in a compatible host
    // must be treated as an incomplete internal cell.
    const bool legacy_representation = allow_legacy_representation &&
                                       item_self.ammo_type() == ammo_plutonium && item_self.charges > 0;
    if( !ccb::domains::items::is_internal_plutonium_fuel( item_self ) && !legacy_representation ) {
        return false;
    }

    item_self.charges /= PLUTONIUM_CHARGES;
    item_self.erase_var( std::string( internal_plutonium_fuel_var ) );
    return true;
}
