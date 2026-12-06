#include "domains/items/item_source.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/iuse/iuse.h"
#include "domains/creatures/mounted_charge.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <unordered_set>
#include <variant>

#include "domains/items/ammo.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/systems/color.h"
#include "domains/map/coords_fwd.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "item.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_contents.h"
#include "domains/game/init.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "activities/remote_vehicle_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/character/vitamin.h"
#include "domains/systems/weighted_list.h"
#include "domains/items/item_core_internal.h"
#include "domains/items/item_pockets_ops.h"

static const itype_id itype_debug_backpack( "debug_backpack" );

std::unique_ptr<Item_factory> item_controller = std::make_unique<Item_factory>();
std::set<std::string> Item_factory::repair_actions = {};

template<>
const itype &itype_id::obj() const
{
    const itype *result = item_controller->find_template( *this );
    static const itype dummy{};
    return result ? *result : dummy;
}

/** @relates string_id */
template<>
bool itype_id::is_valid() const
{
    return item_controller->has_template( *this );
}

/** @relates string_id */
template<>
bool string_id<Item_spawn_data>::is_valid() const
{
    return item_controller->get_group( *this ) != nullptr;
}

Item_factory::~Item_factory() = default;

Item_factory::Item_factory() = default;

void conditional_name::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "type", type );
    optional( jo, was_loaded, "condition", condition );
    optional( jo, was_loaded, "value", value );
    name = translation( translation::plural_tag() );
    if( !jo.read( "name", name ) ) {
        jo.throw_error( "name unspecified for conditional name" );
    }
}

bool Item_factory::check_ammo_type( std::string &msg, const ammotype &ammo ) const
{
    if( ammo.is_null() ) {
        return false;
    }

    if( !ammo.is_valid() ) {
        msg += string_format( "ammo type %s is not known\n", ammo.c_str() );
        return false;
    }

    if( std::none_of( item_factory.get_all().begin(),
    item_factory.get_all().end(), [&ammo]( const itype & e ) {
    return e.ammo && e.ammo->type == ammo;
} ) ) {
        msg += string_format( "there is no actual ammo of type %s defined\n", ammo.c_str() );
        return false;
    }
    return true;
}

void Item_factory::check_definitions() const
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( nullptr ) );
    const auto check_ammo = [this]( std::string & msg, const ammotype & ammo ) {
        return check_ammo_type( msg, ammo );
    };

    for( const itype &elem : item_factory.get_all() ) {
        std::string msg;
        const itype *type = &elem;
        ccb::internal::item_core_split::check_itype_basic_and_armor( *this, type, msg );
        ccb::internal::item_core_split::check_itype_slots_and_links( *this, type, msg, check_ammo );
        if( msg.empty() ) {
            continue;
        }
        debugmsg( "warnings for type %s:\n%s", type->id.c_str(), msg );
    }
    for( const auto &e : migrations ) {
        for( const migration &m : e.second ) {
            if( !ccb::internal::item_core_split::template_list_contains( m.replace ) ) {
                debugmsg( "Invalid migration target: %s", m.replace.c_str() );
            }
            for( const migration::content &c : m.contents ) {
                if( !ccb::internal::item_core_split::template_list_contains( c.id ) ) {
                    debugmsg( "Invalid migration contents: %s", c.id.str() );
                }
            }
        }
    }
    std::unordered_set<std::string> consistency_cache;
    for( const auto &elem : m_template_groups ) {
        elem.second->check_consistency( true, &consistency_cache );
        ccb::sim::session::pump_input_events();
    }
}

const itype *Item_factory::add_runtime( const itype_id &id, translation name,
                                        translation description ) const
{
    itype *def = new itype();
    def->id = id;
    def->name = std::move( name );
    def->description = std::move( description );
    m_runtimes[ id ].reset( def );
    m_runtimes_dirty = true;
    // Clear armor_containers cache. It is probably not needed (added runtime will not be a container),
    // but as this almost never hapens and the cost is next to none, we can afford to be correct.
    armor_containers.clear();
    return def;
}

//Returns the template with the given identification tag
const itype *Item_factory::find_template( const itype_id &id ) const
{
    cata_assert( frozen );

    auto rt = m_runtimes.find( id );
    if( rt != m_runtimes.end() ) {
        return rt->second.get();
    }

    auto found = ccb::internal::item_core_split::find_template_list_const( id );
    if( found.has_value() ) {
        return &found->get();
    }

    //If we didn't find the item maybe it is a building instead!
    const recipe_id &making_id = recipe_id( id.c_str() );
    const bool oter_match = oter_str_id( id.c_str() ).is_valid();
    if( oter_match || ( making_id.is_valid() && making_id.obj().is_blueprint() ) ) {
        // oter match alone makes the outer condition true; guard the
        // making_id.obj() call so an invalid recipe id does not trigger
        // a spurious "invalid recipe id" debugmsg.
        translation desc;
        if( making_id.is_valid() ) {
            desc = making_id.obj().description;
        }
        return add_runtime( id, no_translation( string_format( "DEBUG: %s", id.c_str() ) ), desc );
    }

    debugmsg( "Missing item definition: %s", id.c_str() );
    return add_runtime( id, no_translation( string_format( "undefined-%s", id.c_str() ) ),
                        no_translation( string_format( "Missing item definition for %s.", id.c_str() ) ) );
}

Item_spawn_data *Item_factory::get_group( const item_group_id &group_tag )
{
    GroupMap::iterator group_iter = m_template_groups.find( group_tag );
    if( group_iter != m_template_groups.end() ) {
        return group_iter->second.get();
    }
    return nullptr;
}

void Item_factory::reset()
{
    clear();
    init();
}

void Item_factory::clear()
{
    m_template_groups.clear();
    armor_containers.clear();

    iuse_function_list.clear();

    m_runtimes.clear();
    m_runtimes_dirty = true;

    ccb::internal::item_core_split::clear_item_blacklist();

    tool_subtypes.clear();

    repair_tools.clear();
    gun_tools.clear();
    repair_actions.clear();

    migrated_ammo.clear();
    migrated_magazines.clear();
    migrations.clear();
    ccb::internal::item_core_split::pending_material_weight_adjustments().clear();

    frozen = false;
}

std::vector < item_group_id > Item_factory::get_all_group_names()
{
    std::vector < item_group_id > rval;
    for( GroupMap::value_type &group_pair : m_template_groups ) {
        rval.push_back( group_pair.first );
    }
    return rval;
}

bool Item_factory::has_template( const itype_id &id ) const
{
    return ccb::internal::item_core_split::template_list_contains( id ) || m_runtimes.count( id );
}

const std::vector < const itype * > &Item_factory::all() const
{
    cata_assert( frozen );
    // if (!m_runtimes_dirty) then runtimes haven't changed.
    // Since frozen == true, m_templates haven't changed either.
    if( m_runtimes_dirty ) {
        templates_all_cache.clear();
        templates_all_cache.reserve( item_factory.get_all().size() + m_runtimes.size() );

        for( const itype &e : item_factory.get_all() ) {
            if( m_runtimes.count( e.id ) == 0 ) {
                templates_all_cache.push_back( &e );
            }
        }
        for( const auto &e : m_runtimes ) {
            templates_all_cache.push_back( e.second.get() );
        }
        m_runtimes_dirty = false;
    }

    return templates_all_cache;
}

/** Find all templates matching the UnaryPredicate function */
std::vector < const itype * > Item_factory::find( const std::function < bool(
            const itype & ) > &func )
{
    std::vector < const itype * > res;

    const std::vector < const itype * > &opts = item_controller->all();

    std::copy_if( opts.begin(), opts.end(), std::back_inserter( res ),
    [&func]( const itype * e ) {
        return func( *e );
    } );

    return res;
}

std::pair < std::vector < item >::const_iterator, std::vector<item >::const_iterator >
Item_factory::get_armor_containers( units::volume min_volume ) const
{
    if( armor_containers.empty() ) {
        // Prepare armor_containers for contained_in cache.
        using item_volumes = std::tuple < item, units::volume >;
        std::vector < item_volumes > vols;
        for( const itype *ity : all() ) {
            if( item_is_blacklisted( ity->get_id() ) || ity->get_id() == itype_debug_backpack ) {
                continue;
            }
            item itm = item( ity );
            if( !itm.is_armor() ) {
                continue;
            }
            const units::volume vol = ccb::domains::items::get_biggest_pocket_capacity( itm );
            if( vol == 0_ml ) {
                continue;
            }
            vols.emplace_back( std::move( itm ), vol );
        }

        // Sort armor_containers based on the biggest pocket volume.
        std::sort( vols.begin(), vols.end(), []( const item_volumes & a, const item_volumes & b ) {
            return std::get < 1 > ( a ) < std::get < 1 > ( b );
        } );

        // Add them in ascending order.
        armor_containers.clear();
        volumes.clear();
        armor_containers.reserve( vols.size() );
        volumes.reserve( vols.size() );
        // TODO move the elements instead
        for( const item_volumes &iv : vols ) {
            armor_containers.emplace_back( std::get < 0 > ( iv ) );
            volumes.emplace_back( std::get < 1 > ( iv ) );
        }
    }

    // Iterator in volumes coresponds to iterator in armor_containers.
    // Binary find the first holster that has enough volume.
    return { armor_containers.begin() + static_cast < size_t >( lower_bound(
                volumes.begin(), volumes.end(), min_volume ) - volumes.begin() ),
             armor_containers.end()};
}

std::list < itype_id > Item_factory::subtype_replacement( const itype_id &base ) const
{
    std::list < itype_id > ret;
    ret.push_back( base );
    const auto replacements = tool_subtypes.find( base );
    if( replacements != tool_subtypes.end() ) {
        ret.insert( ret.end(), replacements->second.begin(), replacements->second.end() );
    }

    return ret;
}

void items::load( const JsonObject &jo, const std::string &src )
{
    item_controller->init();
    item_controller->get_generic_factory().load( jo, src );
}

void items::finalize_all()
{
    item_controller->get_generic_factory().finalize();
    item_controller->finalize();
}

void items::reset()
{
    item_controller->get_generic_factory().reset();
    // NOLINTNEXTLINE(readability-ambiguous-smartptr-reset-call) calls Item_factory::reset, not unique_ptr::reset
    item_controller->reset();
}

void items::check_consistency()
{
    //item_controller->get_generic_factory().check();
    item_controller->check_definitions();
}
