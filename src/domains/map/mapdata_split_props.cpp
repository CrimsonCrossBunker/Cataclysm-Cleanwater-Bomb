#include "domains/map/mapdata.h"

#include "domains/systems/clone_ptr.h"
#include "domains/map/coords_fwd.h"
#include "domains/systems/enum_bitset.h"
#include "domains/map/lightmap.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include <algorithm>
#include <exception>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <utility>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/map/mapdata_split_internal.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/iexamine/iexamine_actors.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/items/iteminfo_query.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/rng.h"
#include "sim/world/choice_session.h"
#include "protocol/command.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"

static const bash_damage_profile_id bash_damage_profile_default( "default" );
static const furn_str_id furn_f_null( "f_null" );
static const item_group_id Item_spawn_data_EMPTY_GROUP( "EMPTY_GROUP" );

static void load_map_bash_tent_centers( const JsonArray &ja, std::vector<furn_str_id> &centers )
{
    centers.clear();
    for( const std::string line : ja ) {
        centers.emplace_back( line );
    }
}

void map_common_bash_info::load( const JsonObject &jo, const bool was_loaded,
                                 const std::string &context )
{
    optional( jo, was_loaded, "str_min", str_min, -1 );
    optional( jo, was_loaded, "str_max", str_max, -1 );

    optional( jo, was_loaded, "str_min_blocked", str_min_blocked, -1 );
    optional( jo, was_loaded, "str_max_blocked", str_max_blocked, -1 );

    optional( jo, was_loaded, "str_min_supported", str_min_supported, -1 );
    optional( jo, was_loaded, "str_max_supported", str_max_supported, -1 );

    optional( jo, was_loaded, "profile", damage_profile, bash_damage_profile_default );

    optional( jo, was_loaded, "explosive", explosive, -1 );

    optional( jo, was_loaded, "sound_vol", sound_vol, -1 );
    optional( jo, was_loaded, "sound_fail_vol", sound_fail_vol, -1 );

    optional( jo, was_loaded, "collapse_radius", collapse_radius, 1 );

    optional( jo, was_loaded, "destroy_only", destroy_only, false );

    optional( jo, was_loaded, "bash_below", bash_below, false );

    optional( jo, was_loaded, "sound", sound, to_translation( "smash!" ) );
    optional( jo, was_loaded, "sound_fail", sound_fail, to_translation( "thump!" ) );

    optional( jo, was_loaded, "hit_field", hit_field,
              std::make_pair( field_type_str_id::NULL_ID(), 0 ) );
    optional( jo, was_loaded, "destroyed_field", destroyed_field,
              std::make_pair( field_type_str_id::NULL_ID(), 0 ) );

    if( jo.has_member( "items" ) ) {
        drop_group = item_group::load_item_group( jo.get_member( "items" ), "collection",
            "map_bash_info for " + context );
    } else if( !was_loaded ) {
        drop_group = Item_spawn_data_EMPTY_GROUP;
    }

    if( jo.has_array( "tent_centers" ) ) {
        load_map_bash_tent_centers( jo.get_array( "tent_centers" ), tent_centers );
    }
}
void map_ter_bash_info::load( const JsonObject &jo, const bool was_loaded,
                              const std::string &context )
{
    map_common_bash_info::load( jo, was_loaded, context );
    mandatory( jo, was_loaded, "ter_set", ter_set );
    optional( jo, was_loaded, "ter_set_bashed_from_above", ter_set_bashed_from_above, ter_set );
}
void map_furn_bash_info::load( const JsonObject &jo, const bool was_loaded,
                               const std::string &context )
{
    map_common_bash_info::load( jo, was_loaded, context );
    optional( jo, was_loaded, "furn_set", furn_set, furn_f_null );
}
void map_fd_bash_info::load( const JsonObject &jo, const bool was_loaded,
                             const std::string &context )
{
    map_common_bash_info::load( jo, was_loaded, context );
    optional( jo, was_loaded, "move_cost", fd_bash_move_cost, 100 );
    optional( jo, was_loaded, "msg_success", field_bash_msg_success );
}

std::string map_common_bash_info::potential_bash_items( const map_data_common_t &ter_furn ) const
{
    //TODO: Add a descriptive indicator of vaguely how hard it is to bash?

    std::string ret;
    if( !ter_furn.base_item.is_null() && drop_group == Item_spawn_data_EMPTY_GROUP ) {
        for( const item_comp &comp : ter_furn.get_uncraft_components() ) {
            ret += string_format( "- <color_cyan>%d %s</color>\n", comp.count, item::nname( comp.type ) );
        }
        ret = string_format( _( "Bashing the %s may yield:\n%s" ), ter_furn.name(), ret );
        ret += "\n";
        ret += _( "Or whatever remains of that which you manage to not destroy" );
        return ret;
    } else if( ter_furn.deconstruct_info().has_value()
               && ter_furn.deconstruct_info().value().drop_group != Item_spawn_data_EMPTY_GROUP
               && drop_group == Item_spawn_data_EMPTY_GROUP ) {
        ret += string_format( _( "Bashing the %s would yield:\n%s" ),
                              ter_furn.name(), item_group::potential_items( ter_furn.deconstruct_info().value().drop_group ) );
        ret += "\n";
        ret += _( "Or whatever remains of that which you manage to not destroy" );
        return ret;
    } else {
        return string_format( _( "Bashing the %s would yield:\n%s" ),
                              ter_furn.name(), item_group::potential_items( drop_group ) );
    }
}

void map_common_deconstruct_info::load( const JsonObject &jo, const bool was_loaded,
                                        const std::string &context )
{
    if( jo.has_object( "skill" ) ) {
        JsonObject jos = jo.get_object( "skill" );
        skill = { skill_id( jos.get_string( "skill" ) ), jos.get_int( "min", 0 ), jos.get_int( "max", 10 ), jos.get_float( "multiplier", 1.0 ) };
    }
    optional( jo, was_loaded, "deconstruct_above", deconstruct_above, false );
    if( jo.has_member( "items" ) ) {
        drop_group = item_group::load_item_group( jo.get_member( "items" ), "collection",
            "map_deconstruct_info for " + context );
    } else if( !was_loaded ) {
        drop_group = Item_spawn_data_EMPTY_GROUP;
    }
}

void map_ter_deconstruct_info::load( const JsonObject &jo, const bool was_loaded,
                                     const std::string &context )
{
    mandatory( jo, was_loaded, "ter_set", ter_set );
    map_common_deconstruct_info::load( jo, was_loaded, context );
}
void map_furn_deconstruct_info::load( const JsonObject &jo, const bool was_loaded,
                                      const std::string &context )
{
    optional( jo, was_loaded, "furn_set", furn_set, furn_f_null );
    map_common_deconstruct_info::load( jo, was_loaded, context );
}

namespace
{
std::string potential_deconstruct_items_for( const map_common_deconstruct_info &info,
        const map_data_common_t &ter_furn, const Character *who )
{
    std::string ret;
    bool will_practice_skill = who != nullptr && !!info.skill &&
                               who->get_skill_level( info.skill->id ) >= info.skill->min &&
                               who->get_skill_level( info.skill->id ) < info.skill->max;

    if( !ter_furn.base_item.is_null() && info.drop_group.is_empty() ) {
        ret += string_format( _( "Deconstructing the %s would yield:\n- <color_cyan>1 %s</color>\n" ),
                              ter_furn.name(), item::nname( ter_furn.base_item ) );
    } else {
        ret += string_format( _( "Deconstructing the %s would yield:\n%s" ),
                              ter_furn.name(), item_group::potential_items( info.drop_group ) );
    }

    if( will_practice_skill ) {
        ret += string_format(
                   _( "\nYou feel you might also learn something about <color_cyan>%s</color>." ),
                   info.skill->id.obj().name() );
    }
    // Remove extra newline
    if( !ret.empty() && ret.back() == '\n' ) {
        ret.pop_back();
    }
    return ret;
}
} // namespace

std::string map_common_deconstruct_info::potential_deconstruct_items( const map_data_common_t
        &ter_furn, const Character *who ) const
{
    return potential_deconstruct_items_for( *this, ter_furn, who );
}


bool map_shoot_info::load( const JsonObject &jsobj, std::string_view member, bool was_loaded )
{
    JsonObject j = jsobj.get_object( member );

    optional( j, false, "chance_to_hit", chance_to_hit, 100 );

    std::pair<int, int> reduce_damage;
    std::pair<int, int> reduce_damage_laser;
    std::pair<int, int> destroy_damage;

    mandatory( j, was_loaded, "reduce_damage", reduce_damage );
    mandatory( j, was_loaded, "reduce_damage_laser", reduce_damage_laser );
    mandatory( j, was_loaded, "destroy_damage", destroy_damage );

    reduce_dmg_min = reduce_damage.first;
    reduce_dmg_max = reduce_damage.second;
    reduce_dmg_min_laser = reduce_damage_laser.first;
    reduce_dmg_max_laser = reduce_damage_laser.second;
    destroy_dmg_min = destroy_damage.first;
    destroy_dmg_max = destroy_damage.second;

    optional( j, false, "no_laser_destroy", no_laser_destroy, false );

    return true;
}

furn_workbench_info::furn_workbench_info() : multiplier( 1.0f ), allowed_mass( units::mass::max() ),
    allowed_volume( units::volume::max() ) {}

bool furn_workbench_info::load( const JsonObject &jsobj, std::string_view member )
{
    JsonObject j = jsobj.get_object( member );

    optional( j, false, "multiplier", multiplier, 1.0f );
    optional( j, false, "mass", allowed_mass, units::mass::max() );
    optional( j, false, "volume", allowed_volume, units::volume::max() );

    return true;
}

plant_data::plant_data() : transform( furn_str_id::NULL_ID() ), base( furn_str_id::NULL_ID() ),
    growth_multiplier( 1.0f ), harvest_multiplier( 1.0f ), max_water_storage( 0 ) {}

bool plant_data::load( const JsonObject &jsobj, std::string_view member,
                       std::string_view )
{
    JsonObject j = jsobj.get_object( member );

    optional( j, false, "transform", transform, furn_str_id::NULL_ID() );
    optional( j, false, "base", base, furn_str_id::NULL_ID() );
    optional( j, false, "growth_multiplier", growth_multiplier, 1.0f );
    optional( j, false, "harvest_multiplier", harvest_multiplier, 1.0f );
    optional( j, false, "max_water_storage", max_water_storage, 0 );
    optional( j, false, "water_consumption_multiplier", water_consumption_multiplier, 1.0f );

    for( const char *key : {
             "eoc_on_plant", "eoc_on_grow", "eoc_on_mature", "eoc_on_overgrow",
             "eoc_on_harvest", "eoc_on_fertilize", "eoc_on_water"
         } ) {
        if( j.has_member( key ) ) {
            static_cast<void>( j.get_member( key ) );
        }
    }

    return true;
}

terrain_growth_data::terrain_growth_data() : transform( ter_str_id::NULL_ID() ) {}

bool terrain_growth_data::load( const JsonObject &jsobj, std::string_view member )
{
    JsonObject j = jsobj.get_object( member );
    optional( j, false, "transform", transform, ter_str_id::NULL_ID() );
    mandatory( j, false, "growth_time", growth_time );
    optional( j, false, "growth_multiplier", growth_multiplier, 1.0f );

    fertilize_seasons.clear();
    if( j.has_member( "fertilize_seasons" ) ) {
        const std::set<std::string> season_strings = j.get_tags( "fertilize_seasons" );
        std::transform( season_strings.begin(), season_strings.end(),
                        std::inserter( fertilize_seasons, fertilize_seasons.begin() ),
                        io::string_to_enum<season_type> );
    }
    return true;
}

void terrain_growth_data::check( const std::string &context ) const
{
    if( !transform.is_valid() ) {
        debugmsg( "%s has invalid terrain_growth transform %s", context, transform.c_str() );
    }
    if( growth_time <= 0_seconds ) {
        debugmsg( "%s has non-positive terrain_growth growth_time", context );
    }
    if( growth_multiplier <= 0.0f ) {
        debugmsg( "%s has non-positive terrain_growth growth_multiplier", context );
    }
}

furn_t null_furniture_t()
{
    furn_t new_furniture;
    new_furniture.id = furn_str_id::NULL_ID();
    new_furniture.name_ = to_translation( "nothing" );
    new_furniture.symbol_.fill( ' ' );
    new_furniture.color_.fill( c_white );
    new_furniture.light_emitted = 0;
    new_furniture.movecost = 0;
    new_furniture.move_str_req = -1;
    new_furniture.transparent = true;
    new_furniture.set_flag( ter_furn_flag::TFLAG_TRANSPARENT );
    new_furniture.examine_func.emplace_back( iexamine_functions_from_string( "none" ) );
    new_furniture.max_volume = default_tile_volume;
    return new_furniture;
}

ter_t::ter_t() : open( ter_str_id::NULL_ID() ), close( ter_str_id::NULL_ID() ),
    transforms_into( ter_str_id::NULL_ID() ),
    roof( ter_str_id::NULL_ID() ), trap( tr_null ) {}

ter_t null_terrain_t()
{
    ter_t new_terrain;

    new_terrain.id = ter_str_id::NULL_ID();
    new_terrain.name_ = to_translation( "nothing" );
    new_terrain.symbol_.fill( ' ' );
    new_terrain.color_.fill( c_white );
    new_terrain.light_emitted = 0;
    new_terrain.movecost = 0;
    new_terrain.transparent = true;
    new_terrain.set_flag( ter_furn_flag::TFLAG_TRANSPARENT );
    new_terrain.set_flag( ter_furn_flag::TFLAG_DIGGABLE );
    new_terrain.examine_func.emplace_back( iexamine_functions_from_string( "none" ) );
    new_terrain.max_volume = default_tile_volume;
    return new_terrain;
}

template<typename C, typename F>
static void load_season_array( const JsonObject &jo, const std::string &key,
                               const std::string &context,
                               const bool ignore_absent_key, C &container, F load_func )
{
    if( jo.has_string( key ) ) {
        container.fill( load_func( jo.get_string( key ) ) );

    } else if( jo.has_array( key ) ) {
        JsonArray arr = jo.get_array( key );
        if( arr.size() == 1 ) {
            container.fill( load_func( arr.get_string( 0 ) ) );

        } else if( arr.size() == container.size() ) {
            for( auto &e : container ) {
                e = load_func( arr.next_string() );
            }

        } else {
            jo.throw_error_at( key, "Incorrect number of entries" );
        }

    } else if( jo.has_member( key ) ) {
        jo.throw_error_at(
            key, string_format( "Expected '%s' member to be string or array", key ) );
    } else if( !ignore_absent_key ) {
        jo.throw_error(
            string_format( "Expected '%s' member in %s but none was found", key, context ) );
    }
}

bool map_data_common_t::has_disassembly() const
{
    return !base_item.is_null() || ( deconstruct_info().has_value() &&
                                     deconstruct_info().value().drop_group != Item_spawn_data_EMPTY_GROUP );
}

std::string map_data_common_t::name() const
{
    return name_.translated();
}

bool map_data_common_t::can_examine( const map &here, const tripoint_bub_ms &examp ) const
{
    if( !examine_actor.empty() ) {
        return true;
    }

    for( const iexamine_functions &func : examine_func ) {
        const bool ok = func.can_examine != nullptr && func.can_examine( here, examp );
        if( ok ) {
            return true;
        }
    }
    return false;
}


bool map_data_common_t::has_examine( iexamine_examine_function func ) const
{
    return std::find_if( examine_func.begin(),
    examine_func.end(), [func]( const iexamine_functions & f ) {
        return f.examine == func;
    } ) != examine_func.end();
}

bool map_data_common_t::has_examine( const std::string &action ) const
{
    return find_examine_actor( action ) != nullptr;
}

const iexamine_actor *map_data_common_t::find_examine_actor( const std::string &action ) const
{
    const auto found = std::find_if( examine_actor.begin(),
    examine_actor.end(), [&action]( const cata::clone_ptr<iexamine_actor> &a ) {
        return a->type == action;
    } );
    return found == examine_actor.end() ? nullptr : found->get();
}

void map_data_common_t::set_examine( const iexamine_functions &func )
{
    examine_func.clear();
    examine_func.emplace_back( func );
}

void map_data_common_t::examine( Character &you, const tripoint_bub_ms &examp ) const
{

    if( examine_actor.empty() && examine_func.empty() ) {
        return;
    }

    // skip menu query if only 1 option
    if( examine_actor.size() + examine_func.size() == 1 ) {
        if( examine_actor.size() == 1 ) {
            examine_actor.front()->call( you, examp );
        } else {
            examine_func.front().examine( you, examp );
        }
        return;
    }

    // if NPC, pick the very first option
    // TODO, but i have no idea how to approach it for generic use cases
    if( you.world() == nullptr || &you != &you.world()->u() ) {
        if( examine_actor.size() > 0 ) {
            examine_actor.front()->call( you, examp );
        } else {
            examine_func.front().examine( you, examp );
        }
        return;
    }

    std::vector<ccb::protocol::ChoiceOption> menu_opts;
    menu_opts.reserve( examine_func.size() + examine_actor.size() );

    const map *const here = ( you.world() != nullptr && you.world()->active_map_context() != nullptr ) ?
                            &you.world()->current_map() : nullptr;
    for( const iexamine_functions &func : examine_func ) {
        const bool allowed = here != nullptr && func.can_examine != nullptr &&
                             func.can_examine( *here, examp );
        menu_opts.push_back( {
            std::to_string( menu_opts.size() ), func.get_name(), allowed
        } );
    }

    for( const cata::clone_ptr<iexamine_actor> &act : examine_actor ) {
        menu_opts.push_back( {
            std::to_string( menu_opts.size() ), act->get_name(), true
        } );
    }

    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            you.world(),
            ccb::protocol::ChoiceSpec::select_one(
                "mapdata::examine",
                string_format( _( "What to do with the %s?" ), name() ),
                menu_opts ) );

    if( ans == nullptr || ans->cancelled ) {
        return;
    }

    int ret = -1;
    if( ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < menu_opts.size() ) {
        ret = *ans->selected_index;
    } else if( !ans->selected_id.empty() ) {
        for( size_t idx = 0; idx < menu_opts.size(); ++idx ) {
            if( menu_opts[idx].id == ans->selected_id ) {
                ret = static_cast<int>( idx );
                break;
            }
        }
    }

    if( ret < 0 || static_cast<size_t>( ret ) >= menu_opts.size() || !menu_opts[ret].enabled ) {
        return;
    }

    if( ret < static_cast<int>( examine_func.size() ) ) {
        const int i = ret;
        examine_func[i].examine( you, examp );
    } else {
        const int i = ret - examine_func.size();
        examine_actor[i]->call( you, examp );
    }
}

void map_data_common_t::load_symbol_color( const JsonObject &jo, const std::string &context )
{
    const bool no_copy_symbol_color = jo.has_member( "copy-from" );

    load_season_array( jo, "symbol", context, no_copy_symbol_color,
    symbol_, [&jo]( std::string_view str ) {
        if( str.length() != 1 ) {
            jo.throw_error_at( "symbol", "Symbol string must be exactly 1 character long." );
        }
        return static_cast<int>( str[0] );
    } );

    const bool has_color = jo.has_member( "color" );
    const bool has_bgcolor = jo.has_member( "bgcolor" );
    if( has_color && has_bgcolor ) {
        jo.throw_error( "Found both color and bgcolor, only one of these is allowed." );
    } else if( has_color ) {
        load_season_array( jo, "color", context, no_copy_symbol_color,
        color_, []( std::string_view str ) {
            // has to use a lambda because of default params
            return color_from_string( str );
        } );
    } else if( has_bgcolor ) {
        load_season_array( jo, "bgcolor", context, no_copy_symbol_color, color_, bgcolor_from_string );
    } else if( !no_copy_symbol_color ) {
        jo.throw_error( R"(Missing member: one of: "color", "bgcolor" must exist.)" );
    }
}

int map_data_common_t::symbol( const time_point &now,
                                 const ccb::sim::WorldRuntime *const world ) const
{
    return symbol_[season_of_year( world, now )];
}

nc_color map_data_common_t::color( const time_point &now,
                                   const ccb::sim::WorldRuntime *const world ) const
{
    return color_[season_of_year( world, now )];
}
