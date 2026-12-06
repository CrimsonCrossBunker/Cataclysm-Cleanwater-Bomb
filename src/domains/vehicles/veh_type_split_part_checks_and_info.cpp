#include "domains/vehicles/veh_type.h"

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/hsv_color.h"
#include "domains/map/lightmap.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <numeric>
#include <unordered_map>
#include <unordered_set>

#include "domains/items/ammo.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/catacharset.h"
#include "domains/vehicles/veh_type_split_internal.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/systems/wcwidth.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"

class emit;
class proficiency;

static const itype_id fuel_type_animal( "animal" );
static const quality_id qual_JACK( "JACK" );
static const quality_id qual_LIFT( "LIFT" );

void vehicles::parts::check()
{
    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        vpi.check();
    }
}

namespace
{

void check_vpart_cargo_and_dimensions( const vpart_info &vpi )
{
    if( vpi.durability <= 0 ) {
        debugmsg( "vehicle part %s has zero or negative durability", vpi.id.str() );
    }
    if( vpi.dmg_mod < 0 ) {
        debugmsg( "vehicle part %s has negative damage modifier", vpi.id.str() );
    }
    if( vpi.folded_volume && vpi.folded_volume.value() <= 0_ml ) {
        debugmsg( "vehicle part %s has folding part with zero or negative folded volume", vpi.id.str() );
    }
    if( !vpi.default_ammo.is_valid() ) {
        debugmsg( "vehicle part %s has undefined default ammo %s", vpi.id.str(), vpi.base_item.str() );
    }
    if( vpi.size != 0_ml ) {
        if( vpi.size < 0_ml ) {
            debugmsg( "vehicle part %s has negative size", vpi.id.str() );
        }
        if( !vpi.has_flag( "CARGO" ) ) {
            debugmsg( "vehicle part %s is not CARGO and cannot define size", vpi.id.str() );
        } else if( vpi.has_flag( "FLUIDTANK" ) ) {
            debugmsg( "vehicle part %s is FLUIDTANK and cannot define size; it's defined on part's base item",
                      vpi.id.str() );
        }
    }
    if( vpi.has_flag( "CARGO" ) && vpi.has_flag( "FLUIDTANK" ) ) {
        debugmsg( "vehicle part %s can't have both CARGO and FLUIDTANK flags at the same time",
                  vpi.id.str() );
    }
    if( vpi.has_flag( VPFLAG_CARGO_PASSABLE_BY_STORED ) && !vpi.cargo_passable_size ) {
        debugmsg( "vehicle part %s has CARGO_PASSABLE_BY_STORED flag but no cargo_passable_size",
                  vpi.id.str() );
    }
    if( vpi.has_flag( VPFLAG_CARGO_PASSABLE_BY_STORED ) && vpi.cargo_passable_size &&
        *vpi.cargo_passable_size > vpi.size ) {
        debugmsg( "vehicle part %s has cargo_passable_size %s greater than size %s", vpi.id.str(),
                  format_volume( *vpi.cargo_passable_size ), format_volume( vpi.size ) );
    }
    if( vpi.cargo_passable_size && *vpi.cargo_passable_size < 0_ml ) {
        debugmsg( "vehicle part %s has negative cargo_passable_size", vpi.id.str() );
    }
    if( !item::type_is_defined( vpi.base_item ) ) {
        debugmsg( "vehicle part %s uses undefined item %s", vpi.id.str(), vpi.base_item.str() );
    }
    if( vpi.has_flag( "TURRET" ) && !vpi.base_item->gun ) {
        debugmsg( "vehicle part %s has the TURRET flag, but is not made from a gun item", vpi.id.str() );
    }
}

void check_vpart_mechanics_and_power( const vpart_info &vpi )
{
    for( const emit_id &e : vpi.emissions ) {
        if( !e.is_valid() ) {
            debugmsg( "vehicle part %s has invalid emission %s was set", vpi.id.str(), e.str() );
        }
    }
    for( const emit_id &e : vpi.exhaust ) {
        if( !e.is_valid() ) {
            debugmsg( "vehicle part %s has invalid exhaust %s was set", vpi.id.str(), e.str() );
        }
    }

    if( vpi.has_flag( "WHEEL" ) && !vpi.base_item->wheel ) {
        debugmsg( "vehicle part %s has the WHEEL flag, but base item %s is not a wheel.  "
                  "THIS WILL CRASH!", vpi.id.str(), vpi.base_item.str() );
    }
    if( vpi.has_flag( "WHEEL" ) && !vpi.has_flag( "UNSTABLE_WHEEL" ) && !vpi.has_flag( "STABLE" ) ) {
        debugmsg( "Wheel '%s' lacks either 'UNSTABLE_WHEEL' or 'STABLE' flag.", vpi.id.str() );
    }
    if( vpi.has_flag( "UNSTABLE_WHEEL" ) && vpi.has_flag( "STABLE" ) ) {
        debugmsg( "Wheel '%s' cannot be both an 'UNSTABLE_WHEEL' and 'STABLE'.", vpi.id.str() );
    }

    for( const auto &[qual_id, qual_level] : vpi.qualities ) {
        if( !qual_id.is_valid() ) {
            debugmsg( "vehicle part %s has undefined tool quality %s", vpi.id.str(), qual_id.str() );
        }
    }
    if( vpi.has_flag( VPFLAG_ENABLED_DRAINS_EPOWER ) && vpi.epower == 0_W ) {
        debugmsg( "%s is set to drain epower, but has epower == 0", vpi.id.str() );
    }
    if( vpi.has_flag( VPFLAG_ENGINE ) ) {
        if( vpi.power != 0_W && vpi.fuel_type == fuel_type_animal ) {
            debugmsg( "engine part '%s' powered by '%s' can't define non-zero 'power'",
                      vpi.id.str(), vpi.fuel_type.str() );
        } else if( vpi.power == 0_W && vpi.fuel_type != fuel_type_animal ) {
            debugmsg( "engine part '%s' powered by '%s' must define non zero 'power'",
                      vpi.id.str(), vpi.fuel_type.str() );
        }
    }
    // Parts with non-zero epower must have a flag that affects epower usage
    static const std::vector<std::string> handled = {{
            "ENABLED_DRAINS_EPOWER", "SECURITY", "ENGINE",
            "ALTERNATOR", "SOLAR_PANEL", "POWER_TRANSFER",
            "REACTOR", "WIND_TURBINE", "WATER_WHEEL"
        }
    };
    if( vpi.epower != 0_W &&
    std::none_of( handled.begin(), handled.end(), [&vpi]( const std::string & flag ) {
    return vpi.has_flag( flag );
    } ) ) {
        const std::string warnings_are_good_docs = enumerate_as_string( handled );
        debugmsg( "%s has non-zero epower, but lacks a flag that would make it affect epower (one of %s)",
                  vpi.id.str(), warnings_are_good_docs );
    }
    if( vpi.base_item->pockets.size() > 4 ) {
        debugmsg( "Error: vehicle parts assume only one pocket.  Multiple pockets unsupported" );
    }
    for( const auto &dt : vpi.damage_reduction ) {
        if( !dt.first.is_valid() ) {
            debugmsg( "Invalid damage_reduction type \"%s\" for vehicle part %s", dt.first.c_str(),
                      vpi.id.c_str() );
        }
    }
    if( !!vpi.transform_terrain_info && !( vpi.transform_terrain_info->post_terrain ||
                                           vpi.transform_terrain_info->post_furniture ||
                                           vpi.transform_terrain_info->post_field ) ) {
        debugmsg( "transform_terrain_info must contain at least one of post_terrain, post_furniture and post_field for vehicle part %s",
                  vpi.id.c_str() );
    }
}

} // namespace

void vpart_info::check() const
{
    if( id.str().find( vehicles::variant_separator ) != std::string::npos ) {
        debugmsg( "vehicle part '%s' uses reserved character %c", id.str(), vehicles::variant_separator );
    }

    if( has_flag( VPFLAG_FLUIDTANK ) && cargo_spoil_multiplier > 100 ) {
        debugmsg( "vehicle part '%s' is a FLUIDTANK, cargo_spoil_multiplier above 100 has no effect",
                  id.str() );
    }

    for( const auto&[vid, vv] : variants ) {
        for( size_t i = 0; i < vv.symbols.size(); i++ ) {
            if( ( mk_wcwidth( vv.symbols[i] ) != 1 ) ||
                ( mk_wcwidth( vv.symbols_broken[i] ) != 1 ) ) {
                debugmsg( "vehicle part '%s' variant '%s' has symbol that is not 1 console cell wide",
                          id.str(), vid );
            }
        }
    }
    for( const auto &[skill_id, skill_level] : install_skills ) {
        if( !skill_id.is_valid() ) {
            debugmsg( "vehicle part %s has unknown install skill %s", id.str(), skill_id.str() );
        }
    }

    for( const auto &[skill_id, skill_level] : removal_skills ) {
        if( !skill_id.is_valid() ) {
            debugmsg( "vehicle part %s has unknown removal skill %s", id.str(), skill_id.str() );
        }
    }

    for( const auto &[skill_id, skill_level] : repair_skills ) {
        if( !skill_id.is_valid() ) {
            debugmsg( "vehicle part %s has unknown repair skill %s", id.str(), skill_id.str() );
        }
    }

    for( const auto &[req_id, req_amount] : install_reqs ) {
        if( !req_id.is_valid() || req_amount <= 0 ) {
            debugmsg( "vehicle part %s has unknown or incorrectly specified install requirements %s",
                      id.str(), req_id.str() );
        }
    }

    for( const auto &[req_id, req_amount] : removal_reqs ) {
        if( !( req_id.is_null() || req_id.is_valid() ) || req_amount < 0 ) {
            debugmsg( "vehicle part %s has unknown or incorrectly specified removal requirements %s",
                      id.str(), req_id.str() );
        }
    }

    for( const auto &[req_id, req_amount] : repair_reqs ) {
        if( !( req_id.is_null() || req_id.is_valid() ) || req_amount < 0 ) {
            debugmsg( "vehicle part %s has unknown or incorrectly specified repair requirements %s",
                      id.str(), req_id.str() );
        }
    }

    if( install_moves < 0_seconds ) {
        debugmsg( "vehicle part %s has negative installation time", id.str() );
    }

    if( removal_moves < 0_seconds ) {
        debugmsg( "vehicle part %s has negative removal time", id.str() );
    }

    if( !item_group::group_is_defined( breaks_into_group ) ) {
        debugmsg( "Vehicle part %s breaks into non-existent item group %s.",
                  id.str(), breaks_into_group.str() );
    }
    for( const std::string &flag : get_flags() ) {
        if( !json_flag::get( flag ) ) {
            debugmsg( "vehicle part %s has unknown flag %s", id.str(), flag );
        }
    }

    check_vpart_cargo_and_dimensions( *this );
    check_vpart_mechanics_and_power( *this );
}

std::string vpart_info::name() const
{
    std::string res = name_.translated();
    if( res.empty() ) {
        res = item::nname( base_item ); // fallback to base item's translation
    }
    if( has_flag( "TURRET" ) ) {
        res = string_format( pgettext( "mounted turret prefix", "mounted %s" ), res );
    }
    return res;
}

int vpart_info::format_description( std::string &msg, const nc_color &format_color,
                                    int width ) const
{
    int lines = 1;
    msg += _( "<color_white>Description</color>\n" );
    msg += "> <color_" + string_from_color( format_color ) + ">";

    std::string long_descrip;
    // handle appending text and double-whitespace
    const auto append_desc = [&long_descrip]( const std::string & text ) {
        if( text.empty() ) {
            return;
        }
        if( !long_descrip.empty() ) {
            long_descrip += _( "  " );
        }
        long_descrip += text;
    };

    append_desc( description.translated() );

    for( const std::string &flagid : flags ) {
        if( flagid == "ALARMCLOCK" || flagid == "WATCH" ) {
            continue;
        } else if( flagid == "ENABLED_DRAINS_EPOWER" ||
                   flagid == "ENGINE" ) { // ENGINEs get the same description
            if( epower < 0_W ) {
                append_desc( string_format( json_flag::get( "ENABLED_DRAINS_EPOWER" ).info(),
                                            -units::to_watt( epower ) ) );
            }
        } else if( flagid == "ALTERNATOR" ||
                   flagid == "SOLAR_PANEL" ||
                   flagid == "WATER_WHEEL" ||
                   flagid == "WIND_TURBINE" ) {
            append_desc( string_format( json_flag::get( flagid ).info(), units::to_watt( epower ) ) );
        } else {
            append_desc( json_flag::get( flagid ).info() );
        }
    }
    if( has_flag( VPFLAG_FLUIDTANK ) || cargo_spoil_multiplier != 100 ) {
        float spoil_multiplier = cargo_spoil_multiplier / 100.0f;
        if( has_flag( VPFLAG_FLUIDTANK ) ) {
            class::item base( base_item );
            for( item_pocket *const pocket : ccb::domains::items::get_container_pockets( base ) ) {
                spoil_multiplier = std::min( spoil_multiplier, pocket->spoil_multiplier() );
            }
        }
        if( spoil_multiplier != 1.0f ) {
            if( spoil_multiplier != 0.0f ) {
                const int percent = static_cast<int>( std::lround( spoil_multiplier * 100 ) );
                append_desc( string_format(
                                 _( "Stored items spoil at <neutral>%d%%</neutral> their original rate." ),
                                 percent ) );
            } else {
                append_desc( _( "Stored items <info>won't spoil</info>." ) );
            }
        }
    }
    if( has_flag( VPFLAG_CARGO_PASSABLE_BY_STORED ) && cargo_passable_size &&
        *cargo_passable_size < size ) {
        append_desc( string_format( _( "Becomes impassable when stored volume exceeds <info>%s</info>." ),
                                    format_volume( *cargo_passable_size ) ) );
    }
    if( has_flag( "TURRET" ) ) {
        class::item base( base_item );
        if( ccb::domains::items::ammo_required( base ) && !base.ammo_remaining( ) ) {
            itype_id default_ammo = ccb::domains::items::magazine_current( base ) ? ccb::domains::items::common_ammo_default( base ) : base.ammo_default();
            if( !default_ammo.is_null() ) {
                base.ammo_set( default_ammo );
            } else if( !ccb::domains::items::magazine_default( base ).is_null() ) {
                class::item tmp_mag( ccb::domains::items::magazine_default( base ) );
                tmp_mag.ammo_set( tmp_mag.ammo_default() );
                base.put_in( tmp_mag, pocket_type::MAGAZINE_WELL );
            }
        }
        long_descrip += string_format( _( "\nRange: %1$5d     Damage: %2$5.0f" ),
                                       ccb::domains::items::gun_range( base,  true ),
                                       ccb::domains::items::gun_damage( base ).total_damage() );
    }

    if( !get_pseudo_tools().empty() ) {
        append_desc( string_format( "\n%s<color_cyan>%s</color>", _( "Provides: " ),
        enumerate_as_string( get_pseudo_tools(), []( const std::pair<itype_id, int> &p ) {
            return p.first.obj().nname( 1 );
        } ) ) );
    }

    if( toolkit_info && !toolkit_info->allowed_types.empty() ) {
        append_desc( string_format( "\n%s<color_cyan>%s</color>", _( "Allows connecting: " ),
        enumerate_as_string( toolkit_info->allowed_types, []( const itype_id & it ) {
            return it->nname( 1 );
        } ) ) );
    }

    if( !long_descrip.empty() ) {
        const auto wrap_descrip = foldstring( long_descrip, width );
        msg += wrap_descrip[0];
        for( size_t i = 1; i < wrap_descrip.size(); i++ ) {
            msg += "\n  " + wrap_descrip[i];
        }
        msg += "</color>\n";
        lines += wrap_descrip.size();
    }

    // borrowed from item.cpp and adjusted
    for( const auto &qual : qualities ) {
        msg += string_format(
                   _( "Has level <color_cyan>%1$d %2$s</color> quality" ), qual.second, qual.first.obj().name );
        if( qual.first == qual_JACK || qual.first == qual_LIFT ) {
            msg += string_format( _( " and is rated at <color_cyan>%1$d %2$s</color>" ),
                                  static_cast<int>( convert_weight( lifting_quality_to_mass( qual.second ) ) ),
                                  weight_units() );
        }
        msg += ".\n";
        lines += 1;
    }
    return lines;
}

requirement_data vpart_info::install_requirements() const
{
    return requirement_data( install_reqs );
}

void vpart_info::set_install_requirements( const std::vector<std::pair<requirement_id, int>> &reqs )
{
    install_reqs = reqs;
}

requirement_data vpart_info::removal_requirements() const
{
    return requirement_data( removal_reqs );
}

requirement_data vpart_info::repair_requirements() const
{
    return requirement_data( repair_reqs );
}

bool vpart_info::is_repairable() const
{
    return !has_flag( "NO_REPAIR" ) && !repair_requirements().is_empty();
}

static time_duration scale_time( const std::map<skill_id, int> &sk, time_duration mv,
                                 const Character &you )
{
    if( sk.empty() ) {
        return mv;
    }

    const int lvl = std::accumulate( sk.begin(), sk.end(), 0, [&you]( int lhs,
    const std::pair<skill_id, int> &rhs ) {
        return lhs + std::max( std::min( static_cast<int>( you.get_skill_level( rhs.first ) ),
                                         MAX_SKILL ) - rhs.second, 0 );
    } );
    // 10% per excess level (reduced proportionally if >1 skill required) with max 50% reduction
    // 10% reduction per assisting Character
    const int helpersize = ccb::domains::character::get_num_crafting_helpers( you,  3 );
    return mv * ( 1.0 - std::min( static_cast<double>( lvl ) / sk.size() / 10.0,
                                  0.5 ) ) * ( 1 - ( helpersize / 10.0 ) );
}

time_duration vpart_info::install_time( const Character &you ) const
{
    return scale_time( install_skills, install_moves, you );
}

time_duration vpart_info::removal_time( const Character &you ) const
{
    return scale_time( removal_skills, removal_moves, you );
}

time_duration vpart_info::repair_time( const Character &you ) const
{
    return scale_time( repair_skills, repair_moves, you );
}

bool vpart_info::has_category( const std::string &category ) const
{
    return this->categories.find( category ) != this->categories.end();
}

std::set<std::pair<itype_id, int>> vpart_info::get_pseudo_tools() const
{
    return pseudo_tools;
}

std::vector<itype_id> vpart_info::get_folding_tools() const
{
    return folding_tools;
}

std::vector<itype_id> vpart_info::get_unfolding_tools() const
{
    return unfolding_tools;
}

time_duration vpart_info::get_folding_time() const
{
    return folding_time;
}

time_duration vpart_info::get_unfolding_time() const
{
    return unfolding_time;
}

bool vpart_info::has_control_req() const
{
    return !control_air.proficiencies.empty() || !control_air.skills.empty() ||
           !control_land.proficiencies.empty() || !control_land.skills.empty();
}
