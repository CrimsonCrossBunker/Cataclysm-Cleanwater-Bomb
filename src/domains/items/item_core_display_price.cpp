
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/character/bionics.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/iexamine/iexamine.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/mill.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_transformation.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/vitamin.h"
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

namespace
{

int resolve_item_ammo_capacity( const item &it, const itype *adata,
                                const ccb::sim::WorldRuntime *const world )
{
    if( adata ) {
        return ccb::domains::items::ammo_capacity( it, adata->ammo->type, false, world );
    }
    if( !it.ammo_default().is_null() ) {
        const itype *tmpl = item_controller->find_template( it.ammo_default() );
        if( tmpl && tmpl->ammo ) {
            return ccb::domains::items::ammo_capacity( it, tmpl->ammo->type, false, world );
        }
    }
    return 0;
}

static void resolve_magwell_pocket_display( const item_pocket *const p,
        const ccb::sim::WorldRuntime *const world, int &well_amount, int &well_max,
        const itype *&ammo_for_name, itype_id &ammo_id_for_name )
{
    const item *mag = p->magazine_current();
    if( mag != nullptr ) {
        well_amount = mag->ammo_remaining();
        const itype *adata = ccb::domains::items::ammo_data( *mag );
        well_max = resolve_item_ammo_capacity( *mag, adata, world );
        ammo_for_name = adata;
        ammo_id_for_name = mag->ammo_current();
        if( ammo_id_for_name.is_null() ) {
            ammo_id_for_name = mag->ammo_default();
        }
        return;
    }
    const itype_id default_mag = p->magazine_default();
    if( default_mag.is_null() || !default_mag->magazine ) {
        return;
    }
    const itype_id &default_ammo = default_mag->magazine->default_ammo;
    if( !default_ammo.is_null() && default_ammo->ammo ) {
        well_max = default_mag->magazine->capacity;
        ammo_for_name = &*default_ammo;
        ammo_id_for_name = default_ammo;
    }
}

static void resolve_integral_pocket_display( const item_pocket *const p, int &well_amount,
        int &well_max, const itype *&ammo_for_name, itype_id &ammo_id_for_name )
{
    // Integral MAGAZINE: capacity is per-ammotype. With alternative-ammo pockets,
    // summing entries overstates the real cap; pick the loaded ammo's entry instead.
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
    if( p->get_pocket_data() == nullptr ) {
        return;
    }
    const std::map<ammotype, int> &restrictions = p->get_pocket_data()->ammo_restriction;
    if( has_loaded_ammo ) {
        const auto it = restrictions.find( loaded_ammotype );
        if( it != restrictions.end() ) {
            well_max = p->ammo_capacity( loaded_ammotype );
        }
    } else if( !restrictions.empty() ) {
        const std::pair<const ammotype, int> &first = *restrictions.begin();
        well_max = p->ammo_capacity( first.first );
        ammo_id_for_name = first.first->default_ammotype();
        if( !ammo_id_for_name.is_null() && !ammo_id_for_name.is_empty() &&
            item::type_is_defined( ammo_id_for_name ) ) {
            ammo_for_name = &*ammo_id_for_name;
        }
    }
}

std::string format_multimag_ammo_display( const std::vector<const item_pocket *> &ammo_pockets,
        const ccb::sim::WorldRuntime *const world )
{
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
            resolve_magwell_pocket_display( p, world, well_amount, well_max,
                                            ammo_for_name, ammo_id_for_name );
        } else {
            resolve_integral_pocket_display( p, well_amount, well_max,
                                             ammo_for_name, ammo_id_for_name );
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
        std::string segment = colorize( string_format( "%i/%i", well_amount, well_max ), color );
        if( show_ammo_name && !ammo_id_for_name.is_null() && !ammo_id_for_name.is_empty() ) {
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
    return " (" + joined + ")";
}

std::string build_item_ammo_label( const item &it, const ccb::sim::WorldRuntime *world = nullptr )
{
    if( it.is_ammo() ||
        !( ( it.is_gun() && ccb::domains::items::needs_charges_to_use( it ) ) || it.is_magazine() ) ||
        !options_manager::get_option<bool>( ( world != nullptr ? world->options() : nullptr ),
                                            "AMMO_IN_NAMES" ) ) {
        return {};
    }
    if( !it.ammo_current().is_null() ) {
        // Loaded with ammo
        return it.ammo_current()->nname( 1 );
    }
    if( !it.ammo_types().empty() ) {
        // Is not loaded but can be loaded
        return ammotype( *it.ammo_types().begin() )->name();
    }
    if( ccb::domains::items::magazine_current( it ) ) {
        // Is not loaded but has magazine that can be loaded
        return ccb::domains::items::magazine_current( it )->ammo_default()->ammo->type->name();
    }
    if( !ccb::domains::items::magazine_default( it ).is_null() ) {
        // Is not loaded and doesn't have magazine but can use magazines that could be loaded
        item tmp_mag( ccb::domains::items::magazine_default( it ) );
        return tmp_mag.ammo_default()->ammo->type->name();
    }
    return {};
}

std::string format_item_amount_display( const item &it, int amount, int max_amount, bool show_amt,
                                        std::string ammotext )
{
    if( ( amount || show_amt ) && !it.has_flag( flag_PSEUDO ) ) {
        if( ccb::domains::items::is_money( it ) ) {
            return " " + format_money( amount );
        }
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
            return string_format( " (%s%s)",
                                  colorize( string_format( "%s/%s",
                                                           it.type->item_measure_prefix( amount ),
                                                           it.type->item_measure_prefix( max_amount ) ),
                                            charges_color ),
                                  ammotext );
        }
        return string_format( " (%s%s)", it.type->item_measure_prefix( amount ), ammotext );
    }
    if( !ammotext.empty() ) {
        return " (" + ammotext + ")";
    }
    return {};
}

std::string build_item_cable_display( const item &it )
{
    if( !ccb::domains::items::has_link_data( it ) ) {
        return {};
    }
    std::string extensions = ccb::domains::items::cables( it ).empty() ? "" : string_format( "+%d",
                             ccb::domains::items::cables( it ).size() );
    const int link_len = ccb::domains::items::link_length( it );
    const int link_max_len = ccb::domains::items::max_link_length( it );
    if( link_len <= -2 ) {
        return string_format( _( " (-/%1$d cable%2$s)" ), link_max_len, extensions );
    }
    if( link_len == -1 ) {
        return string_format( _( " (%1$s cable%2$s)" ),
                              colorize( string_format( "×/%d", link_max_len ), c_light_red ),
                              extensions );
    }
    nc_color cable_color;
    const double ratio = static_cast<double>( link_len ) / static_cast<double>( link_max_len );
    if( ratio < 1.0 / 3.0 ) {
        cable_color = c_light_green;
    } else if( ratio < 2.0 / 3.0 ) {
        cable_color = c_yellow;
    } else {
        cable_color = c_red;
    }
    return string_format( " (%s)", colorize( string_format( _( "%d/%d cable%s" ),
                          link_max_len - link_len, link_max_len, extensions ), cable_color ) );
}

} // namespace

std::string item::display_name( unsigned int quantity, bool color_faults,
                                bool show_stack_count ) const
{
    std::string name = tname( quantity, tname::default_tname, color_faults );
    std::string sidetxt;
    std::string amt;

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
    const ccb::sim::WorldRuntime *const world = runtime_state_.world;
    Character *const player_character = ( world != nullptr && world->primary_avatar() != nullptr )
                                        ? &world->u() : nullptr;
    int amount = 0;
    int max_amount = 0;
    bool show_amt = false;
    bool amt_built_for_multimag = false;
    // We should handle infinite charges properly in all cases.
    if( is_book() && ccb::domains::items::get_chapters( *this ) > 0 ) {
        // a book which has remaining unread chapters
        if( player_character != nullptr ) {
            amount = ccb::domains::items::get_remaining_chapters( *this, *player_character );
        }
    } else if( ccb::domains::items::magazine_current( *this ) ||
               ccb::domains::items::get_pockets( *this, []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE_WELL );
    } ).size() > 1 || ( ccb::domains::items::uses_firing_requirements( *this ) &&
                        ccb::domains::items::get_pockets( *this, []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE_WELL ) || p.is_type( pocket_type::MAGAZINE );
    } ).size() > 1 ) ) {
        const std::vector<const item_pocket *> well_pockets = ccb::domains::items::get_pockets( *this,
        []( const item_pocket & p ) {
            return p.is_type( pocket_type::MAGAZINE_WELL );
        } );
        // Multimag hosts also segment integral MAGAZINE pockets.
        const bool multimag = ccb::domains::items::uses_firing_requirements( *this );
        const std::vector<const item_pocket *> ammo_pockets = multimag
        ? ccb::domains::items::get_pockets( *this, []( const item_pocket & p ) {
            return p.is_type( pocket_type::MAGAZINE_WELL ) || p.is_type( pocket_type::MAGAZINE );
        } )
        : well_pockets;
        if( ammo_pockets.size() > 1 ) {
            amt = format_multimag_ammo_display( ammo_pockets, world );
            amt_built_for_multimag = true;
        } else {
            show_amt = true;
            const item *mag = ccb::domains::items::magazine_current( *this );
            amount = ammo_remaining( );
            max_amount = resolve_item_ammo_capacity( *mag, ccb::domains::items::ammo_data( *mag ), world );
        }
    } else if( is_tool() && has_flag( flag_USES_NEARBY_AMMO ) ) {
        show_amt = true;
        amount = ammo_remaining( player_character );
    } else if( !ammo_types().empty() ) {
        // anything that can be reloaded including tools, magazines, guns and auxiliary gunmods
        // but excluding bows etc., which have ammo, but can't be reloaded
        amount = ammo_remaining( );
        max_amount = resolve_item_ammo_capacity( *this, ccb::domains::items::ammo_data( *this ), world );
        show_amt = !has_flag( flag_RELOAD_AND_SHOOT );
    } else if( show_stack_count && count_by_charges() &&
               !ccb::domains::items::has_infinite_charges( *this ) ) {
        // A chargeable item
        amount = charges;
        const itype *adata = ccb::domains::items::ammo_data( *this );
        if( adata ) {
            max_amount = ccb::domains::items::ammo_capacity( *this, adata->ammo->type, false, world );
        } else if( const std::optional<ammotype> at = ccb::domains::items::ammotype_of( ammo_default() ) ) {
            max_amount = ccb::domains::items::ammo_capacity( *this, *at, false, world );
        }
    } else if( ccb::domains::items::is_vehicle_battery( *this ) ) {
        show_amt = true;
        amount = to_joule( ccb::domains::items::energy_remaining( *this, nullptr ) );
        max_amount = to_joule( type->battery->max_capacity );
    }

    if( !amt_built_for_multimag ) {
        if( show_amt && !has_flag( flag_PSEUDO ) && is_gun() &&
            ccb::domains::items::supports_chamber( *this ) ) {
            const int mag_ammo = std::max(
                                     0, amount - ccb::domains::items::chamber_ammo_count( *this ) );
            amt = ccb::domains::items::format_chamber_ammo_display(
                      *this, mag_ammo, max_amount, build_item_ammo_label( *this, world ) );
        } else {
            amt = format_item_amount_display( *this, amount, max_amount, show_amt,
                                              build_item_ammo_label( *this, world ) );
        }
    }
    const std::string cable = build_item_cable_display( *this );
    std::string key_hint;
    const std::string veh_key_name = get_var( "vehicle_key_name" );
    if( !veh_key_name.empty() ) {
        key_hint = string_format( " (%s)", veh_key_name );
    }
    return string_format( "%s%s%s%s%s", name, sidetxt, key_hint, amt, cable );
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

static void apply_gun_sawnoff_weight_reduction( const item &item_self, units::mass &ret )
{
    if( ccb::domains::items::gunmod_find( item_self, itype_barrel_small ) ) {
        const units::volume b = item_self.type->gun->barrel_volume;
        const units::mass max_barrel_weight = units::from_gram( to_milliliter( b ) );
        const units::mass barrel_weight = units::from_gram( b.value() * item_self.type->weight.value() /
                                          item_self.type->volume.value() );
        ret -= std::min( max_barrel_weight, barrel_weight );
    }
    if( ccb::domains::items::gunmod_find( item_self, itype_stock_none ) ) {
        // Length taken from item::length(), height and width are "average" values
        const float stock_dimensions = 0.26f * 0.11f * 0.04f; // length * height * width = 0.00114 m3.
        const int density = 850;
        ret -= units::from_kilogram( stock_dimensions * density );
    }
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
        if( include_contents ) {
            const itype_id ch = ccb::domains::items::chambered_ammo_id( *this );
            if( !ch.is_null() ) {
                item round( ch, calendar::turn_zero, 1, runtime_state_.world );
                ret += round.weight();
            } else {
                const itype_id spent = ccb::domains::items::spent_chamber_ammo_id( *this );
                if( !spent.is_null() && spent->ammo && spent->ammo->casing ) {
                    item casing( *spent->ammo->casing, calendar::turn_zero, 1,
                                 runtime_state_.world );
                    ret += casing.weight();
                }
            }
        }
        apply_gun_sawnoff_weight_reduction( *this, ret );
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
