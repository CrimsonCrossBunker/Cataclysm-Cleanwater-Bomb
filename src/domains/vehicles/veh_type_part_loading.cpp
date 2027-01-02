#include "domains/vehicles/veh_type.h"

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/map/lightmap.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cstddef>
#include <unordered_map>

#include "domains/items/ammo.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/catacharset.h"
#include "domains/vehicles/veh_type_internal.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/output_text.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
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
std::map<vpart_id, vpart_migration> vpart_migrations;
std::vector<vpart_category> vpart_categories_all;
} // namespace

static void parse_vp_reqs( const JsonObject &obj, const vpart_id &id, const std::string &key,
                           std::vector<std::pair<requirement_id, int>> &reqs,
                           std::map<skill_id, int> &skills, time_duration &time )
{

    if( !obj.has_object( key ) ) {
        return;
    }
    JsonObject src = obj.get_object( key );

    optional( src, false, "skills", skills, weighted_string_id_reader<skill_id, int> { std::nullopt } );

    optional( src, false, "time", time, time );

    // FIXME: generic typed reader for requirements
    if( src.has_string( "using" ) ) {
        reqs = { { requirement_id( src.get_string( "using" ) ), 1 } };
    } else if( src.has_array( "using" ) ) {
        reqs.clear();
        for( JsonArray cur : src.get_array( "using" ) ) {
            reqs.emplace_back( requirement_id( cur.get_string( 0 ) ), cur.get_int( 1 ) );
        }
    } else {
        reqs.clear();
        // Construct a requirement to capture "components", "qualities", and
        // "tools" that might be listed.
        // NOLINTNEXTLINE(cata-translate-string-literal)
        const requirement_id req_id( string_format( "inline_%s_%s", key.c_str(), id.c_str() ) );
        requirement_data::load_requirement( src, req_id );
        reqs.emplace_back( req_id, 1 );
    }
}

void vp_control_req::deserialize( const JsonObject &jo )
{
    optional( jo, false, "skills", skills, weighted_string_id_reader<skill_id, int> { std::nullopt} );
    optional( jo, false, "proficiencies", proficiencies, string_id_reader<proficiency> {} );
}

namespace
{

void load_vpart_sub_size( const JsonObject &jo, point &sub_size )
{
    if( !jo.has_array( "sub_size" ) ) {
        return;
    }
    JsonArray sarr = jo.get_array( "sub_size" );
    if( sarr.size() != 2 ) {
        jo.throw_error_at( "sub_size",
                           "sub_size must be a 2-element array [length, width] in 0.125-tile units" );
    }
    sub_size.x = std::max( 1, sarr.get_int( 0 ) );
    sub_size.y = std::max( 1, sarr.get_int( 1 ) );
}

void load_vpart_paint_channel( const JsonObject &jo, vpart_paint_channel &channel )
{
    if( !jo.has_string( "paint_channel" ) ) {
        return;
    }
    const std::string str = jo.get_string( "paint_channel" );
    if( str == "auto_detect" || str == "auto" ) {
        channel = vpart_paint_channel::auto_detect;
    } else if( str == "none" ) {
        channel = vpart_paint_channel::none;
    } else if( str == "body_primary" ) {
        channel = vpart_paint_channel::body_primary;
    } else if( str == "body_secondary" ) {
        channel = vpart_paint_channel::body_secondary;
    } else if( str == "trim" ) {
        channel = vpart_paint_channel::trim;
    } else if( str == "interior" ) {
        channel = vpart_paint_channel::interior;
    } else if( str == "wood" ) {
        channel = vpart_paint_channel::wood;
    } else if( str == "canvas" ) {
        channel = vpart_paint_channel::canvas;
    } else {
        jo.throw_error_at( "paint_channel",
                           string_format( "unknown vehicle part paint_channel '%s'", str ) );
    }
}

void load_vpart_type_slots( vpart_info &vpi, const JsonObject &jo, bool was_loaded )
{
    if( vpi.has_flag( "ENGINE" ) ) {
        if( !vpi.engine_info ) {
            vpi.engine_info.emplace();
        }
        vpi.engine_info->deserialize( jo );
    }

    if( jo.has_object( "transmission" ) ) {
        if( !vpi.transmission_info ) {
            vpi.transmission_info.emplace();
        }
        vpi.transmission_info->deserialize( jo.get_object( "transmission" ) );
    }

    if( vpi.has_flag( "WHEEL" ) ) {
        if( !vpi.wheel_info ) {
            vpi.wheel_info.emplace();
        }
        vpi.wheel_info->deserialize( jo );
    }

    if( vpi.has_flag( "ROTOR" ) ) {
        if( !vpi.rotor_info ) {
            vpi.rotor_info.emplace();
        }
        vpi.rotor_info->deserialize( jo );
    }

    if( vpi.has_flag( "PROPELLER" ) ) {
        if( !vpi.propeller_info ) {
            vpi.propeller_info.emplace();
        }
        vpi.propeller_info->deserialize( jo );
    }

    if( vpi.has_flag( "BALLOON" ) ) {
        if( !vpi.balloon_info ) {
            vpi.balloon_info.emplace();
        }
        vpi.balloon_info->deserialize( jo );
    }

    if( vpi.has_flag( "LADDER" ) ) {
        if( !vpi.ladder_info ) {
            vpi.ladder_info.emplace();
        }
        optional( jo, was_loaded, "length", vpi.ladder_info->length, 0 );
    }

    if( jo.has_member( "shell" ) ) {
        if( !vpi.shell_info ) {
            vpi.shell_info.emplace();
        }
        vpi.shell_info->deserialize( jo.get_object( "shell" ) );
        vpi.set_flag( "VEHICLE_SHELL" );
    } else if( vpi.has_flag( "VEHICLE_SHELL" ) && !vpi.shell_info ) {
        vpi.shell_info.emplace();
    }

    if( vpi.has_flag( "WORKBENCH" ) ) {
        mandatory( jo, was_loaded, "workbench", vpi.workbench_info );
    }

    if( vpi.has_flag( "VEH_TOOLS" ) ) {
        if( !vpi.toolkit_info ) {
            vpi.toolkit_info.emplace();
        }
        vpi.toolkit_info->deserialize( jo );
    }

    if( vpi.has_flag( "TRANSFORM_TERRAIN" ) || vpi.has_flag( "CRASH_TERRAIN_AROUND" ) ) {
        if( !vpi.transform_terrain_info ) {
            vpi.transform_terrain_info.emplace();
        }
        mandatory( jo, was_loaded, "transform_terrain", vpi.transform_terrain_info );
    }
}

} // namespace

void vpart_info::load_variants_and_tools( const JsonObject &jo )
{
    if( jo.has_array( "variants" ) ) {
        variants.clear();
        variant_default.clear();
        first_loaded_variant.reset();
        for( const JsonObject jo_variant : jo.get_array( "variants" ) ) {
            vpart_variant v;
            v.load( jo_variant, true );
            if( !first_loaded_variant ) {
                first_loaded_variant = v.id;
                variant_default = v.id;
            }
            variants[v.id] = v;
        }
    }
    if( jo.has_string( "variant_default" ) ) {
        variant_default = jo.get_string( "variant_default" );
    }

    if( jo.has_array( "variants_bases" ) ) {
        variants_bases.clear();
        for( const JsonObject base_jo : jo.get_array( "variants_bases" ) ) {
            variants_bases.emplace_back( base_jo.get_string( "id" ),
                                         base_jo.get_string( "label" ) );
        }
    }

    JsonArray tools = jo.get_array( "pseudo_tools" );
    if( !tools.empty() ) {
        pseudo_tools.clear();
        while( tools.has_more() ) {
            const JsonObject tooldef = tools.next_object();
            const itype_id tool_id( tooldef.get_string( "id" ) );
            const std::string hotkey_str = tooldef.has_string( "hotkey" ) ? tooldef.get_string( "hotkey" ) : "";
            const int hotkey = hotkey_str.empty() ? -1 : static_cast<int>( hotkey_str[0] );
            if( !pseudo_tools.insert( { tool_id, hotkey } ).second ) {
                debugmsg( "Insert failed on %s to %s's tools, duplicate?", tool_id.str(), id.str() );
            }
        }
    }
}

void vpart_info::load( const JsonObject &jo, const std::string_view src )
{
    optional( jo, was_loaded, "name", name_ );
    optional( jo, was_loaded, "item", base_item );
    optional( jo, was_loaded, "remove_as", removed_item );
    optional( jo, was_loaded, "location", location );
    optional( jo, was_loaded, "durability", durability, 0 );
    optional( jo, was_loaded, "hardness", hardness, 0 );
    load_vpart_sub_size( jo, sub_size );
    load_vpart_paint_channel( jo, paint_channel );
    optional( jo, was_loaded, "damage_modifier", dmg_mod, 100 );
    optional( jo, was_loaded, "energy_consumption", energy_consumption, 0_W );
    optional( jo, was_loaded, "power", power, 0_W );
    optional( jo, was_loaded, "epower", epower, 0_W );
    optional( jo, was_loaded, "emissions", emissions, string_id_reader<emit> {} );
    optional( jo, was_loaded, "exhaust", exhaust, string_id_reader<emit> {} );
    optional( jo, was_loaded, "fuel_type", fuel_type, itype_id::NULL_ID() );
    optional( jo, was_loaded, "default_ammo", default_ammo, itype_id::NULL_ID() );
    optional( jo, was_loaded, "folded_volume", folded_volume, std::nullopt );
    optional( jo, was_loaded, "size", size, 0_ml );
    optional( jo, was_loaded, "cargo_passable_size", cargo_passable_size, std::nullopt );
    optional( jo, was_loaded, "bonus", bonus, 0 );
    if( jo.has_array( "light_color" ) ) {
        JsonArray jarr = jo.get_array( "light_color" );
        light_color.r = jarr.get_int( 0 ) / 255.0f;
        light_color.g = jarr.get_int( 1 ) / 255.0f;
        light_color.b = jarr.get_int( 2 ) / 255.0f;
    }
    optional( jo, was_loaded, "cargo_weight_modifier", cargo_weight_modifier, 100 );
    optional( jo, was_loaded, "cargo_spoil_multiplier", cargo_spoil_multiplier, 100 );
    optional( jo, was_loaded, "categories", categories, string_reader{} );
    optional( jo, was_loaded, "flags", flags, string_reader{} );
    optional( jo, was_loaded, "description", description );
    optional( jo, was_loaded, "color", color, nc_color_reader{}, c_light_gray );
    optional( jo, was_loaded, "broken_color", color_broken, nc_color_reader{}, c_light_gray );
    if( jo.has_member( "default_tint_color" ) ) {
        default_tint_color_string = jo.get_string( "default_tint_color" );
    }
    optional( jo, was_loaded, "comfort", comfort, 0 );
    optional( jo, was_loaded, "floor_bedding_warmth", floor_bedding_warmth, 0_C_delta );
    optional( jo, was_loaded, "bonus_fire_warmth_feet", bonus_fire_warmth_feet, 0.6_C_delta );

    int enchant_num = 0;
    for( JsonValue jv : jo.get_array( "enchantments" ) ) {
        std::string enchant_name = "INLINE_ENCH_" + name_ + "_" + std::to_string( enchant_num++ );
        enchantments.push_back( enchantment::load_inline_enchantment( jv, src, enchant_name ) );
    }

    load_variants_and_tools( jo );

    if( jo.has_member( "requirements" ) ) {
        JsonObject reqs = jo.get_object( "requirements" );

        parse_vp_reqs( reqs, id, "install", install_reqs, install_skills, install_moves );
        parse_vp_reqs( reqs, id, "removal", removal_reqs, removal_skills, removal_moves );
        parse_vp_reqs( reqs, id, "repair",  repair_reqs,  repair_skills, repair_moves );
    }

    if( jo.has_member( "control_requirements" ) ) {
        JsonObject reqs = jo.get_object( "control_requirements" );

        optional( reqs, false, "air", control_air );
        optional( reqs, false, "land", control_land );
    }

    optional( jo, was_loaded, "looks_like", looks_like, looks_like );

    if( jo.has_member( "breaks_into" ) ) {
        breaks_into_group = item_group::load_item_group(
                                jo.get_member( "breaks_into" ), "collection", "breaks_into for vpart " + id.str() );
    }

    optional( jo, was_loaded, "qualities", qualities, weighted_string_id_reader<quality_id, int> {std::nullopt} );
    optional( jo, was_loaded, "folding_tools", folding_tools, string_id_reader<itype> {} );
    optional( jo, was_loaded, "unfolding_tools", unfolding_tools, string_id_reader<itype> {} );
    optional( jo, was_loaded, "folding_time", folding_time, 10_seconds );
    optional( jo, was_loaded, "unfolding_time", unfolding_time, 10_seconds );

    if( jo.has_member( "damage_reduction" ) ) {
        JsonObject dred = jo.get_object( "damage_reduction" );
        damage_reduction = load_damage_map( dred );
    }

    load_vpart_type_slots( *this, jo, was_loaded );
}



void vpslot_workbench::deserialize( const JsonObject &jo )
{
    optional( jo, false, "multiplier", multiplier, 1.f );
    optional( jo, false, "mass", allowed_mass, 0_gram );
    optional( jo, false, "volume", allowed_volume, 0_ml );
}

void vpslot_toolkit::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "allowed_tools", allowed_types, string_id_reader<itype> {} );

    was_loaded = true;
}

void vpslot_terrain_transform::deserialize( const JsonObject &jo )
{
    optional( jo, false, "pre_flags", pre_flags, {} );
    optional( jo, false, "post_terrain", post_terrain );
    optional( jo, false, "post_furniture", post_furniture );
    if( jo.has_string( "post_field" ) ) {
        mandatory( jo, false, "post_field", post_field );
        mandatory( jo, false, "post_field_intensity", post_field_intensity );
        mandatory( jo, false, "post_field_age", post_field_age );
    }
}

std::string vpart_variant::get_label() const
{
    return to_translation( "vpart_variants", label_ ).translated();
}

char32_t vpart_variant::get_symbol( units::angle direction, bool is_broken ) const
{
    const int dir8 = angle_to_dir8( direction );
    return is_broken ? symbols_broken[dir8] : symbols[dir8];
}

static int utf32_to_ncurses_ACS( char32_t sym )
{
    switch( sym ) {
        // *INDENT-OFF*
        case 0x2500: return LINE_OXOX; // horizontal line
        case 0x2501: return '=';       // horizontal line (heavy) no acs equivalent
        case 0x2502: return LINE_XOXO; // vertical line
        case 0x2503: return 'H';       // vertical line (heavy) no acs equivalent
        case 0x253C: return LINE_XXXX; // cross/plus
        case 0x250C: return LINE_OXXO; // upper left corner
        case 0x2510: return LINE_OOXX; // upper right corner
        case 0x2518: return LINE_XOOX; // lower right corner
        case 0x2514: return LINE_XXOO; // lower left corner
        default:     return static_cast<int>(sym);
        // *INDENT-ON*
    }
}

int vpart_variant::get_symbol_curses( units::angle direction, bool is_broken ) const
{
    return get_symbol_curses( get_symbol( direction, is_broken ) );
}

int vpart_variant::get_symbol_curses( char32_t sym )
{
    return utf32_to_ncurses_ACS( sym );
}

void vpart_variant::load( const JsonObject &jo, bool was_loaded )
{
    optional( jo, was_loaded, "id", id, "" );
    optional( jo, was_loaded, "label", label_ );
    const auto symbol_read = [&]( std::array<char32_t, 8> &dst, const std::string & member ) {
        if( jo.has_string( member ) ) {
            const std::vector<std::string> symbols = utf8_display_split( jo.get_string( member ) );
            if( symbols.size() == 1 ) {
                dst.fill( UTF8_getch( jo.get_string( member ) ) );
            } else if( symbols.size() == 8 ) {
                for( size_t i = 0; i < 8; i++ ) {
                    dst[i] = UTF8_getch( symbols[i] );
                }
                return;
            } else {
                dst.fill( '?' );
                jo.throw_error_at( "symbols",
                                   string_format( "'%s' must be string with 1 or 8 characters", member ) );
            }
        } else {
            dst.fill( '?' );
            jo.throw_error( string_format( "'%s' is missing", member ) );
        }
    };
    symbol_read( symbols, "symbols" );
    symbol_read( symbols_broken, "symbols_broken" );
    if( jo.has_array( "sub_size" ) ) {
        point variant_sz;
        load_vpart_sub_size( jo, variant_sz );
        sub_size = variant_sz;
    }
    optional( jo, was_loaded, "swap_axes", swap_axes, false );
}

const std::vector<vpart_category> &vpart_category::all()
{
    return vpart_categories_all;
}

const vpart_category *ccb::domains::registries::vehicle_part_category_registry_find(
    const std::string &id )
{
    const auto found = std::find_if( vpart_categories_all.begin(), vpart_categories_all.end(),
    [&id]( const vpart_category & value ) {
        return value.get_id() == id;
    } );
    return found == vpart_categories_all.end() ? nullptr : &*found;
}

int ccb::domains::registries::vehicle_part_category_priority(
    const vpart_category &category )
{
    return category.priority_;
}

void ccb::domains::registries::vehicle_part_category_registry_set(
    const vpart_category &value )
{
    const auto found = std::find_if( vpart_categories_all.begin(), vpart_categories_all.end(),
    [&value]( const vpart_category & existing ) {
        return existing.get_id() == value.get_id();
    } );
    if( found == vpart_categories_all.end() ) {
        vpart_categories_all.push_back( value );
    } else {
        *found = value;
    }
}

void ccb::domains::registries::vehicle_part_category_registry_erase(
    const std::string &id )
{
    vpart_categories_all.erase(
        std::remove_if( vpart_categories_all.begin(), vpart_categories_all.end(),
    [&id]( const vpart_category & value ) {
        return value.get_id() == id;
    } ), vpart_categories_all.end() );
}

void ccb::domains::registries::vehicle_part_category_registry_finalize()
{
    vpart_category::finalize_all();
}

void vpart_category::load_all( const JsonObject &jo )
{
    vpart_category def;
    def.load( jo );
    vpart_categories_all.push_back( def );
}

void vpart_category::load( const JsonObject &jo )
{
    mandatory( jo, false, "id", id_ );
    mandatory( jo, false, "name", name_ );
    mandatory( jo, false, "short_name", short_name_ );
    mandatory( jo, false, "priority", priority_ );
}

void vpart_category::finalize_all()
{
    std::sort( vpart_categories_all.begin(), vpart_categories_all.end() );
}

void vpart_category::reset()
{
    vpart_categories_all.clear();
}

void vpart_migration::load( const JsonObject &jo )
{
    vpart_migration migration;
    mandatory( jo, false, "from", migration.part_id_old );
    mandatory( jo, false, "to", migration.part_id_new );
    optional( jo, false, "variant", migration.variant );
    optional( jo, false, "add_veh_tools", migration.add_veh_tools );
    vpart_migrations[ migration.part_id_old ] = migration;
}

void ccb::domains::registries::insert_platform_vpart_migration(
    const PlatformMigrationData &value )
{
    vpart_migration migration;
    migration.part_id_old = vpart_id( value.from_id );
    migration.part_id_new = vpart_id( value.to_id );
    vpart_migrations[ migration.part_id_old ] = migration;
}

void ccb::domains::registries::erase_platform_vpart_migration(
    const PlatformMigrationData &value )
{
    vpart_migrations.erase( vpart_id( value.from_id ) );
}

std::vector<std::pair<std::string, std::string>>
        ccb::domains::registries::vehicle_part_migration_snapshot()
{
    std::vector<std::pair<std::string, std::string>> result;
    result.reserve( vpart_migrations.size() );
    for( const auto &[from_id, migration] : vpart_migrations ) {
        result.emplace_back( from_id.str(), migration.part_id_new.str() );
    }
    return result;
}

void vpart_migration::reset()
{
    vpart_migrations.clear();
}

void vpart_migration::finalize()
{
    for( const auto &[from_id, migration] : vpart_migrations ) {
        if( !migration.add_veh_tools.empty() &&
            !migration.part_id_new->has_flag( "VEH_TOOLS" ) ) {
            debugmsg( "vpart migration from id '%s' specified 'add_veh_tools' but target id '%s' is not a VEH_TOOLS part",
                      from_id.str(), migration.part_id_new.str() );
        }
    }
}

void vpart_migration::check()
{
    for( const auto &[from_id, _] : vpart_migrations ) {
        const vpart_migration &vm = *find_migration( from_id );
        if( !vm.part_id_new.is_valid() ) {
            debugmsg( "vpart migration specifies invalid id '%s'", vm.part_id_new.str() );
            continue;
        }
        if( !vm.add_veh_tools.empty() && !vm.part_id_new->has_flag( "VEH_TOOLS" ) ) {
            debugmsg( "vpart migration from id '%s' specified 'add_veh_tools' but target id '%s' is not a VEH_TOOLS part",
                      from_id.str(), vm.part_id_new.str() );
        }
        if( vm.variant && vm.part_id_new->variants.count( vm.variant.value() ) <= 0 ) {
            debugmsg( "vpart migration chain from id '%s' to '%s' specifies invalid variant '%s'",
                      from_id.str(), vm.part_id_new.str(), vm.variant.value() );
        }
    }
}

const vpart_migration *vpart_migration::find_migration( const vpart_id &original )
{
    vpart_migration *migration = nullptr;
    vpart_id pid = original;

    // limit up to 10 migrations per vpart (guard in case of accidental loops)
    for( int i = 0; i < 10; i++ ) {
        const auto &migration_it = vpart_migrations.find( pid );
        if( migration_it == vpart_migrations.cend() ) {
            break;
        }
        pid = migration_it->second.part_id_new;
        migration = &migration_it->second;
    }

    return migration;
}
