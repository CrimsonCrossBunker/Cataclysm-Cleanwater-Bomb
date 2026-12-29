#include "domains/vehicles/veh_type.h"

#include "domains/systems/calendar.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <unordered_map>

#include "domains/items/ammo.h"
#include "domains/systems/cata_assert.h"
#include "domains/vehicles/veh_type_internal.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"

class emit;
class proficiency;

namespace
{
generic_factory<vpart_info> vpart_info_factory( "vehicle_part", "id" );
} // namespace

generic_factory<vpart_info> &ccb::domains::registries::vehicle_part_registry()
{
    return vpart_info_factory;
}

static const ammotype ammo_battery( "battery" );
static const damage_type_id damage_bash( "bash" );
static const quality_id qual_PISTOL( "PISTOL" );
static const quality_id qual_SMG( "SMG" );
static const skill_id skill_launcher( "launcher" );
static const vpart_id vpart_turret_generic( "turret_generic" );
static const vpart_location_id vpart_location_structure( "structure" );

// GENERAL GUIDELINES
// To determine mount position for parts (dx, dy), check this scheme:
//         orthogonal dir left: (Y-)
//                ^
//  back: X-   -------> forward dir: X+
//                v
//         orthogonal dir right (Y+)
//
// i.e, if you want to add a part to the back from the center of vehicle,
// use dx = -1, dy = 0;
// for the part 1 tile forward and two tiles left from the center of vehicle,
// use dx = 1, dy = -2.
//
// Internal parts should be added after external on the same mount point, i.e:
//  part {"x": 0, "y": 1, "part": "seat"},      // put a seat (it's external)
//  part {"x": 0, "y": 1, "part": "controls"},  // put controls for driver here
//  part {"x": 0, "y": 1, "seatbelt"}           // also, put a seatbelt here
// To determine, what parts can be external, and what can not, check
// vehicle_parts.json
// If you use wrong config, installation of part will fail

static const std::unordered_map<std::string, vpart_bitflags> vpart_bitflag_map = {
    { "ARMOR", VPFLAG_ARMOR },
    { "APPLIANCE", VPFLAG_APPLIANCE },
    { "EVENTURN", VPFLAG_EVENTURN },
    { "ODDTURN", VPFLAG_ODDTURN },
    { "CONE_LIGHT", VPFLAG_CONE_LIGHT },
    { "WIDE_CONE_LIGHT", VPFLAG_WIDE_CONE_LIGHT },
    { "HALF_CIRCLE_LIGHT", VPFLAG_HALF_CIRCLE_LIGHT },
    { "CIRCLE_LIGHT", VPFLAG_CIRCLE_LIGHT },
    { "BOARDABLE", VPFLAG_BOARDABLE },
    { "AISLE", VPFLAG_AISLE },
    { "CONTROLS", VPFLAG_CONTROLS },
    { "OBSTACLE", VPFLAG_OBSTACLE },
    { "OPAQUE", VPFLAG_OPAQUE },
    { "OPENABLE", VPFLAG_OPENABLE },
    { "SEATBELT", VPFLAG_SEATBELT },
    { "SIMPLE_PART", VPFLAG_SIMPLE_PART },
    { "WALL_MOUNTED", VPFLAG_WALL_MOUNTED },
    { "WHEEL", VPFLAG_WHEEL },
    { "ROTOR", VPFLAG_ROTOR },
    { "BALLOON", VPFLAG_BALLOON },
    { "PROPELLER", VPFLAG_PROPELLER },
    { "LADDER", VPFLAG_LADDER },
    { "TRAP_PROOF", VPFLAG_TRAP_PROOF },
    { "VEHICLE_SHELL", VPFLAG_SHELL },
    { "FLOATS", VPFLAG_FLOATS },

    { "NO_LEAK", VPFLAG_NO_LEAK },
    { "DOME_LIGHT", VPFLAG_DOME_LIGHT },
    { "AISLE_LIGHT", VPFLAG_AISLE_LIGHT },
    { "ATOMIC_LIGHT", VPFLAG_ATOMIC_LIGHT },
    { "ALTERNATOR", VPFLAG_ALTERNATOR },
    { "ENGINE", VPFLAG_ENGINE },
    { "FRIDGE", VPFLAG_FRIDGE },
    { "FREEZER", VPFLAG_FREEZER },
    { "ARCADE", VPFLAG_ARCADE },
    { "LIGHT", VPFLAG_LIGHT },
    { "WINDOW", VPFLAG_WINDOW },
    { "CURTAIN", VPFLAG_CURTAIN },
    { "CARGO", VPFLAG_CARGO },
    { "CARGO_PASSABLE", VPFLAG_CARGO_PASSABLE },
    { "CARGO_PASSABLE_BY_STORED", VPFLAG_CARGO_PASSABLE_BY_STORED },
    { "INTERNAL", VPFLAG_INTERNAL },
    { "SOLAR_PANEL", VPFLAG_SOLAR_PANEL },
    { "WIND_TURBINE", VPFLAG_WIND_TURBINE },
    { "SPACE_HEATER", VPFLAG_SPACE_HEATER, },
    { "HEATED_TANK", VPFLAG_HEATED_TANK, },
    { "COOLER", VPFLAG_COOLER, },
    { "WATER_WHEEL", VPFLAG_WATER_WHEEL },
    { "RECHARGE", VPFLAG_RECHARGE },
    { "VISION", VPFLAG_EXTENDS_VISION },
    { "ENABLED_DRAINS_EPOWER", VPFLAG_ENABLED_DRAINS_EPOWER },
    { "AUTOCLAVE", VPFLAG_AUTOCLAVE },
    { "WASHING_MACHINE", VPFLAG_WASHING_MACHINE },
    { "DISHWASHER", VPFLAG_DISHWASHER },
    { "AUTO_COOKER", VPFLAG_AUTO_COOKER },
    { "AUTO_DRYER", VPFLAG_AUTO_DRYER },
    { "FLUIDTANK", VPFLAG_FLUIDTANK },
    { "REACTOR", VPFLAG_REACTOR },
    { "RAIL", VPFLAG_RAIL },
    { "TURRET_CONTROLS", VPFLAG_TURRET_CONTROLS },
    { "ROOF", VPFLAG_ROOF },
    { "CABLE_PORTS", VPFLAG_CABLE_PORTS },
    { "BATTERY", VPFLAG_BATTERY },
    { "POWER_TRANSFER", VPFLAG_POWER_TRANSFER },
    { "HUGE_OK", VPFLAG_HUGE_OK },
    { "NEED_LEG", VPFLAG_NEED_LEG },
    { "IGNORE_LEG_REQUIREMENT", VPFLAG_IGNORE_LEG_REQUIREMENT },
    { "INOPERABLE_SMALL", VPFLAG_INOPERABLE_SMALL },
    { "IGNORE_HEIGHT_REQUIREMENT", VPFLAG_IGNORE_HEIGHT_REQUIREMENT },
    { "MWS", VPFLAG_MWS },
    { "ADVANCED_MWS", VPFLAG_ADVANCED_MWS },
    { "NL_BOILER", VPFLAG_NL_BOILER },
};

/** @relates string_id */
template<>
bool string_id<vpart_info>::is_valid() const
{
    return vpart_info_factory.is_valid( *this );
}

/** @relates string_id */
template<>
const vpart_info &string_id<vpart_info>::obj() const
{
    return vpart_info_factory.obj( *this );
}

void vehicles::parts::load( const JsonObject &jo, const std::string &src )
{
    vpart_info_factory.load( jo, src );
}

void vpart_info::handle_inheritance( const vpart_info &copy_from,
                                     const std::unordered_map<std::string, vpart_info> &abstracts )
{
    *this = copy_from; // use assignment operator, like the normal copy-from handling is done

    // vehicle parts have special treatment; the following chunk tries to massage copy-from into
    // looks_like: follows copy-from chain to find the first real part id and sets it as looks_like,
    // or sets it to the last abstract, makes up to 5 jumps.
    looks_like = copy_from.id.str();
    for( int i = 0; i < 5; i++ ) {
        if( vpart_info_factory.is_valid( vpart_id( looks_like ) ) ) {
            break; // real part
        }
        const auto abstract_it = abstracts.find( looks_like );
        if( abstract_it == abstracts.end() ) {
            break; // looks_like might invalid vpart id (but valid furniture/terrain etc tile)
        }
        if( abstract_it->second.looks_like.empty() ) {
            break; // abstract has no looks_like
        }
        looks_like = abstract_it->second.looks_like;
    }
}

void vpart_info::set_flag( const std::string &flag )
{
    flags.insert( flag );
    const auto iter = vpart_bitflag_map.find( flag );
    if( iter != vpart_bitflag_map.end() ) {
        bitflags.set( iter->second );
    }
}

bool vpart_info::is_illumination_part() const
{
    return has_flag( VPFLAG_LIGHT ) ||
           has_flag( VPFLAG_CONE_LIGHT ) ||
           has_flag( VPFLAG_WIDE_CONE_LIGHT ) ||
           has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ||
           has_flag( VPFLAG_CIRCLE_LIGHT ) ||
           has_flag( VPFLAG_DOME_LIGHT ) ||
           has_flag( VPFLAG_AISLE_LIGHT ) ||
           has_flag( VPFLAG_ATOMIC_LIGHT );
}

bool vpart_info::suppresses_body_paint_tint() const
{
    if( paint_channel == vpart_paint_channel::none ) {
        return true;
    }
    if( paint_channel != vpart_paint_channel::auto_detect ) {
        return false;
    }
    return has_flag( VPFLAG_WINDOW ) ||
           has_flag( "WINDSHIELD" ) ||
           has_flag( VPFLAG_WHEEL ) ||
           is_illumination_part();
}

const std::set<std::string> &vpart_info::get_categories() const
{
    return this->categories;
}

// @returns true for "valid" gun items which can be mounted as vehicle turret
static bool mountable_gun_filter( const itype &guntype )
{
    static const std::vector<flag_id> bad_flags {
        flag_BIONIC_WEAPON,
        flag_NO_TURRET,
        flag_NO_UNWIELD,
        flag_PSEUDO,
        flag_RELOAD_AND_SHOOT,
        flag_STR_DRAW,
    };

    if( !guntype.gun || guntype.gunmod ) {
        return false;
    }

    return std::none_of( bad_flags.cbegin(), bad_flags.cend(), [&guntype]( const flag_id & flag ) {
        return guntype.has_flag( flag );
    } );
}

static bool ammo_restriction_has_phase( const std::map<ammotype, int> &ammo_restriction,
                                        phase_id phase )
{
    for( const std::pair<const ammotype, int> &res : ammo_restriction ) {
        if( res.first->default_ammotype()->phase == phase ) {
            return true;
        }
    }
    return false;
}

static bool items_accept_liquid_ammo( const cata::flat_set<itype_id> &items )
{
    for( const itype_id &item_id : items ) {
        for( const pocket_data &pkt : item_id.obj().pockets ) {
            if( ammo_restriction_has_phase( pkt.ammo_restriction, phase_id::LIQUID ) ) {
                return true;
            }
        }
    }
    return false;
}

static int max_battery_mag_drain( const pocket_data &pkt, int ammo_to_fire )
{
    int charges_used = 0;
    for( const itype_id &restricted_type : pkt.item_id_restriction ) {
        for( const pocket_data &maybe_mag : restricted_type.obj().pockets ) {
            if( maybe_mag.ammo_restriction.count( ammo_battery ) > 0 ) {
                charges_used = std::max( charges_used, ammo_to_fire );
            }
        }
    }
    return charges_used;
}

// @returns true if a gun accepts liquid directly, without a detachable fuel magazine.
static bool gun_uses_liquid_ammo( const itype &guntype )
{
    // Preserve detachable liquid tanks, while allowing an auxiliary battery
    // well on a gun whose fuel is held in its integral magazine pocket.
    for( const pocket_data &pkt : guntype.pockets ) {
        if( pkt.type == pocket_type::MAGAZINE_WELL &&
            items_accept_liquid_ammo( pkt.item_id_restriction ) ) {
            return false;
        }
    }
    for( const ammotype &at : guntype.gun->ammo ) {
        if( at->default_ammotype()->phase == phase_id::LIQUID ) {
            return true;
        }
    }
    for( const pocket_data &pkt : guntype.pockets ) {
        if( pkt.type == pocket_type::MAGAZINE &&
            ammo_restriction_has_phase( pkt.ammo_restriction, phase_id::LIQUID ) ) {
            return true;
        }
        if( items_accept_liquid_ammo( pkt.item_id_restriction ) ) {
            return true;
        }
    }
    return false;
}

// @returns Amount of battery drained on default gunmode if itype uses magwell+mag with battery ammo
static int gun_battery_mags_drain( const itype &guntype )
{
    int charges_used = 0;
    for( const pocket_data &maybe_mag_well : guntype.pockets ) {
        charges_used = std::max(
                           charges_used,
                           max_battery_mag_drain( maybe_mag_well, guntype.gun->ammo_to_fire ) );
    }
    if( guntype.gun->energy_drain > 0_kJ && charges_used > 0 ) {
        debugmsg( "%s uses both energy and battery magazines", guntype.nname( 1 ) );
    }
    return charges_used;
}

static std::string get_looks_like( const vpart_info &vpi, const itype &it )
{
    static const auto has_light_ammo = []( const std::set<ammotype> &ats ) {
        for( const ammotype &at : ats ) {
            if( !at->default_ammotype() ) {
                continue;
            }
            const units::mass at_weight = at->default_ammotype()->weight;
            if( 15_gram > at_weight && at_weight > 3_gram ) {
                return true; // detects g80 and coil gun
            }
        }
        return false;
    };

    if( it.gun->energy_drain > 0_kJ && has_light_ammo( it.gun->ammo ) ) {
        return "mounted_hk_g80"; // railguns
    } else if( vpi.has_flag( "USE_BATTERIES" ) || it.gun->energy_drain > 0_kJ ) {
        return "laser_rifle"; // generic energy weapons
    } else if( vpi.has_flag( "USE_TANKS" ) ) {
        return "watercannon"; // liquid sprayers (flamethrower, foam gun etc)
    } else if( it.gun->skill_used == skill_launcher ) {
        return "tow_launcher"; // launchers
    } else {
        return "m249"; // machine guns and also default for any unknown
    }
}

void vehicles::parts::finalize()
{
    vpart_info_factory.finalize();

    for( const itype *const item : Item_factory::find( mountable_gun_filter ) ) {
        vpart_info new_part = *vpart_turret_generic; // copy from generic
        const itype_id item_id = item->get_id();

        new_part.id = vpart_id( "turret_" + item_id.str() );
        new_part.base_item = item_id;
        new_part.description = item->description;
        new_part.color = item->color;

        // calculate requirements for install/removal by gross estimate
        int primary_req = 3; // 3 in whatever gun's skill is set to
        int mechanics_req = 3 + static_cast<int>( item->weight / 10_kilogram );
        int electronics_req = 0; // calculated below

        // if turret base item is migrated-from or blacklisted hide it from install menu
        if( item_id != item_controller->migrate_id( item_id ) ||
            item_is_blacklisted( item->get_id() ) ) {
            new_part.set_flag( "NO_INSTALL_HIDDEN" );
        }

        if( gun_uses_liquid_ammo( *item ) ) {
            new_part.set_flag( "USE_TANKS" );
            // +1 mechanics level for liquid plumbing
            mechanics_req++;
        }

        const int battery_mags_drain = gun_battery_mags_drain( *item );
        if( battery_mags_drain ) {
            // USE_BATTERIES for afs cartridge-like batteries
            new_part.set_flag( "USE_BATTERIES" );
            // +1 electronics level per 15 battery charges used for electric plumbing
            electronics_req += static_cast<int>( std::ceil( battery_mags_drain / 15.0 ) );
        }

        // make part foldable for pistols and SMGs
        bool is_foldable = item->qualities.count( qual_PISTOL ) > 0 ||
                           item->qualities.count( qual_SMG ) > 0;
        if( is_foldable ) {
            new_part.folded_volume = item->volume;
        }

        // override install requirements
        std::vector<std::vector<tool_comp>> tools;
        std::vector<std::vector<quality_requirement>> qualities;
        std::vector<std::vector<item_comp>> components = { { { new_part.base_item, 1 } } };
        requirement_data ins( tools, qualities, components );

        const requirement_id ins_id( std::string( "inline_vehins_base_" ) + new_part.id.str() );
        requirement_data::save_requirement( ins, ins_id );
        new_part.set_install_requirements( { {ins_id, 1} } );

        // cap all skills at 8
        primary_req = std::min( 8, primary_req );
        mechanics_req = std::min( 8, mechanics_req );
        electronics_req = std::min( 8, electronics_req );

        new_part.install_skills.emplace( item->gun->skill_used, primary_req );
        new_part.removal_skills.emplace( item->gun->skill_used, primary_req / 2 );

        new_part.install_skills.emplace( "mechanics", mechanics_req );
        new_part.removal_skills.emplace( "mechanics", mechanics_req / 2 );

        if( electronics_req > 0 ) {
            new_part.install_skills.emplace( "electronics", electronics_req );
            new_part.removal_skills.emplace( "electronics", electronics_req / 2 );
        }

        int difficulty = primary_req + mechanics_req + electronics_req * 2;
        time_duration install_time = 10_minutes * difficulty;
        time_duration removal_time = 10_minutes * difficulty / 2;

        new_part.install_moves = install_time;
        new_part.removal_moves = removal_time;

        new_part.looks_like = get_looks_like( new_part, *item );

        vpart_info_factory.insert( new_part );
    }

    // hide the generic turret prototype
    vpart_info &vpi_turret_generic = const_cast<vpart_info &>( *vpart_turret_generic );
    vpi_turret_generic.set_flag( "NO_INSTALL_HIDDEN" );
}

static void finalize_vpart_hardness(
    int &hardness, const std::optional<vpslot_shell> &shell_info,
    const std::unordered_map<damage_type_id, float> &damage_reduction, int durability )
{
    if( hardness > 0 ) {
        return;
    }
    if( shell_info ) {
        hardness = shell_info->hardness;
        return;
    }
    float bash_dr = 0.0f;
    const auto bash_it = damage_reduction.find( damage_bash );
    if( bash_it != damage_reduction.end() ) {
        bash_dr = bash_it->second;
    }
    hardness = std::clamp( static_cast<int>( std::lround( bash_dr + durability / 35.0 ) ), 2, 100 );
}

void vpart_info::finalize()
{
    if( default_tint_color_string ) {
        default_tint_color = RGBColor::try_parse( *default_tint_color_string );
        if( !default_tint_color ) {
            debugmsg( "Invalid default_tint_color '%s' on vehicle part '%s'",
                      *default_tint_color_string, id.str() );
        }
    }

    if( engine_info && engine_info->fuel_opts.empty() && !fuel_type.is_null() ) {
        engine_info->fuel_opts.push_back( fuel_type );
    }

    for( const std::string &flag : get_flags() ) {
        auto b = vpart_bitflag_map.find( flag );
        if( b != vpart_bitflag_map.end() ) {
            set_flag( flag ); // refresh bitflags field
        }
    }

    if( has_flag( VPFLAG_APPLIANCE ) ) {
        // force all appliances' location field to "structure"
        // dragging code currently checks this for considering collisions
        location = vpart_location_structure;
    }

    finalize_damage_map( damage_reduction );
    finalize_vpart_hardness( hardness, shell_info, damage_reduction, durability );

    std::set<std::pair<itype_id, int>> &pt = pseudo_tools;
    for( auto it = pt.begin(); it != pt.end(); /* blank */ ) {
        const itype_id &tool = it->first;
        if( !tool.is_valid() ) {
            debugmsg( "invalid pseudo tool itype_id '%s' on '%s'", tool.str(), id.str() );
            pt.erase( it++ );
        } else {
            ++it;
        }
    }
    if( toolkit_info.has_value() ) {
        std::set<itype_id> &pt = toolkit_info->allowed_types;
        for( auto it = pt.begin(); it != pt.end(); /* blank */ ) {
            if( !it->is_valid() ) {
                debugmsg( "invalid itype_id '%s' on 'allowed_tools' of vpart '%s'", it->str(), id.str() );
                pt.erase( it++ );
            } else {
                ++it;
            }
        }
    }

    // generate variant bases (cosmetic only feature for tilesets)
    std::vector<vpart_variant> new_variants;
    for( const auto &[base_id, base_label] : variants_bases ) {
        for( const auto &[vvid, vv] : variants ) {
            vpart_variant vv_copy = vv;
            vv_copy.id = vv_copy.id.empty() ? base_id : base_id + "_" + vv_copy.id;
            vv_copy.label_ = vv_copy.label_.empty() ? base_label : base_label + " " + vv_copy.label_;
            new_variants.emplace_back( vv_copy );
        }
    }
    for( const vpart_variant &vv : new_variants ) {
        variants[vv.id] = vv;
    }
    if( variants.empty() ) {
        debugmsg( "vehicle part %s defines no variants", id.str() );
        vpart_variant vv;
        vv.id.clear();
        vv.label_ = "Default";
        vv.symbols.fill( '?' );
        vv.symbols_broken.fill( '?' );
        variants.emplace( vv.id, vv );
        variant_default = vv.id;
        first_loaded_variant = vv.id;
    }
    if( variants.count( variant_default ) == 0 ) {
        if( first_loaded_variant && variants.count( *first_loaded_variant ) > 0 ) {
            variant_default = *first_loaded_variant;
        } else if( variants.count( "" ) > 0 ) {
            variant_default = "";
        } else {
            variant_default = variants.begin()->first;
        }
    }

    // add the base item to the installation requirements
    // TODO: support multiple/alternative base items
    requirement_data ins;
    ins.components.push_back( { { { base_item, 1 } } } );

    const requirement_id ins_id( std::string( "inline_vehins_base_" ) + id.str() );
    requirement_data::save_requirement( ins, ins_id );
    install_reqs.emplace_back( ins_id, 1 );

    if( removal_moves < 0_seconds ) {
        removal_moves = install_moves / 2;
    }

    if( !item::type_is_defined( fuel_type ) ) {
        debugmsg( "vehicle part %s uses undefined fuel %s", id.c_str(), base_item.c_str() );
        fuel_type = itype_id::NULL_ID();
    }
    if( !fuel_type.is_null() ) {
        const item base_item_as_container( base_item, calendar::turn_zero );
        const item fuel_containee( fuel_type, calendar::turn_zero );
        if( !ccb::domains::items::is_fuel( fuel_containee ) &&
            !ccb::domains::items::can_contain( base_item_as_container,  fuel_containee ).success() ) {
            // HACK: Tanks are allowed to specify non-fuel "fuel",
            // because currently legacy blazemod uses it as a hack to restrict content types
            debugmsg( "non-tank vehicle part %s uses non-fuel item %s as fuel, setting to null",
                      id.c_str(), fuel_type.c_str() );
            fuel_type = itype_id::NULL_ID();
        }
    }
}

void vehicles::parts::reset()
{
    vpart_info_factory.reset();
}

const std::vector<vpart_info> &vehicles::parts::get_all()
{
    return vpart_info_factory.get_all();
}
