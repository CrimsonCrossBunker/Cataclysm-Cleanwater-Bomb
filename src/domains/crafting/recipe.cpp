#include "domains/crafting/recipe.h"

#include "domains/crafting/build_reqs.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <sstream>
#include <unordered_map>

#include "domains/combat/bonuses.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cartesian_product.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/crafting/recipe_split_internal.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_group.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/mapgen_parameter.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/output_text.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/string_id_utils.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/world_ui_session.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"


static const itype_id itype_atomic_coffeepot( "atomic_coffeepot" );
static const itype_id itype_hotplate( "hotplate" );
static const std::string flag_FULL_MAGAZINE( "FULL_MAGAZINE" );

std::string recipe::get_description( const Character &crafter ) const
{
    std::string desc = description.translated();
    parse_tags( desc, crafter, crafter );
    return desc;
}

int recipe::get_difficulty( const Character &crafter ) const
{
    if( is_practice() && skill_used ) {
        return clamp( static_cast<int>( ccb::domains::character::get_all_skills( crafter ).get_skill_level( skill_used ) ),
                      practice_data->min_difficulty, practice_data->max_difficulty );
    } else {
        return difficulty;
    }
}

int recipe::get_skill_cap() const
{
    if( is_practice() ) {
        return practice_data->skill_limit - 1;
    } else {
        return difficulty * 1.25;
    }
}

crafting_cost_context crafting_cost_context::for_recipe( const Character &guy,
        const recipe &rec )
{
    return { ccb::domains::character::book_bonuses_nearby( guy ), compute_tool_speeds( rec, guy ) };
}

crafting_cost_context crafting_cost_context::for_proficiencies( const Character &guy )
{
    return { ccb::domains::character::book_bonuses_nearby( guy ), {} };
}

time_duration recipe::batch_duration( const Character &guy, const crafting_cost_context &ctx,
                                      int batch, float multiplier,
                                      size_t assistants ) const
{
    return time_duration::from_turns( batch_time( guy, batch, multiplier, assistants, ctx ) / 100 );
}

time_duration recipe::time_to_craft( const Character &guy, const crafting_cost_context &ctx,
                                     recipe_time_flag flags ) const
{
    return time_duration::from_moves( time_to_craft_moves( guy, ctx, flags ) );
}

int64_t recipe::time_to_craft_moves( const Character &guy, const crafting_cost_context &ctx,
                                     recipe_time_flag flags ) const
{
    if( flags == recipe_time_flag::ignore_proficiencies ) {
        if( has_steps() ) {
            double total = 0.0;
            for( const recipe_step &s : steps_ ) {
                total += s.time;
            }
            return static_cast<int64_t>( total );
        }
        return time;
    }
    if( has_steps() ) {
        double total = 0.0;
        for( const recipe_step &s : steps_ ) {
            total += s.time * proficiency_time_maluses_for_step( guy, s, ctx.books );
        }
        return static_cast<int64_t>( total );
    }
    return time * proficiency_time_maluses( guy, ctx.books );
}

double batch_savings::apply( double time, int batch_size ) const
{
    if( const linear *lin = std::get_if<linear>( &data ) ) {
        int reps = std::ceil( batch_size / static_cast<double>( lin->max_batch.value_or( batch_size ) ) );
        return ( reps * lin->offset ) + ( batch_size * ( time - lin->offset ) );
    }
    if( const logistic *log = std::get_if<logistic>( &data ) ) {
        if( log->rscale == 0.0f ) {
            return time * batch_size;
        }
        double ret = 0.0;
        // recipe benefits from batching, so batching scale factor needs to be calculated
        // At batch_rsize, incremental time increase is 99.5% of batch_rscale
        const double scale = log->rsize / 6.0f;
        for( int x = 0; x < batch_size; x++ ) {
            // scaled logistic function output
            const double logf = ( 2.0 / ( 1.0 + std::exp( -( x / scale ) ) ) ) - 1.0;
            ret += time * ( 1.0 - ( log->rscale * logf ) );
        }
        return ret;
    }
    return time * batch_size;
}

int64_t recipe::batch_time( const Character &guy, int batch, float multiplier,
                            size_t assistants, const crafting_cost_context &ctx ) const
{
    // 1.0f is full speed
    // 0.33f is 1/3 speed
    if( multiplier == 0.0f ) {
        // If an item isn't craftable in the dark, show the time to complete as if you could craft it
        multiplier = 1.0f;
    }

    const std::vector<float> &ts = ctx.tool_speeds;
    double total_time;

    if( has_steps() ) {
        total_time = 0.0;
        for( size_t i = 0; i < steps_.size(); ++i ) {
            const recipe_step &s = steps_[i];
            double step_time = s.time * proficiency_time_maluses_for_step( guy, s, ctx.books );
            if( i < ts.size() ) {
                step_time *= ts[i];
            }
            step_time /= multiplier;
            total_time += s.batch_info.apply( step_time, batch );
        }
    } else {
        const double local_time = static_cast<double>( time_to_craft_moves( guy, ctx ) ) / multiplier;
        total_time = batch_info.apply( local_time, batch );
    }

    //Assistants can decrease the time for production but never less than that of one unit
    if( assistants == 1 ) {
        total_time = total_time * .75;
    } else if( assistants >= 2 ) {
        total_time = total_time * .60;
    }
    // Single-item floor: total can't be less than crafting one unit.
    // For step recipes with tool speed, the floor must also be speed-aware.
    double single_time;
    if( has_steps() && !ts.empty() ) {
        single_time = 0.0;
        for( size_t i = 0; i < steps_.size(); ++i ) {
            const recipe_step &s = steps_[i];
            double st = s.time * proficiency_time_maluses_for_step( guy, s, ctx.books );
            if( i < ts.size() ) {
                st *= ts[i];
            }
            st /= multiplier;
            single_time += s.batch_info.apply( st, 1 );
        }
    } else {
        single_time = static_cast<double>( time_to_craft_moves( guy, ctx ) ) / multiplier;
    }
    if( total_time < single_time ) {
        total_time = single_time;
    }

    return static_cast<int64_t>( total_time );
}

bool recipe::has_flag( const std::string &flag_name ) const
{
    return flags.count( flag_name );
}

static void set_new_comps( item &newit, int amount, item_components *used, bool is_food,
                           bool is_cooked, const time_point &now )
{
    if( is_food ) {
        newit.components = *used;
        newit.recipe_charges = amount;
    } else {
        newit.components = used->split( amount, 0, is_cooked, now );
    }
}

std::vector<item> recipe::create_result( bool set_components, bool is_food,
        item_components *used, time_point turn ) const
{
    item newit( result_, turn );

    if( !variant().empty() ) {
        ccb::domains::items::set_itype_variant( newit,  variant() );
    }

    if( newit.has_flag( flag_VARSIZE ) ) {
        newit.set_flag( flag_FIT );
    }

    // Newly-crafted items are perfect by default. Inspect their materials to see if they shouldn't be
    if( used ) {
        ccb::domains::items::inherit_flags( newit,  *used, *this );
    }

    for( const flag_id &flag : flags_to_delete ) {
        newit.unset_flag( flag );
    }

    // If the recipe has a `FULL_MAGAZINE` flag, fill it with ammo
    if( newit.is_magazine() && has_flag( flag_FULL_MAGAZINE ) ) {
        if( const std::optional<ammotype> at = ccb::domains::items::ammotype_of( newit.ammo_default() ) ) {
            newit.ammo_set( newit.ammo_default(),
                            ccb::domains::items::ammo_capacity( newit, *at, false,
                                    newit.runtime_state().world ) );
        }
    }

    // if the first component has compatible pockets, try to preserve the contents
    if( used && !used->empty() ) {
        const item_components::type_vector_pair &first_component_pair = *used->begin();

        if( first_component_pair.second.size() == 1 ) {
            const item &first_component = first_component_pair.second.front();

            if( !first_component.get_contents().empty() ) {
                newit.get_contents().combine( first_component.get_contents(), true );
            }
        }
    }

    int amount = charges ? *charges : 1;

    bool is_cooked = hot_result() || removes_raw();
    if( set_components ) {
        set_new_comps( newit, amount, used, is_food, is_cooked, turn );
    }

    if( contained ) {
        newit = ccb::domains::items::in_container( newit,  container, amount, sealed, container_variant );
        return { newit };
    } else if( newit.count_by_charges() ) {
        newit.charges = amount;
        return { newit };
    } else {
        std::vector<item> items;
        for( int i = 0; i < amount; i++ ) {
            if( set_components ) {
                set_new_comps( newit, amount, used, is_food, is_cooked, turn );
            }
            items.push_back( newit );
        }
        return items;
    }
}

std::vector<item> recipe::create_results( int batch, item_components *used, time_point turn ) const
{
    std::vector<item> items;

    for( int i = 0; i < batch; i++ ) {
        item_components batch_comps;
        item temp( result_ );
        bool is_uncraftable = recipe_dictionary::get_uncraft( result_ ) && !result_->count_by_charges() &&
                              is_reversible();
        bool is_food_no_override = temp.is_food() && !temp.has_flag( flag_NUTRIENT_OVERRIDE );
        bool set_components = used && ( is_uncraftable || is_food_no_override );
        bool is_cooked = hot_result() || removes_raw();
        if( set_components ) {
            batch_comps = used->split( batch, i, is_cooked, turn );
        }
        for( int j = 0; j < result_mult; j++ ) {
            item_components mult_comps = batch_comps.split( result_mult, j, is_cooked, turn );
            std::vector<item> newits = create_result( set_components, temp.is_food(), &mult_comps, turn );

            if( !result_->count_by_charges() ) {
                items.reserve( items.size() + newits.size() );
                items.insert( items.end(), newits.begin(), newits.end() );
            } else {
                for( const item &it : newits ) {
                    // try to combine batch results for liquid handling
                    auto found = std::find_if( items.begin(), items.end(), [it]( const item & rhs ) {
                        return ccb::domains::items::can_combine( it,  rhs );
                    } );
                    if( found != items.end() ) {
                        ccb::domains::items::combine( *(found),  it );
                    } else {
                        items.emplace_back( it );
                    }
                }
            }
        }
    }

    return items;
}

static void create_byproducts_legacy( const std::map<itype_id, int> &bplist,
                                      std::vector<item> &bps_out, int batch, time_point turn )
{
    for( const auto &e : bplist ) {
        item obj( e.first, turn, item::default_charges_tag{} );
        if( obj.has_flag( flag_VARSIZE ) ) {
            obj.set_flag( flag_FIT );
        }
        if( obj.count_by_charges() ) {
            obj.charges *= e.second * batch;
            bps_out.push_back( obj );
        } else {
            if( !ccb::domains::items::craft_has_charges( obj ) ) {
                obj.charges = 0;
            }
            for( int i = 0; i < e.second * batch; ++i ) {
                bps_out.push_back( obj );
            }
        }
    }
}

static void create_byproducts_group( const item_group_id &bplist, std::vector<item> &bps_out,
                                     int batch, time_point turn )
{
    std::vector<item> ret = item_group::items_from( bplist, turn );
    for( item &it : ret ) {
        if( it.count_by_charges() ) {
            it.charges *= batch;
        } else {
            if( !ccb::domains::items::craft_has_charges( it ) ) {
                it.charges = 0;
            }
            for( int i = 1; i < batch; ++i ) {
                bps_out.push_back( it );
            }
        }
    }
    bps_out.insert( bps_out.end(), ret.begin(), ret.end() );
}

std::vector<item> recipe::create_byproducts( int batch, time_point turn ) const
{
    std::vector<item> bps;
    if( !byproducts.empty() ) {
        create_byproducts_legacy( byproducts, bps, batch, turn );
    }
    if( !!byproduct_group ) {
        create_byproducts_group( *byproduct_group, bps, batch, turn );
    }
    return bps;
}

std::map<itype_id, int> recipe::get_byproducts() const
{
    std::map<itype_id, int> ret;
    if( !byproducts.empty() ) {
        for( const std::pair<const itype_id, int> &byproduct : byproducts ) {
            int count = byproduct.first->count_by_charges() ? byproduct.first->charges_default() : 1;
            ret.emplace( byproduct.first, byproduct.second * count );
        }
    }
    if( !!byproduct_group ) {
        std::vector<item> tmp = item_group::items_from( *byproduct_group );
        for( const item &i : tmp ) {
            if( i.count_by_charges() ) {
                ret.emplace( i.typeId(), i.charges );
            } else {
                ret.emplace( i.typeId(), 1 );
            }
        }
    }
    return ret;
}

bool recipe::has_byproducts() const
{
    return !byproducts.empty() || !!byproduct_group;
}

bool recipe::in_byproducts( const itype_id &it ) const
{
    return ( !byproducts.empty() && byproducts.find( it ) != byproducts.end() ) ||
           ( !!byproduct_group && item_group::group_contains_item( *byproduct_group, it ) );
}

bool recipe::npc_can_craft( std::string & ) const
{
    return true;
}

bool recipe::has_attention_steps() const
{
    for( const recipe_step &s : steps_ ) {
        if( s.attention != step_attention::none ) {
            return true;
        }
    }
    return false;
}

bool recipe::has_remaining_attention_steps( int from_step ) const
{
    if( from_step < 0 ) {
        from_step = 0;
    }
    for( int i = from_step; i < static_cast<int>( steps_.size() ); ++i ) {
        if( steps_[i].attention != step_attention::none ) {
            return true;
        }
    }
    return false;
}

bool recipe::is_practice() const
{
    return practice_data.has_value();
}

bool recipe::is_nested() const
{
    return !nested_category_data.empty();
}

bool recipe::is_blueprint() const
{
    return !blueprint.is_empty();
}

const update_mapgen_id &recipe::get_blueprint() const
{
    return blueprint;
}

const translation &recipe::blueprint_name() const
{
    return bp_name;
}

const translation &recipe::blueprint_parameter_ui_string(
    const std::string &param_name, const cata_variant &arg_value ) const
{
    auto param = bp_parameter_names.find( param_name );
    if( param == bp_parameter_names.end() ) {
        debugmsg( "Parameter name %s missing from bp_parameter_names in %s",
                  param_name, ident().str() );
        static const translation error = to_translation( "[bad param name]" );
        return error;
    }

    const TranslationMap &translations = param->second;
    auto arg = translations.find( arg_value.get_string() );
    if( arg == translations.end() ) {
        debugmsg( "Argument value %s missing from bp_parameter_names[\"%s\"] in %s",
                  arg_value.get_string(), param_name, ident().str() );
        static const translation error = to_translation( "[bad argument value]" );
        return error;
    }

    return arg->second;
}

const std::vector<itype_id> &recipe::blueprint_resources() const
{
    return bp_resources;
}

const std::vector<std::pair<std::string, int>> &recipe::blueprint_provides() const
{
    return bp_provides;
}

const std::vector<std::pair<std::string, int>>  &recipe::blueprint_requires() const
{
    return bp_requires;
}

const std::vector<std::pair<std::string, int>>  &recipe::blueprint_excludes() const
{
    return bp_excludes;
}

const parameterized_build_reqs &recipe::blueprint_build_reqs() const
{
    if( !bp_build_reqs ) {
        cata_fatal( "Accessing absent blueprint_build_reqs in recipe %s", ident().str() );
    }
    return *bp_build_reqs;
}

bool recipe::removes_raw() const
{
    item result( result_ );
    return result.is_comestible() && !result.has_flag( flag_RAW );
}

rot_inherit_mode recipe::get_rot_inherit() const
{
    return rot_inherit_;
}

bool recipe::hot_result() const
{
    // Check if the recipe tools make this food item hot upon making it.
    // We don't actually know which specific tool the player used/will use here, but
    // we're checking for a class of tools; because of the way requirements
    // processing works, the "surface_heat" id gets nuked into an actual
    // list of tools, see data/json/requirements/cooking_tools.json.
    //
    // Currently it's checking for a hotplate because that's a
    // suitable item in both the "surface_heat" and "water_boiling_heat"
    // tools, and it's usually the first item in a list of tools so if this
    // does get heated we'll find it right away.
    //
    // Atomic coffee is an outlier in that it is a hot drink that cannot be crafted
    // with any of the usual tools except the atomic coffee maker, which is why
    // the check includes this tool in addition to the hotplate.
    //
    // TODO: Make this less of a hack
    if( ccb::domains::items::has_temperature( item( result_ ) ) ) {
        const requirement_data::alter_tool_comp_vector &tool_lists = simple_requirements().get_tools();
        for( const std::vector<tool_comp> &tools : tool_lists ) {
            for( const tool_comp &t : tools ) {
                if( ( t.type == itype_hotplate ) || ( t.type == itype_atomic_coffeepot ) ) {
                    return true;
                }
            }
        }
    }
    return false;
}

int recipe::makes_amount() const
{
    int makes = 1;
    if( charges.has_value() ) {
        makes = charges.value();
    } else if( item::count_by_charges( result_ ) ) {
        makes = item::find_type( result_ )->charges_default();
    }
    return makes * result_mult;
}

void recipe::incorporate_build_reqs()
{
    if( !bp_build_reqs ) {
        bp_build_reqs = cata::make_value<parameterized_build_reqs>();
    }

    for( std::pair<const mapgen_arguments, build_reqs> &p : bp_build_reqs->reqs_by_parameters ) {
        build_reqs &reqs = p.second;
        reqs.time += time;

        for( const std::pair<const skill_id, int> &p : required_skills ) {
            int &val = reqs.skills[p.first];
            val = std::max( val, p.second );
        }

        reqs.consolidate( reqs_internal, reqs_external );
    }
}

void batch_savings::deserialize( const JsonValue &jv )
{
    if( jv.test_array() ) {
        JsonArray ja = jv.get_array();
        logistic ret;
        ja.read( 0, ret.rscale );
        ret.rscale /= 100.0;
        ja.read( 1, ret.rsize );
        data = ret;
        if( ret.rscale > 1.0 || ret.rscale <= 0.0 || ret.rsize < 1 ) {
            jv.throw_error( "Invalid batch factors" );
        }
        return;
    }
    JsonObject jo = jv.get_object();
    std::string mode = jo.get_string( "mode" );
    if( mode == "linear" ) {
        linear ret;
        mandatory( jo, false, "setup", ret.offset, time_duration_as_moves_reader{} );
        optional( jo, false, "max", ret.max_batch );
        if( ret.max_batch.value_or( 1 ) < 1 ) {
            jo.throw_error( "Invalid max value" );
        }
        data = ret;
    } else if( mode == "logistic" ) {
        logistic ret;
        mandatory( jo, false, "percent", ret.rscale, percentile_reader{0, 100} );
        mandatory( jo, false, "at", ret.rsize, numeric_bound_reader{1} );
        data = ret;
    } else {
        jo.throw_error( string_format( "Unrecognized mode %s", mode ) );
    }
}

void vitamin_resource_cost::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "vitamin", vitamin );
    mandatory( jo, false, "value", value, numeric_bound_reader<int> { 0 } );
    optional( jo, false, "safe_level", safe_level );
}

void character_resource_costs::deserialize( const JsonObject &jo )
{
    *this = {};

    optional( jo, false, "mana", mana, numeric_bound_reader<int> { 0 } );
    optional( jo, false, "stamina", stamina, numeric_bound_reader<int> { 0 } );
    optional( jo, false, "vitamins", vitamins );

    std::set<vitamin_id> loaded_vitamins;
    for( const vitamin_resource_cost &resource : vitamins ) {
        if( !loaded_vitamins.insert( resource.vitamin ).second ) {
            jo.throw_error( string_format( "duplicate vitamin character resource '%s'",
                                           resource.vitamin.str() ) );
        }
    }
}

void recipe_proficiency::deserialize( const JsonObject &jo )
{
    load( jo );
}

void recipe_proficiency::load( const JsonObject &jo )
{
    jo.read( "proficiency", id );
    jo.read( "required", required );
    jo.read( "time_multiplier", time_multiplier );
    _skill_penalty_assigned = jo.read( "skill_penalty", skill_penalty );
    jo.read( "learning_time_multiplier", learning_time_mult );
    jo.read( "max_experience", max_experience );

    // TODO: Remove at some point
    if( jo.has_number( "fail_multiplier" ) ) {
        debugmsg( "Proficiency %s in a recipe uses 'fail_multiplier' instead of 'skill_penalty'",
                  id.c_str() );
        jo.read( "fail_multiplier", skill_penalty );
        skill_penalty -= 1;
    }
}

void book_recipe_data::deserialize( const JsonObject &jo )
{
    load( jo );
}

void book_recipe_data::load( const JsonObject &jo )
{
    jo.read( "skill_level", skill_req );
    jo.read( "recipe_name", alt_name );
    jo.read( "hidden", hidden );
}

void practice_recipe_data::deserialize( const JsonObject &jo )
{
    load( jo );
}

void practice_recipe_data::load( const JsonObject &jo )
{
    jo.read( "min_difficulty", min_difficulty );
    if( !jo.read( "max_difficulty", max_difficulty ) ) {
        max_difficulty = MAX_SKILL - 1;
    }
    if( !jo.read( "skill_limit", skill_limit ) ) {
        skill_limit = MAX_SKILL;
    }
}
