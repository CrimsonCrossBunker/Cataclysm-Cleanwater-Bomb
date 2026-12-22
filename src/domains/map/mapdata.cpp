#include "domains/map/mapdata.h"
#include "domains/map/submap_actualize_flags.h"

#include "domains/crafting/requirements.h"
#include "domains/systems/translation.h"
#include "domains/systems/value_ptr.h"
#include <set>
#include <unordered_map>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/character/skill.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_progression_social_ops.h"

static const furn_id f_null;


namespace
{

generic_factory<ter_t> terrain_data( "terrain" );
generic_factory<furn_t> furniture_data( "furniture" );

} // namespace

generic_factory<furn_t> &ccb::domains::registries::furniture_registry()
{
    return furniture_data;
}

generic_factory<ter_t> &ccb::domains::registries::terrain_registry()
{
    return terrain_data;
}

/** @relates int_id */
template<>
inline bool int_id<ter_t>::is_valid() const
{
    return terrain_data.is_valid( *this );
}

/** @relates int_id */
template<>
const ter_t &int_id<ter_t>::obj() const
{
    return terrain_data.obj( *this );
}

/** @relates int_id */
template<>
const string_id<ter_t> &int_id<ter_t>::id() const
{
    return terrain_data.convert( *this );
}

/** @relates int_id */
template<>
int_id<ter_t> string_id<ter_t>::id() const
{
    return terrain_data.convert( *this, t_null );
}

/** @relates int_id */
template<>
int_id<ter_t>::int_id( const string_id<ter_t> &id ) : _id( id.id() )
{
}

/** @relates string_id */
template<>
const ter_t &string_id<ter_t>::obj() const
{
    return terrain_data.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<ter_t>::is_valid() const
{
    return terrain_data.is_valid( *this );
}

/** @relates int_id */
template<>
bool int_id<furn_t>::is_valid() const
{
    return furniture_data.is_valid( *this );
}

/** @relates int_id */
template<>
const furn_t &int_id<furn_t>::obj() const
{
    return furniture_data.obj( *this );
}

/** @relates int_id */
template<>
const string_id<furn_t> &int_id<furn_t>::id() const
{
    return furniture_data.convert( *this );
}

/** @relates string_id */
template<>
bool string_id<furn_t>::is_valid() const
{
    return furniture_data.is_valid( *this );
}

/** @relates string_id */
template<>
const furn_t &string_id<furn_t>::obj() const
{
    return furniture_data.obj( *this );
}

/** @relates string_id */
template<>
int_id<furn_t> string_id<furn_t>::id() const
{
    return furniture_data.convert( *this, f_null );
}

/** @relates int_id */
template<>
int_id<furn_t>::int_id( const string_id<furn_t> &id ) : _id( id.id() )
{
}

ter_furn_id::ter_furn_id()
{
    ter_furn = ter_str_id::NULL_ID().id();
}

ter_furn_id::ter_furn_id( const std::string &name )
{
    resolve( name );
}

bool ter_furn_id::resolve( const std::string &name )
{
    ter_str_id temp_ter( name );
    furn_str_id temp_furn( name );
    bool resolved = false;
    if( temp_ter.is_valid() && !temp_ter.is_null() ) {
        ter_furn = ter_id( name );
        resolved = true;
    } else if( temp_furn.is_valid() && !temp_furn.is_null() ) {
        ter_furn = furn_id( name );
        resolved = true;
    }
    return resolved;
}

void ter_furn_id::deserialize( const JsonValue &jo )
{
    std::string name = jo.get_string();
    resolve( name );
}

namespace io
{

namespace
{

const char *ter_furn_flag_name_part1( ter_furn_flag data )
{
    switch( data ) {
        // *INDENT-OFF*
        case ter_furn_flag::TFLAG_TRANSPARENT: return "TRANSPARENT";
        case ter_furn_flag::TFLAG_FLAMMABLE: return "FLAMMABLE";
        case ter_furn_flag::TFLAG_REDUCE_SCENT: return "REDUCE_SCENT";
        case ter_furn_flag::TFLAG_SWIMMABLE: return "SWIMMABLE";
        case ter_furn_flag::TFLAG_SUPPORTS_ROOF: return "SUPPORTS_ROOF";
        case ter_furn_flag::TFLAG_MINEABLE: return "MINEABLE";
        case ter_furn_flag::TFLAG_NOITEM: return "NOITEM";
        case ter_furn_flag::TFLAG_NO_SIGHT: return "NO_SIGHT";
        case ter_furn_flag::TFLAG_NO_SCENT: return "NO_SCENT";
        case ter_furn_flag::TFLAG_SEALED: return "SEALED";
        case ter_furn_flag::TFLAG_ALLOW_FIELD_EFFECT: return "ALLOW_FIELD_EFFECT";
        case ter_furn_flag::TFLAG_LIQUID: return "LIQUID";
        case ter_furn_flag::TFLAG_COLLAPSES: return "COLLAPSES";
        case ter_furn_flag::TFLAG_FLAMMABLE_ASH: return "FLAMMABLE_ASH";
        case ter_furn_flag::TFLAG_DESTROY_ITEM: return "DESTROY_ITEM";
        case ter_furn_flag::TFLAG_INDOORS: return "INDOORS";
        case ter_furn_flag::TFLAG_LIQUIDCONT: return "LIQUIDCONT";
        case ter_furn_flag::TFLAG_FIRE_CONTAINER: return "FIRE_CONTAINER";
        case ter_furn_flag::TFLAG_FLAMMABLE_HARD: return "FLAMMABLE_HARD";
        case ter_furn_flag::TFLAG_SUPPRESS_SMOKE: return "SUPPRESS_SMOKE";
        case ter_furn_flag::TFLAG_SHARP: return "SHARP";
        case ter_furn_flag::TFLAG_DIGGABLE: return "DIGGABLE";
        case ter_furn_flag::TFLAG_ROUGH: return "ROUGH";
        case ter_furn_flag::TFLAG_UNSTABLE: return "UNSTABLE";
        case ter_furn_flag::TFLAG_WALL: return "WALL";
        case ter_furn_flag::TFLAG_DEEP_WATER: return "DEEP_WATER";
        case ter_furn_flag::TFLAG_SHALLOW_WATER: return "SHALLOW_WATER";
        case ter_furn_flag::TFLAG_WATER_CUBE: return "WATER_CUBE";
        case ter_furn_flag::TFLAG_CURRENT: return "CURRENT";
        case ter_furn_flag::TFLAG_HARVESTED: return "HARVESTED";
        case ter_furn_flag::TFLAG_PERMEABLE: return "PERMEABLE";
        case ter_furn_flag::TFLAG_THIN_ICE: return "THIN_ICE";
        case ter_furn_flag::TFLAG_THICK_ICE: return "THICK_ICE";
        case ter_furn_flag::TFLAG_SWIM_UNDER: return "SWIM_UNDER";
        case ter_furn_flag::TFLAG_AUTO_WALL_SYMBOL: return "AUTO_WALL_SYMBOL";
        case ter_furn_flag::TFLAG_CONNECT_WITH_WALL: return "CONNECT_WITH_WALL";
        case ter_furn_flag::TFLAG_CLIMBABLE: return "CLIMBABLE";
        case ter_furn_flag::TFLAG_GOES_DOWN: return "GOES_DOWN";
        case ter_furn_flag::TFLAG_GOES_UP: return "GOES_UP";
        case ter_furn_flag::TFLAG_NO_FLOOR: return "NO_FLOOR";
        case ter_furn_flag::TFLAG_ALLOW_ON_OPEN_AIR: return "ALLOW_ON_OPEN_AIR";
        case ter_furn_flag::TFLAG_SEEN_FROM_ABOVE: return "SEEN_FROM_ABOVE";
        case ter_furn_flag::TFLAG_RAMP_DOWN: return "RAMP_DOWN";
        case ter_furn_flag::TFLAG_RAMP_UP: return "RAMP_UP";
        case ter_furn_flag::TFLAG_RAMP: return "RAMP";
        case ter_furn_flag::TFLAG_HIDE_PLACE: return "HIDE_PLACE";
        case ter_furn_flag::TFLAG_BLOCK_WIND: return "BLOCK_WIND";
        case ter_furn_flag::TFLAG_FLAT: return "FLAT";
        case ter_furn_flag::TFLAG_RAIL: return "RAIL";
        case ter_furn_flag::TFLAG_THIN_OBSTACLE: return "THIN_OBSTACLE";
        case ter_furn_flag::TFLAG_SMALL_PASSAGE: return "SMALL_PASSAGE";
        case ter_furn_flag::TFLAG_Z_TRANSPARENT: return "Z_TRANSPARENT";
        case ter_furn_flag::TFLAG_SUN_ROOF_ABOVE: return "SUN_ROOF_ABOVE";
        case ter_furn_flag::TFLAG_FUNGUS: return "FUNGUS";
        case ter_furn_flag::TFLAG_LOCKED: return "LOCKED";
        case ter_furn_flag::TFLAG_PICKABLE: return "PICKABLE";
        case ter_furn_flag::TFLAG_WINDOW: return "WINDOW";
        case ter_furn_flag::TFLAG_DOOR: return "DOOR";
        case ter_furn_flag::TFLAG_SHRUB: return "SHRUB";
        case ter_furn_flag::TFLAG_YOUNG: return "YOUNG";
        case ter_furn_flag::TFLAG_PLANT: return "PLANT";
        case ter_furn_flag::TFLAG_FISHABLE: return "FISHABLE";
        case ter_furn_flag::TFLAG_TREE: return "TREE";
        case ter_furn_flag::TFLAG_NO_STUMP: return "NO_STUMP";
        case ter_furn_flag::TFLAG_PLOWABLE: return "PLOWABLE";
        case ter_furn_flag::TFLAG_ORGANIC: return "ORGANIC";
        case ter_furn_flag::TFLAG_CONSOLE: return "CONSOLE";
        case ter_furn_flag::TFLAG_PLANTABLE: return "PLANTABLE";
        case ter_furn_flag::TFLAG_GROWTH_HARVEST: return "GROWTH_HARVEST";
        case ter_furn_flag::TFLAG_GROWTH_OVERGROWN: return "GROWTH_OVERGROWN";
        case ter_furn_flag::TFLAG_MOUNTABLE: return "MOUNTABLE";
        case ter_furn_flag::TFLAG_RAMP_END: return "RAMP_END";
        case ter_furn_flag::TFLAG_FLOWER: return "FLOWER";
        case ter_furn_flag::TFLAG_CAN_SIT: return "CAN_SIT";
        // *INDENT-ON*
        default:
            return nullptr;
    }
}

const char *ter_furn_flag_name_part2( ter_furn_flag data )
{
    switch( data ) {
        // *INDENT-OFF*
        case ter_furn_flag::TFLAG_FLAT_SURF: return "FLAT_SURF";
        case ter_furn_flag::TFLAG_BUTCHER_EQ: return "BUTCHER_EQ";
        case ter_furn_flag::TFLAG_GROWTH_SEED: return "GROWTH_SEED";
        case ter_furn_flag::TFLAG_GROWTH_SEEDLING: return "GROWTH_SEEDLING";
        case ter_furn_flag::TFLAG_GROWTH_MATURE: return "GROWTH_MATURE";
        case ter_furn_flag::TFLAG_WORKOUT_ARMS: return "WORKOUT_ARMS";
        case ter_furn_flag::TFLAG_WORKOUT_LEGS: return "WORKOUT_LEGS";
        case ter_furn_flag::TFLAG_TRANSLOCATOR: return "TRANSLOCATOR";
        case ter_furn_flag::TFLAG_TRANSLOCATOR_GREATER: return "TRANSLOCATOR_GREATER";
        case ter_furn_flag::TFLAG_AUTODOC: return "AUTODOC";
        case ter_furn_flag::TFLAG_AUTODOC_COUCH: return "AUTODOC_COUCH";
        case ter_furn_flag::TFLAG_OPENCLOSE_INSIDE: return "OPENCLOSE_INSIDE";
        case ter_furn_flag::TFLAG_SALT_WATER: return "SALT_WATER";
        case ter_furn_flag::TFLAG_PLACE_ITEM: return "PLACE_ITEM";
        case ter_furn_flag::TFLAG_BARRICADABLE_WINDOW_CURTAINS: return "BARRICADABLE_WINDOW_CURTAINS";
        case ter_furn_flag::TFLAG_CLIMB_SIMPLE: return "CLIMB_SIMPLE";
        case ter_furn_flag::TFLAG_NANOFAB_TABLE: return "NANOFAB_TABLE";
        case ter_furn_flag::TFLAG_NANOFORGE_TABLE: return "NANOFORGE_TABLE";
        case ter_furn_flag::TFLAG_ROAD: return "ROAD";
        case ter_furn_flag::TFLAG_TINY: return "TINY";
        case ter_furn_flag::TFLAG_SHORT: return "SHORT";
        case ter_furn_flag::TFLAG_NOCOLLIDE: return "NOCOLLIDE";
        case ter_furn_flag::TFLAG_BARRICADABLE_DOOR: return "BARRICADABLE_DOOR";
        case ter_furn_flag::TFLAG_BARRICADABLE_DOOR_DAMAGED: return "BARRICADABLE_DOOR_DAMAGED";
        case ter_furn_flag::TFLAG_BARRICADABLE_DOOR_REINFORCED: return "BARRICADABLE_DOOR_REINFORCED";
        case ter_furn_flag::TFLAG_USABLE_FIRE: return "USABLE_FIRE";
        case ter_furn_flag::TFLAG_CONTAINER: return "CONTAINER";
        case ter_furn_flag::TFLAG_NO_PICKUP_ON_EXAMINE: return "NO_PICKUP_ON_EXAMINE";
        case ter_furn_flag::TFLAG_RUBBLE: return "RUBBLE";
        case ter_furn_flag::TFLAG_DIGGABLE_CAN_DEEPEN: return "DIGGABLE_CAN_DEEPEN";
        case ter_furn_flag::TFLAG_PIT_FILLABLE: return "PIT_FILLABLE";
        case ter_furn_flag::TFLAG_DIFFICULT_Z: return "DIFFICULT_Z";
        case ter_furn_flag::TFLAG_ALIGN_WORKBENCH: return "ALIGN_WORKBENCH";
        case ter_furn_flag::TFLAG_NO_SPOIL: return "NO_SPOIL";
        case ter_furn_flag::TFLAG_EASY_DECONSTRUCT: return "EASY_DECONSTRUCT";
        case ter_furn_flag::TFLAG_LADDER: return "LADDER";
        case ter_furn_flag::TFLAG_ALARMED: return "ALARMED";
        case ter_furn_flag::TFLAG_CHOCOLATE: return "CHOCOLATE";
        case ter_furn_flag::TFLAG_SIGN: return "SIGN";
        case ter_furn_flag::TFLAG_SIGN_ALWAYS: return "SIGN_ALWAYS";
        case ter_furn_flag::TFLAG_DONT_REMOVE_ROTTEN: return "DONT_REMOVE_ROTTEN";
        case ter_furn_flag::TFLAG_BLOCKSDOOR: return "BLOCKSDOOR";
        case ter_furn_flag::TFLAG_SMALL_HIDE: return "SMALL_HIDE";
        case ter_furn_flag::TFLAG_NO_SELF_CONNECT: return "NO_SELF_CONNECT";
        case ter_furn_flag::TFLAG_BURROWABLE: return "BURROWABLE";
        case ter_furn_flag::TFLAG_MURKY: return "MURKY";
        case ter_furn_flag::TFLAG_AMMOTYPE_RELOAD: return "AMMOTYPE_RELOAD";
        case ter_furn_flag::TFLAG_TRANSPARENT_FLOOR: return "TRANSPARENT_FLOOR";
        case ter_furn_flag::TFLAG_ELEVATOR: return "ELEVATOR";
        case ter_furn_flag::TFLAG_ACTIVE_GENERATOR: return "ACTIVE_GENERATOR";
        case ter_furn_flag::TFLAG_TRANSLUCENT: return "TRANSLUCENT";
        case ter_furn_flag::TFLAG_NO_FLOOR_WATER: return "NO_FLOOR_WATER";
        case ter_furn_flag::TFLAG_GRAZABLE: return "GRAZABLE";
        case ter_furn_flag::TFLAG_GRAZER_INEDIBLE: return "GRAZER_INEDIBLE";
        case ter_furn_flag::TFLAG_BROWSABLE: return "BROWSABLE";
        case ter_furn_flag::TFLAG_SINGLE_SUPPORT: return "SINGLE_SUPPORT";
        case ter_furn_flag::TFLAG_CLIMB_ADJACENT: return "CLIMB_ADJACENT";
        case ter_furn_flag::TFLAG_FLOATS_IN_AIR: return "FLOATS_IN_AIR";
        case ter_furn_flag::TFLAG_HARVEST_REQ_CUT1: return "HARVEST_REQ_CUT1";
        case ter_furn_flag::TFLAG_NATURAL_UNDERGROUND: return "NATURAL_UNDERGROUND";
        case ter_furn_flag::TFLAG_WIRED_WALL: return "WIRED_WALL";
        case ter_furn_flag::TFLAG_MON_AVOID_STRICT: return "MON_AVOID_STRICT";
        case ter_furn_flag::TFLAG_REGION_PSEUDO: return "REGION_PSEUDO";
        case ter_furn_flag::TFLAG_PHASE_BACK: return "PHASE_BACK";
        case ter_furn_flag::TFLAG_ONE_DIMENSIONAL_X: return "ONE_DIMENSIONAL_X";
        case ter_furn_flag::TFLAG_ONE_DIMENSIONAL_Y: return "ONE_DIMENSIONAL_Y";
        case ter_furn_flag::TFLAG_ONE_DIMENSIONAL_Z: return "ONE_DIMENSIONAL_Z";
        case ter_furn_flag::TFLAG_CD_DELIGHT_PADDY: return "CD_DELIGHT_PADDY";
        case ter_furn_flag::TFLAG_CD_DELIGHT_TRELLIS: return "CD_DELIGHT_TRELLIS";
        case ter_furn_flag::TFLAG_INDOOR_GROWTH: return "INDOOR_GROWTH";
        // *INDENT-ON*
        default:
            return nullptr;
    }
}

} // namespace

template<>
std::string enum_to_string<ter_furn_flag>( ter_furn_flag data )
{
    // see mapdata.h for commentary
    if( const char *name = ter_furn_flag_name_part1( data ) ) {
        return name;
    }
    if( const char *name = ter_furn_flag_name_part2( data ) ) {
        return name;
    }
    cata_fatal( "Invalid ter_furn_flag" );
}

} // namespace io

namespace ccb::domains::registries
{
struct connect_group_catalog_state {
    std::unordered_map<std::string, connect_group> ter_connects_map;
    std::set<std::string> provisional_connect_groups;
    bool connect_groups_finalized = false;
};
} // namespace ccb::domains::registries

namespace
{
ccb::domains::registries::connect_group_catalog_state &connect_group_state()
{
    return DynamicDataLoader::get_instance()
           .domain_state<ccb::domains::registries::connect_group_catalog_state>();
}
} // namespace

static void validate_provisional_connect_groups()
{
    auto &state = connect_group_state();
    state.connect_groups_finalized = true;
    for( const std::string &grp : state.provisional_connect_groups ) {
        debugmsg( "can't find terrain group %s", grp.c_str() );
        state.ter_connects_map.erase( grp );
    }
    state.provisional_connect_groups.clear();
}

const connect_group *ccb::domains::registries::connect_group_registry_find(
    const std::string &id )
{
    const auto *state =
        DynamicDataLoader::get_instance().find_domain_state<connect_group_catalog_state>();
    if( state == nullptr ) {
        return nullptr;
    }
    const auto found = state->ter_connects_map.find( id );
    return found == state->ter_connects_map.end() ||
           state->provisional_connect_groups.count( id ) != 0 ?
           nullptr : &found->second;
}

std::size_t ccb::domains::registries::connect_group_registry_size()
{
    const auto *state =
        DynamicDataLoader::get_instance().find_domain_state<connect_group_catalog_state>();
    return state == nullptr ? 0 : state->ter_connects_map.size();
}

void ccb::domains::registries::connect_group_registry_set( const connect_group &value )
{
    auto &state = connect_group_state();
    connect_group replacement = value;
    const auto found = state.ter_connects_map.find( value.id.str() );
    replacement.index = found == state.ter_connects_map.end() ?
                        static_cast<int>( state.ter_connects_map.size() ) : found->second.index;
    state.ter_connects_map[value.id.str()] = std::move( replacement );
    state.provisional_connect_groups.erase( value.id.str() );
}

void ccb::domains::registries::connect_group_registry_erase( const std::string &id )
{
    auto *state =
        DynamicDataLoader::get_instance().find_domain_state<connect_group_catalog_state>();
    if( state == nullptr ) {
        return;
    }
    state->ter_connects_map.erase( id );
    state->provisional_connect_groups.erase( id );
}

/** @relates string_id */
template<>
bool connect_group_id::is_valid() const
{
    const auto *state = DynamicDataLoader::get_instance()
                        .find_domain_state<ccb::domains::registries::connect_group_catalog_state>();
    return state != nullptr &&
           state->ter_connects_map.find( str() ) != state->ter_connects_map.end() &&
           state->provisional_connect_groups.count( str() ) == 0;
}

connect_group get_connect_group( const std::string &name )
{
    return connect_group_state().ter_connects_map[name];
}

void connect_group::load( const JsonObject &jo )
{
    auto &state = connect_group_state();
    connect_group result;

    result.id = connect_group_id( jo.get_string( "id" ) );
    result.index = state.ter_connects_map.find( result.id.str() ) == state.ter_connects_map.end() ?
                   state.ter_connects_map.size() : state.ter_connects_map[result.id.str()].index;
    // Check index overflow for bitsets
    if( result.index >= NUM_TERCONN ) {
        debugmsg( "Exceeded current maximum of %d connection groups.  Increase NUM_TERCONN to allow for more groups!",
                  NUM_TERCONN );
        return;
    }

    state.ter_connects_map[ result.id.str() ] = result;
    state.provisional_connect_groups.erase( result.id.str() );
}

void connect_group::reset()
{
    auto *state = DynamicDataLoader::get_instance()
                  .find_domain_state<ccb::domains::registries::connect_group_catalog_state>();
    if( state == nullptr ) {
        return;
    }
    state->ter_connects_map.clear();
    state->provisional_connect_groups.clear();
    state->connect_groups_finalized = false;
}

furn_t null_furniture_t();
ter_t null_terrain_t();

void load_furniture( const JsonObject &jo, const std::string &src )
{
    if( furniture_data.empty() ) {
        furniture_data.insert( null_furniture_t() );
    }
    furniture_data.load( jo, src );
}

void finalize_furniture( )
{
    validate_provisional_connect_groups();
    furniture_data.finalize();
    for( const furn_t &elem : furniture_data.get_all() ) {
        furn_t &furn = const_cast<furn_t &>( elem );
        std::uint16_t mask = 0;
        if( !furn.emissions.empty() ) {
            mask |= ccb::domains::maps::SMF_FURN_EMISSIONS;
        }
        if( furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
            mask |= ccb::domains::maps::SMF_FURN_PLANT;
        }
        const std::string &fid_str = furn.id.str();
        if( fid_str == "f_smoking_rack_active" || fid_str == "f_metal_smoking_rack_active" ) {
            mask |= ccb::domains::maps::SMF_FURN_SMOKING_RACK;
        }
        furn.actualize_feature_mask = mask;
    }
}

void load_terrain( const JsonObject &jo, const std::string &src )
{
    if( terrain_data.empty() ) { // TODO: This shouldn't live here
        terrain_data.insert( null_terrain_t() );
    }
    terrain_data.load( jo, src );
}

void finalize_terrain( )
{
    validate_provisional_connect_groups();
    terrain_data.finalize();
    for( const ter_t &elem : terrain_data.get_all() ) {
        ter_t &ter = const_cast<ter_t &>( elem );
        std::uint16_t mask = 0;
        if( !ter.phase_method.empty() ) {
            mask |= ccb::domains::maps::SMF_TER_PHASE_CHANGE;
        }
        if( !ter.emissions.empty() ) {
            mask |= ccb::domains::maps::SMF_TER_EMISSIONS;
        }
        if( ter.trap != tr_null ) {
            mask |= ccb::domains::maps::SMF_TER_TRAP;
        }
        if( ter.terrain_growth ) {
            mask |= ccb::domains::maps::SMF_TER_GROWTH;
        }
        if( ter.has_flag( ter_furn_flag::TFLAG_HARVESTED ) ) {
            mask |= ccb::domains::maps::SMF_TER_HARVESTED;
        }
        if( ter.id.str() == "t_tree_maple_tapped" ) {
            mask |= ccb::domains::maps::SMF_TER_MAPLE_TAPPED;
        }
        ter.actualize_feature_mask = mask;
    }
}

void map_data_common_t::set_groups( std::bitset<NUM_TERCONN> &bits,
                                    const std::vector<std::string> &connect_groups_vec, bool unset )
{
    auto &state = connect_group_state();
    for( const std::string &group : connect_groups_vec ) {
        if( group.empty() ) {
            debugmsg( "Can't use empty string for terrain groups" );
            continue;
        }
        std::string grp = group;
        bool remove = unset;
        if( grp.at( 0 ) == '~' ) {
            grp = grp.substr( 1 );
            remove = !remove;
        }
        const auto it = state.ter_connects_map.find( grp );
        if( it != state.ter_connects_map.end() ) {
            if( remove ) {
                bits.reset( it->second.index );
            } else {
                bits.set( it->second.index );
            }
        } else if( !state.connect_groups_finalized && state.ter_connects_map.size() < NUM_TERCONN ) {
            connect_group provisional;
            provisional.id = connect_group_id( grp );
            provisional.index = static_cast<int>( state.ter_connects_map.size() );
            state.ter_connects_map[grp] = provisional;
            state.provisional_connect_groups.insert( grp );
            if( remove ) {
                bits.reset( provisional.index );
            } else {
                bits.set( provisional.index );
            }
        } else {
            debugmsg( "can't find terrain group %s", group.c_str() );
        }
    }
}

ter_id t_null;

void set_ter_ids()
{
    t_null = ter_id( "t_null" );

    for( const ter_t &elem : terrain_data.get_all() ) {
        ter_t &ter = const_cast<ter_t &>( elem );
        if( ter.trap_id_str.empty() ) {
            ter.trap = tr_null;
        } else {
            ter.trap = trap_str_id( ter.trap_id_str );
        }
    }
}

void reset_furn_ter()
{
    terrain_data.reset();
    furniture_data.reset();
}

void set_furn_ids()
{
    // null_furniture_t() is always inserted first into furniture_data (index 0).
}

size_t ter_t::count()
{
    return terrain_data.size();
}

namespace io
{
template<>
std::string enum_to_string<season_type>( season_type data )
{
    switch( data ) {
        // *INDENT-OFF*
        case season_type::SPRING: return "spring";
        case season_type::SUMMER: return "summer";
        case season_type::AUTUMN: return "autumn";
        case season_type::WINTER: return "winter";
        // *INDENT-ON*
        case season_type::NUM_SEASONS:
            break;
    }
    cata_fatal( "Invalid season_type" );
}
} // namespace io

furn_t::furn_t() : open( furn_str_id::NULL_ID() ), close( furn_str_id::NULL_ID() ) {}

size_t furn_t::count()
{
    return furniture_data.size();
}

void check_furniture_and_terrain()
{
    terrain_data.check();
    furniture_data.check();
}
