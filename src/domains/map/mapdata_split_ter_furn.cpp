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

static const item_group_id Item_spawn_data_EMPTY_GROUP( "EMPTY_GROUP" );

bool ter_t::is_terrain() const
{
    return true;
}

bool ter_t::is_null() const
{
    return id == ter_str_id::NULL_ID();
}

void ter_t::load( const JsonObject &jo, const std::string &src )
{
    map_data_common_t::load( jo, src );
    optional( jo, was_loaded, "move_cost", movecost );
    optional( jo, was_loaded, "max_volume", max_volume,
              default_tile_volume );
    optional( jo, was_loaded, "trap", trap_id_str );
    optional( jo, was_loaded, "heat_radiation", heat_radiation );

    load_symbol_color( jo, "terrain " + id.str() );

    trap = tr_null;

    optional( jo, was_loaded, "allowed_template_ids", allowed_template_id );

    // Doesn't make any sense to inherit
    optional( jo, false, "open", open, ter_str_id::NULL_ID() );
    optional( jo, false, "close", close, ter_str_id::NULL_ID() );
    optional( jo, false, "transforms_into", transforms_into, ter_str_id::NULL_ID() );

    optional( jo, was_loaded, "roof", roof, ter_str_id::NULL_ID() );

    optional( jo, was_loaded, "lockpick_result", lockpick_result, ter_str_id::NULL_ID() );

    // Phase-change fields
    if( jo.has_array( "phase_targets" ) ) {
        JsonArray ja = jo.get_array( "phase_targets" );
        for( const JsonValue v : ja ) {
            if( v.test_string() ) {
                phase_targets.emplace_back( v.get_string() );
            } else {
                jo.throw_error( "phase_targets must be an array of terrain id strings" );
            }
        }
    }

    if( jo.has_array( "phase_temps" ) ) {
        JsonArray ja = jo.get_array( "phase_temps" );
        for( const JsonValue v : ja ) {
            if( v.test_number() ) {
                // Interpret numeric values as degrees Celsius in JSON
                phase_temps.emplace_back( units::from_celsius( v.get_float() ) );
            } else if( v.test_string() ) {
                const std::string s = v.get_string();
                try {
                    const double val = std::stod( s );
                    phase_temps.emplace_back( units::from_celsius( val ) );
                } catch( const std::exception & ) {
                    jo.throw_error( "phase_temps entries must be numbers (Celsius) or numeric strings" );
                }
            } else {
                jo.throw_error( "phase_temps must be an array of numbers or numeric strings" );
            }
        }
    }

    optional( jo, was_loaded, "phase_method", phase_method );

    // Validate phase arrays: `phase_temps` must contain exactly one less
    // entry than `phase_targets`.
    if( !phase_targets.empty() ) {
        if( phase_temps.size() != phase_targets.size() - 1 ) {
            jo.throw_error( "phase_temps must contain exactly one less entry than phase_targets" );
        }
    }
    oxytorch = cata::make_value<activity_data_ter>();
    if( jo.has_object( "oxytorch" ) ) { //TODO: Make overwriting these with eg "oxytorch": { } work while still allowing overwriting single values
        oxytorch->load( jo.get_object( "oxytorch" ) );
    }

    boltcut = cata::make_value<activity_data_ter>();
    if( jo.has_object( "boltcut" ) ) {
        boltcut->load( jo.get_object( "boltcut" ) );
    }

    hacksaw = cata::make_value<activity_data_ter>();
    if( jo.has_object( "hacksaw" ) ) {
        hacksaw->load( jo.get_object( "hacksaw" ) );
    }

    prying = cata::make_value<activity_data_ter>();
    if( jo.has_object( "prying" ) ) {
        prying->load( jo.get_object( "prying" ) );
    }

    if( jo.has_object( "plant_data" ) ) {
        plant = cata::make_value<plant_data>();
        plant->load( jo, "plant_data", src );
    }

    if( jo.has_object( "terrain_growth" ) ) {
        terrain_growth = cata::make_value<terrain_growth_data>();
        terrain_growth->load( jo, "terrain_growth" );
    }
    if( jo.has_object( "fruit_climate" ) ) {
        fruit_climate = fruit_climate_profile::load( jo.get_object( "fruit_climate" ) );
    }

    if( jo.has_object( "bash" ) ) {
        bool bash_loaded = !!bash;
        if( !bash_loaded ) {
            bash.emplace();
        }
        //TODO: Make overwriting these with "bash": { } works while still allowing overwriting single values ie for "ter_set"
        bash->load( jo.get_object( "bash" ), bash_loaded, "terrain " + id.str() );
    }
    if( jo.has_object( "deconstruct" ) ) {
        bool deconstruct_loaded = !!deconstruct;
        if( !deconstruct_loaded ) {
            deconstruct.emplace();
        }
        deconstruct->load( jo.get_object( "deconstruct" ), deconstruct_loaded, "terrain " + id.str() );
    }
}

void map_common_bash_info::check( const std::string &id ) const
{
    if( !drop_group.is_empty() ) {
        if( !item_group::group_is_defined( drop_group ) ) {
            debugmsg( "%s: bash result item group %s does not exist", id, drop_group.c_str() );
        }
    }
    if( !hit_field.first.is_null() && !hit_field.first.is_valid() ) {
        debugmsg( "%s: invalid hit_field '%s'", id, hit_field.first.str() );
    }
    if( !destroyed_field.first.is_null() && !destroyed_field.first.is_valid() ) {
        debugmsg( "%s: invalid destroyed_field '%s'", id, destroyed_field.first.str() );
    }
}
void map_ter_bash_info::check( const std::string &id ) const
{
    map_common_bash_info::check( id );
    if( str_max != -1 ) {
        if( ter_set.is_empty() ) { // Some tiles specify t_null explicitly
            debugmsg( "bash result terrain of %s is undefined/empty", id );
        }
        if( !ter_set.is_valid() ) {
            debugmsg( "bash result terrain %s of %s does not exist", ter_set.c_str(), id );
        }
    }
}
void map_furn_bash_info::check( const std::string &id ) const
{
    map_common_bash_info::check( id );
    if( str_max != -1 ) {
        if( !furn_set.is_valid() ) {
            debugmsg( "bash result furniture %s of %s does not exist", furn_set.c_str(), id );
        }
    }
}
void map_fd_bash_info::check( const std::string &id ) const
{
    map_common_bash_info::check( id );
}

void map_common_deconstruct_info::check( const std::string &id ) const
{
    if( !item_group::group_is_defined( drop_group ) ) {
        debugmsg( "%s: deconstruct result item group %s does not exist", id, drop_group.c_str() );
    }
}

void map_data_common_t::check() const
{
    if( dries_to.is_empty() || dries_to.is_null() ) {
        return;
    }
    if( !is_terrain() ) {
        debugmsg( "liquid_source dries_to is only valid for terrain" );
    }
    if( liquid_source_count == std::make_pair( 0, 0 ) ) {
        debugmsg( "liquid_source dries_to is only valid for a finite source" );
    }
    if( !dries_to.is_valid() ) {
        debugmsg( "liquid_source dries_to terrain %s does not exist", dries_to.c_str() );
    }
}

void map_ter_deconstruct_info::check( const std::string &id ) const
{
    if( !ter_set.is_valid() ) {
        debugmsg( "deconstruct result terrain %s of %s does not exist", ter_set.c_str(), id );
    }
    map_common_deconstruct_info::check( id );
}

void map_furn_deconstruct_info::check( const std::string &id ) const
{
    if( !furn_set.is_valid() ) {
        debugmsg( "deconstruct result furniture %s of %s does not exist", furn_set.c_str(), id );
    }
    map_common_deconstruct_info::check( id );
}

bool ter_t::is_smashable() const
{
    return bash && !bash->bash_below;
}

void ter_t::check() const
{
    map_data_common_t::check();
    if( bash ) {
        bash->check( id.c_str() );
    }
    if( terrain_growth ) {
        terrain_growth->check( id.c_str() );
    }
    if( fruit_climate && !fruit_climate->harvest.is_valid() ) {
        debugmsg( "%s has invalid fruit harvest %s", id.c_str(), fruit_climate->harvest.c_str() );
    }
    if( deconstruct ) {
        deconstruct->check( id.c_str() );
    }

    if( !base_item.is_null() && bash.has_value() &&
        bash.value().drop_group != Item_spawn_data_EMPTY_GROUP ) {
        // in the future, maybe, if base_item would be used more widely,
        // there would be a reason to not error about it or make some boolean to permit it
        // but right now let's treat it as a bug
        debugmsg( R"(terrain %s defines "bash"->"items", but "item" is presented, which is unnecessary - bash result would be picked from %s uncrafting recipe.)",
                  id.c_str(), base_item.c_str() );
    }

    if( !base_item.is_null() && deconstruct.has_value() && !deconstruct.value().drop_group.is_null() ) {
        debugmsg( R"(terrain %s defines "deconstruct"->"items", but "item" is presented, which is unnecessary - deconstruction would be set as %s.)",
                  id.c_str(), base_item.c_str() );
    }

    if( !transforms_into.is_valid() ) {
        debugmsg( "invalid transforms_into %s for %s", transforms_into.c_str(), id.c_str() );
    }

    // Validate open/close transforms
    if( !open.is_valid() ) {
        debugmsg( "invalid terrain %s for opening %s", open.c_str(), id.c_str() );
    }
    if( !close.is_valid() ) {
        debugmsg( "invalid terrain %s for closing %s", close.c_str(), id.c_str() );
    }
    // Check transition consistency for opening/closing terrain. Has an obvious
    // exception for locked terrains - those aren't expected to be locked again
    if( open && open->close && open->close != id && !has_flag( ter_furn_flag::TFLAG_LOCKED ) ) {
        debugmsg( "opening terrain %s for %s doesn't reciprocate", open.c_str(), id.c_str() );
    }
    if( close && close->open && close->open != id && !has_flag( ter_furn_flag::TFLAG_LOCKED ) ) {
        debugmsg( "closing terrain %s for %s doesn't reciprocate", close.c_str(), id.c_str() );
    }

    // Validate curtain transforms
    if( has_examine( iexamine::curtains ) && !has_curtains() ) {
        debugmsg( "%s is a curtain, but has no curtain_transform", id.c_str() );
    }
    if( !has_examine( iexamine::curtains ) && has_curtains() ) {
        debugmsg( "%s is not a curtain, but has curtain_transform", id.c_str() );
    }
    if( !curtain_transform.is_empty() && !curtain_transform.is_valid() ) {
        debugmsg( "%s has invalid curtain transform target %s", id.c_str(), curtain_transform.c_str() );
    }

    // Validate generic transforms
    if( transforms_into && transforms_into == id ) {
        debugmsg( "%s transforms_into itself", id.c_str() );
    }

    for( const emit_id &e : emissions ) {
        if( !e.is_valid() ) {
            debugmsg( "ter %s has invalid emission %s set", id.c_str(), e.str().c_str() );
        }
    }
    if( has_flag( ter_furn_flag::TFLAG_EASY_DECONSTRUCT ) && !deconstruct ) {
        debugmsg( "ter %s has EASY_DECONSTRUCT flag but cannot be deconstructed",
                  id.c_str() );
    }
}

bool furn_t::is_movable() const
{
    return move_str_req >= 0;
}

void furn_t::load( const JsonObject &jo, const std::string &src )
{
    map_data_common_t::load( jo, src );
    mandatory( jo, was_loaded, "move_cost_mod", movecost );
    mandatory( jo, was_loaded, "required_str", move_str_req );
    optional( jo, was_loaded, "mass", mass, 1000_kilogram );
    optional( jo, was_loaded, "fall_damage_reduction", fall_damage_reduction, 0 );
    int legacy_bonus_fire_warmth_feet = units::to_legacy_bodypart_temp_delta( bonus_fire_warmth_feet );
    optional( jo, was_loaded, "bonus_fire_warmth_feet", legacy_bonus_fire_warmth_feet, 300 );
    bonus_fire_warmth_feet = units::from_legacy_bodypart_temp_delta( legacy_bonus_fire_warmth_feet );
    optional( jo, was_loaded, "keg_capacity", keg_capacity, volume_reader(), 0_ml );
    optional( jo, was_loaded, "max_volume", max_volume, volume_reader(),
              default_tile_volume );
    optional( jo, was_loaded, "crafting_pseudo_item", crafting_pseudo_item, itype_id() );
    optional( jo, was_loaded, "deployed_item", deployed_item );
    load_symbol_color( jo, "furniture " + id.str() );

    optional( jo, was_loaded, "open", open, string_id_reader<furn_t> {}, furn_str_id::NULL_ID() );
    optional( jo, was_loaded, "close", close, string_id_reader<furn_t> {}, furn_str_id::NULL_ID() );

    optional( jo, was_loaded, "lockpick_result", lockpick_result, string_id_reader<furn_t> {},
              furn_str_id::NULL_ID() );

    oxytorch = cata::make_value<activity_data_furn>();
    if( jo.has_object( "oxytorch" ) ) {
        oxytorch->load( jo.get_object( "oxytorch" ) );
    }

    boltcut = cata::make_value<activity_data_furn>();
    if( jo.has_object( "boltcut" ) ) {
        boltcut->load( jo.get_object( "boltcut" ) );
    }

    hacksaw = cata::make_value<activity_data_furn>();
    if( jo.has_object( "hacksaw" ) ) {
        hacksaw->load( jo.get_object( "hacksaw" ) );
    }

    prying = cata::make_value<activity_data_furn>();
    if( jo.has_object( "prying" ) ) {
        prying->load( jo.get_object( "prying" ) );
    }

    if( jo.has_object( "bash" ) ) {
        bool bash_loaded = !!bash;
        if( !bash_loaded ) {
            bash.emplace();
        }
        bash->load( jo.get_object( "bash" ), bash_loaded, "furniture " + id.str() );
    }
    if( jo.has_object( "deconstruct" ) ) {
        bool deconstruct_loaded = !!deconstruct;
        if( !deconstruct_loaded ) {
            deconstruct.emplace();
        }
        deconstruct->load( jo.get_object( "deconstruct" ), deconstruct_loaded, "furniture " + id.str() );
    }

    if( jo.has_object( "workbench" ) ) {
        workbench = cata::make_value<furn_workbench_info>();
        workbench->load( jo, "workbench" );
    }
    if( jo.has_object( "plant_data" ) ) {
        plant = cata::make_value<plant_data>();
        plant->load( jo, "plant_data", src );
    }
    if( jo.has_float( "surgery_skill_multiplier" ) ) {
        surgery_skill_multiplier = cata::make_value<float>( jo.get_float( "surgery_skill_multiplier" ) );
    }
}

bool furn_t::is_smashable() const
{
    return bash && !bash->bash_below;
}

void furn_t::check() const
{
    map_data_common_t::check();
    if( bash ) {
        bash->check( id.c_str() );
    }
    if( deconstruct ) {
        deconstruct->check( id.c_str() );
    }

    if( !base_item.is_null() && bash.has_value() &&
        bash.value().drop_group != Item_spawn_data_EMPTY_GROUP ) {
        debugmsg( R"(furniture %s defines "bash"->"items", but "item" is presented, which is unnecessary - bash result would be picked from %s uncrafting recipe.)",
                  id.c_str(), base_item.c_str() );
    }

    if( !base_item.is_null() && deconstruct.has_value() && !deconstruct.value().drop_group.is_null() ) {
        debugmsg( R"(furniture %s defines "deconstruct"->"items", but "item" is presented, which is unnecessary - deconstruction would be set as %s.)",
                  id.c_str(), base_item.c_str() );
    }

    if( !open.is_valid() ) {
        debugmsg( "invalid furniture %s for opening %s", open.c_str(), id.c_str() );
    }
    if( !close.is_valid() ) {
        debugmsg( "invalid furniture %s for closing %s", close.c_str(), id.c_str() );
    }
    for( const emit_id &e : emissions ) {
        if( !e.is_valid() ) {
            debugmsg( "furn %s has invalid emission %s set", id.c_str(),
                      e.str().c_str() );
        }
    }
    if( plant && !plant->transform.is_valid() ) {
        debugmsg( "Invalid furniture %s for plant transform in furn %s", plant->transform.c_str(),
                  id.c_str() );
    }
    if( plant && !plant->base.is_valid() ) {
        debugmsg( "Invalid furniture %s for plant base in furn %s", plant->base.c_str(), id.c_str() );
    }
    if( plant ) {
        if( plant->max_water_storage < 0 ) {
            debugmsg( "%s: plant_data max_water_storage must be >= 0", id.c_str() );
        }
        if( plant->water_consumption_multiplier <= 0.0f ) {
            debugmsg( "%s: plant_data water_consumption_multiplier must be > 0", id.c_str() );
        }
    }
}

int activity_byproduct::roll( const ccb::sim::WorldRuntime *world ) const
{
    return count + ccb::sim::random::range( world,  random_min, random_max );
}

void activity_byproduct::load( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "item", item );

    if( jo.has_int( "count" ) ) {
        mandatory( jo, was_loaded, "count", count );
        count = std::max( 0, count );
    } else if( jo.has_array( "count" ) ) {
        std::vector<int> count_random = jo.get_int_array( "count" );
        random_min = std::max( 0, count_random[0] );
        random_max = std::max( 0, count_random[1] );
        if( random_min > random_max ) {
            std::swap( random_min, random_max );
        }
    }
}

void activity_byproduct::deserialize( const JsonObject &jo )
{
    load( jo );
}

void pry_data::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "prying_nails", prying_nails );

    optional( jo, was_loaded, "difficulty", difficulty );
    optional( jo, was_loaded, "prying_level", prying_level );

    optional( jo, was_loaded, "noisy", noisy );
    optional( jo, was_loaded, "alarm", alarm );
    optional( jo, was_loaded, "breakable", breakable );

    optional( jo, was_loaded, "failure", failure );
}

void pry_data::deserialize( const JsonObject &jo )
{
    load( jo );
}

void activity_data_common::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "duration", duration_, 1_seconds );
    optional( jo, was_loaded, "message", message_ );
    optional( jo, was_loaded, "sound", sound_ );

    optional( jo, was_loaded, "byproducts", byproducts_ );

    optional( jo, was_loaded, "prying_data", prying_data_ );
}

void activity_data_ter::load( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "result", result_ );
    activity_data_common::load( jo );
    valid_ = true;
}

void activity_data_furn::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "result", result_, furn_str_id::NULL_ID() );
    activity_data_common::load( jo );
    valid_ = true;
}
