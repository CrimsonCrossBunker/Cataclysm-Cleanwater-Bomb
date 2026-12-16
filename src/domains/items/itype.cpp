#include "domains/items/itype.h"

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/map/coords_fwd.h"
#include "domains/combat/damage.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "domains/items/ammo.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/systems/debug.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "item.h"
#include "core/map_fwd.h"
#include "domains/items/material.h"
#include "domains/systems/options.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"

static const flag_id json_flag_CAN_HAVE_CHARGES( "CAN_HAVE_CHARGES" );

std::string gunmod_location::name() const
{
    // Yes, currently the name is just the translated id.
    return _( _id );
}

void gun_modifier_data::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "name", name_ );
    mandatory( jo, false, "amount", qty_ );
    optional( jo, false, "flags", flags_ );
}

std::string islot_book::recipe_with_description_t::name( const ccb::sim::WorldRuntime *const wr ) const
{
    if( optional_name ) {
        return optional_name->translated();
    } else {
        return recipe->result_name( /*decorated=*/true, wr );
    }
}

namespace io
{
template<>
std::string enum_to_string<condition_type>( condition_type data )
{
    switch( data ) {
        case condition_type::FLAG:
            return "FLAG";
        case condition_type::VITAMIN:
            return "VITAMIN";
        case condition_type::COMPONENT_ID:
            return "COMPONENT_ID";
        case condition_type::COMPONENT_ID_SUBSTRING:
            return "COMPONENT_ID_SUBSTRING";
        case condition_type::VAR:
            return "VAR";
        case condition_type::SNIPPET_ID:
            return "SNIPPET_ID";
        case condition_type::num_condition_types:
            break;
    }
    cata_fatal( "Invalid condition_type" );
}

template<>
std::string enum_to_string<itype_variant_kind>( itype_variant_kind data )
{
    switch( data ) {
        case itype_variant_kind::gun:
            return "gun";
        case itype_variant_kind::generic:
            return "generic";
        case itype_variant_kind::drug:
            return "drug";
        case itype_variant_kind::last:
            debugmsg( "Invalid variant type!" );
            return "";
    }
    return "";
}
} // namespace io

const material_type &itype::get_base_material() const
{
    const material_type *m = &material_id::NULL_ID().obj();
    int portion = 0;
    for( const std::pair<const material_id, int> &mat : materials ) {
        if( mat.second > portion ) {
            portion = mat.second;
            m = &mat.first.obj();
        }
    }
    // Material portions all equal / not specified. Select first material.
    if( portion == 1 ) {
        return *default_mat;
    }
    return *m;
}

struct fuel_explosion_data itype::get_explosion_data() const {
    return get_base_material().get_fuel_data().explosion_data;
}

std::string itype::get_item_type_string() const
{
    if( tool ) {
        return "TOOL";
    } else if( comestible ) {
        return "FOOD";
    } else if( armor ) {
        return "ARMOR";
    } else if( book ) {
        return "BOOK";
    } else if( gun ) {
        return "GUN";
    } else if( bionic ) {
        return "BIONIC";
    } else if( ammo ) {
        return "AMMO";
    }
    return "misc";
}

std::string itype::item_measure_prefix( unsigned int quantity ) const
{
    const std::string option = options_manager::get_option<std::string>(
                                   DynamicDataLoader::get_instance().options(), "MEASURE_PREFIX" );
    std::string fmt;
    if( option == "both" ) {
        fmt = "%1$s,%2$d";
    } else if( option == "unit" ) {
        fmt = "%1$s";
    } else {
        return std::to_string( quantity );
    }
    if( display_type == item_display_type::BY_WEIGHT ) {
        return string_format( fmt, weight_to_string( weight * quantity, true, true ), quantity );
    } else if( display_type == item_display_type::BY_VOLUME ) {
        units::volume volume_per_charge = volume;
        if( count_by_charges() && stack_size > 0 ) {
            volume_per_charge = volume / stack_size;
        }
        return string_format( fmt, vol_to_string( volume_per_charge * quantity, true, true ), quantity );
    } else if( display_type == item_display_type::BY_LENGTH ) {
        // Note: item::length() has some special cases where this might not work well!
        return string_format( fmt, length_to_string( longest_side * quantity, true ), quantity );
    }
    return std::to_string( quantity );
}

std::string itype::nname( unsigned int quantity ) const
{
    // Always use singular form for liquids.
    // (Maybe gases too?  There are no gases at the moment)
    if( phase == phase_id::LIQUID ) {
        quantity = 1;
    }
    return name.translated( quantity );
}

int itype::damage_level( int damage ) const
{
    if( damage == 0 ) {
        return 0;
    }
    // Items with no damage range (ammo, liquid/gas comestibles) have no
    // meaningful damage level; also guards the division below.
    if( damage_max() == 0 ) {
        return 5;
    }
    return std::clamp( 1 + 4 * damage / damage_max(), 0, 5 );
}

bool itype::has_any_quality( std::string_view quality ) const
{
    return std::any_of( qualities.begin(),
    qualities.end(), [&quality]( const auto & e ) {
        return lcmatch( e.first->name, quality );
    } ) || std::any_of( charged_qualities.begin(),
    charged_qualities.end(), [&quality]( const auto & e ) {
        return lcmatch( e.first->name, quality );
    } );
}

int itype::charges_default() const
{
    if( tool && tool->def_charges > 0 ) {
        return tool->def_charges;
    } else if( comestible && comestible->def_charges > 0 ) {
        return comestible->def_charges;
    } else if( ammo && ammo->def_charges > 0 ) {
        return ammo->def_charges;
    }
    return count_by_charges() ? 1 : 0;
}

int itype::charges_to_use() const
{
    if( tool ) {
        return tool->charges_per_use;
    } else if( comestible ) {
        return 1;
    }
    return 0;
}

int itype::charges_per_volume( const units::volume &vol ) const
{
    if( volume == 0_ml ) {
        // TODO: items should not have 0 volume at all!
        return item::INFINITE_CHARGES;
    }
    return ( count_by_charges() ? stack_size : 1 ) * vol / volume;
}

// Members of iuse struct, which is slowly morphing into a class.
bool itype::has_use() const
{
    return !use_methods.empty();
}

bool itype::has_flag( const flag_id &flag ) const
{
    return item_tags.count( flag );
}

const itype::FlagsSetType &itype::get_flags() const
{
    return item_tags;
}

bool itype::can_use( const std::string &iuse_name ) const
{
    return get_use( iuse_name ) != nullptr;
}

const use_function *itype::get_use( const std::string &iuse_name ) const
{
    const auto iter = use_methods.find( iuse_name );
    return iter != use_methods.end() ? &iter->second : nullptr;
}

bool itype::has_tick( const std::string &iuse_name ) const
{
    return get_tick( iuse_name ) != nullptr;
}

const use_function *itype::get_tick( const std::string &iuse_name ) const
{
    const auto iter = tick_action.find( iuse_name );
    return iter != tick_action.end() ? &iter->second : nullptr;
}

int itype::tick( Character *p, item &it, map *here, const tripoint_bub_ms &pos ) const
{
    int charges_to_use = 0;
    for( const auto &method : tick_action ) {
        charges_to_use += method.second.call( p, it, here, pos ).value_or( 0 );
    }

    return charges_to_use;
}

static map *resolve_invoke_map( const Character *p, const item &it )
{
    if( p != nullptr && p->world() != nullptr &&
        p->world()->active_map_context() != nullptr ) {
        return &p->world()->current_map();
    }
    if( it.runtime_state().world != nullptr &&
        it.runtime_state().world->active_map_context() != nullptr ) {
        return &it.runtime_state().world->current_map();
    }
    return nullptr;
}

std::optional<int> itype::invoke( Character *p, item &it, const tripoint_bub_ms &pos ) const
{
    return itype::invoke( p, it, resolve_invoke_map( p, it ), pos );
}

const use_function *itype::get_default_use() const
{
    if( !has_use() ) {
        return nullptr;
    }
    const auto transform = use_methods.find( "transform" );
    return transform != use_methods.end() ? &transform->second : &use_methods.begin()->second;
}

static std::optional<int> invoke_use( const use_function &use, Character *p, item &it,
                                      map *here, const tripoint_bub_ms &pos,
                                      const item_activation_choices *choices = nullptr )
{
    if( p ) {
        const auto ret = use.can_call( *p, it, here, pos );
        if( !ret.success() ) {
            p->add_msg_if_player( m_info, ret.str() );
            return 0;
        }
    }
    return use.call( p, it, here, pos, choices );
}

std::optional<int> itype::invoke( Character *p, item &it, map *here,
                                  const tripoint_bub_ms &pos ) const
{
    const use_function *use = get_default_use();
    return use ? invoke_use( *use, p, it, here, pos ) : std::optional<int>( 0 );
}

std::optional<int> itype::invoke( Character *p, item &it, const tripoint_bub_ms &pos,
                                  const std::string &iuse_name ) const
{
    return itype::invoke( p, it, resolve_invoke_map( p, it ), pos, iuse_name );
}

std::optional<int> itype::invoke( Character *p, item &it, map *here, const tripoint_bub_ms &pos,
                                  const std::string &iuse_name,
                                  const item_activation_choices *choices ) const
{
    const use_function *use = get_use( iuse_name );
    if( use == nullptr ) {
        debugmsg( "Tried to invoke %s on a %s, which doesn't have this use_function",
                  iuse_name, nname( 1 ) );
        return 0;
    }
    return invoke_use( *use, p, it, here, pos, choices );
}

std::string gun_type_type::name() const
{
    const itype_id gun_type_as_id( name_ );
    return gun_type_as_id.is_valid()
           ? gun_type_as_id->nname( 1 )
           : pgettext( "gun_type_type", name_.c_str() );
}

bool itype::can_have_charges() const
{
    if( count_by_charges() ) {
        return true;
    }
    if( tool && tool->max_charges > 0 ) {
        return true;
    }
    if( gun && gun->clip > 0 ) {
        return true;
    }
    if( has_flag( json_flag_CAN_HAVE_CHARGES ) ) {
        return true;
    }
    return false;
}

bool itype::is_basic_component() const
{
    for( const auto &mat : materials ) {
        if( mat.first->salvaged_into() && *mat.first->salvaged_into() == get_id() ) {
            return true;
        }
    }
    return false;
}

const std::vector<std::pair<flag_id, time_duration>> &islot_seed::get_growth_stages() const
{
    return growth_stages;
}

const std::vector<time_duration> &islot_seed::get_cumulative_stage_thresholds() const
{
    return cumulative_stage_thresholds;
}

int islot_seed::get_mature_stage_idx() const
{
    return mature_stage_idx;
}

int islot_seed::get_harvest_stage_idx() const
{
    return harvest_stage_idx;
}

int islot_seed::get_overgrown_stage_idx() const
{
    return overgrown_stage_idx;
}

units::temperature islot_seed::get_growth_temp() const
{
    return climate ? units::from_celsius( climate->base_c ) : growth_temp;
}

void islot_seed::finalize()
{
    cumulative_stage_thresholds.clear();
    cumulative_stage_thresholds.reserve( growth_stages.size() );
    time_duration acc = 0_seconds;
    for( const auto &stage : growth_stages ) {
        acc += stage.second;
        cumulative_stage_thresholds.push_back( acc );
    }

    mature_stage_idx = -1;
    harvest_stage_idx = -1;
    overgrown_stage_idx = -1;
    for( int i = 0; i < static_cast<int>( growth_stages.size() ); ++i ) {
        const std::string &flag = growth_stages[i].first.str();
        if( flag == "GROWTH_MATURE" ) {
            mature_stage_idx = i;
        } else if( flag == "GROWTH_HARVEST" ) {
            harvest_stage_idx = i;
        } else if( flag == "GROWTH_OVERGROWN" ) {
            overgrown_stage_idx = i;
        }
    }
}

int islot_armor::avg_env_resist() const
{
    int acc = 0;
    for( const armor_portion_data &datum : data ) {
        acc += datum.env_resist;
    }
    if( data.empty() ) {
        return 0;
    }
    return acc / data.size();
}

int islot_armor::avg_env_resist_w_filter() const
{
    int acc = 0;
    for( const armor_portion_data &datum : data ) {
        acc += datum.env_resist_w_filter;
    }
    if( data.empty() ) {
        return 0;
    }
    return acc / data.size();
}

float islot_armor::avg_thickness() const
{
    float acc = 0;
    for( const armor_portion_data &datum : data ) {
        acc += datum.avg_thickness;
    }
    if( data.empty() ) {
        return 0;
    }
    return acc / data.size();
}

int armor_portion_data::max_coverage( bodypart_str_id bp ) const
{
    if( bp->sub_parts.empty() ) {
        // if the location doesn't have subparts then its always 100 coverage
        return 100;
    }

    int primary_max_coverage = 0;
    int secondary_max_coverage = 0;
    for( const sub_bodypart_str_id &sbp : sub_coverage ) {
        if( bp.id() == sbp->parent.id() && !sbp->secondary ) {
            // add all sublocations that share the same parent limb
            primary_max_coverage += sbp->max_coverage;
        }

        if( bp.id() == sbp->parent.id() && sbp->secondary ) {
            // add all sublocations that share the same parent limb
            secondary_max_coverage += sbp->max_coverage;
        }
    }

    // return the max of primary or hanging sublocations (this only matters for hanging items on chest)
    const int coverage = std::max( primary_max_coverage, secondary_max_coverage );
    return covers_all ? std::min( 100, coverage ) : coverage;
}

bool armor_portion_data::should_consolidate( const armor_portion_data &l,
        const armor_portion_data &r )
{
    //check if the following are equal:
    return l.encumber == r.encumber &&
           l.max_encumber == r.max_encumber &&
           l.volume_encumber_modifier == r.volume_encumber_modifier &&
           l.coverage == r.coverage &&
           l.cover_melee == r.cover_melee &&
           l.cover_ranged == r.cover_ranged &&
           l.cover_vitals == r.cover_vitals &&
           l.env_resist == r.env_resist &&
           l.breathability == r.breathability &&
           l.rigid == r.rigid &&
           l.comfortable == r.comfortable &&
           l.rigid_layer_only == r.rigid_layer_only &&
           l.materials == r.materials &&
           l.layers == r.layers;
}

int armor_portion_data::calc_encumbrance( units::mass weight, bodypart_id bp ) const
{
    // this function takes some fixed points for mass to encumbrance and interpolates them to get results for head encumbrance
    // TODO: Generalize this for other body parts (either with a modifier or separated point graphs)
    // TODO: Handle distributed weight

    int encumbrance = 0;

    std::map<units::mass, int> mass_to_encumbrance = bp->encumbrance_per_weight;

    std::map<units::mass, int>::iterator itt = mass_to_encumbrance.lower_bound( weight );

    if( itt == mass_to_encumbrance.begin() || itt == mass_to_encumbrance.end() ) {
        debugmsg( "Can't find a notable point to match this with" );
        return 100;
    }

    // get the bound below our given weight
    --itt;

    std::map<units::mass, int>::iterator next_itt = std::next( itt );

    // between itt and next_itt need to figure out how much and scale values
    float scale = static_cast<float>( weight.value() - itt->first.value() ) / static_cast<float>
                  ( next_itt->first.value() - itt->first.value() );

    // encumbrance is scaled by range between the two values
    encumbrance = itt->second + std::roundf( static_cast<float>( next_itt->second - itt->second ) *
                  scale );

    // then add some modifiers
    int multiplier = 100;
    int additional_encumbrance = 0;
    for( const encumbrance_modifier &em : encumber_modifiers ) {
        std::tuple<encumbrance_modifier_type, int> modifier = armor_portion_data::convert_descriptor_to_val(
                    em );
        if( std::get<0>( modifier ) == encumbrance_modifier_type::FLAT ) {
            additional_encumbrance += std::get<1>( modifier );
        } else if( std::get<0>( modifier ) == encumbrance_modifier_type::MULT ) {
            multiplier += std::get<1>( modifier );
        }
    }
    // modify by multiplier
    encumbrance = std::roundf( static_cast<float>( encumbrance ) * static_cast<float>
                               ( multiplier ) / 100.0f );
    // modify by flat
    encumbrance += additional_encumbrance;

    // cap encumbrance at least 1
    return std::max( encumbrance, 1 );
}

std::tuple<encumbrance_modifier_type, int> armor_portion_data::convert_descriptor_to_val(
    encumbrance_modifier em )
{
    // this is where the values for each of these exist
    switch( em ) {
        case encumbrance_modifier::IMBALANCED:
        case encumbrance_modifier::RESTRICTS_NECK:
            return { encumbrance_modifier_type::FLAT, 10 };
        case encumbrance_modifier::WELL_SUPPORTED:
            return { encumbrance_modifier_type::MULT, -20 };
        case encumbrance_modifier::NONE:
            return { encumbrance_modifier_type::FLAT, 0 };
        case encumbrance_modifier::last:
            break;
    }
    return { encumbrance_modifier_type::FLAT, 0 };
}

struct ccb::domains::registries::magazine_compat_state {
    std::map<itype_id, std::set<itype_id>> compatible_guns;
};

void islot_magazine::register_compatible_gun( const itype_id &mag_id, const itype_id &gun_id )
{
    DynamicDataLoader::get_instance()
    .domain_state<ccb::domains::registries::magazine_compat_state>()
    .compatible_guns[mag_id].insert( gun_id );
}

const std::set<itype_id> *islot_magazine::find_compatible_guns( const itype_id &mag_id )
{
    const auto *state = DynamicDataLoader::get_instance()
                        .find_domain_state<ccb::domains::registries::magazine_compat_state>();
    if( state == nullptr ) {
        return nullptr;
    }
    const auto it = state->compatible_guns.find( mag_id );
    return it == state->compatible_guns.end() ? nullptr : &it->second;
}

const itype_id &itype::tool_slot_first_ammo() const
{
    if( tool ) {
        for( const ammotype &at : tool->ammo_id ) {
            return at->default_ammotype();
        }
    }
    return itype_id::NULL_ID();
}

std::set<std::string> itype::all_variant_names() const
{
    std::set<std::string> ret;

    for( const itype_variant_data &var : variants ) {
        if( var.weight > 0 ) {
            ret.insert( var.alt_name.translated() );
        }
    }

    return ret;
}

int islot_ammo::dispersion_considering_length( units::length barrel_length ) const
{

    if( disp_mod_by_barrels.empty() ) {
        return  dispersion;
    }
    std::vector<std::pair<float, float>> lerp_points;
    lerp_points.reserve( disp_mod_by_barrels.size() );
    for( const disp_mod_by_barrel &b : disp_mod_by_barrels ) {
        lerp_points.emplace_back( static_cast<float>( b.barrel_length.value() ),
                                  static_cast<float>( b.dispersion_modifier ) );
    }
    return multi_lerp( lerp_points, barrel_length.value() ) + dispersion;
}

bool item_melee_damage::handle_proportional( const JsonValue &jval )
{
    if( jval.test_object() ) {
        item_melee_damage rhs;
        rhs.default_value = 1.0f;
        rhs.deserialize( jval.get_object() );
        scale( rhs );
        return true;
    }
    jval.throw_error( "invalid damage map for item melee damage" );
    return false;
}

void item_melee_damage::scale( const item_melee_damage &factors )
{
    for( const auto &[type, factor] : factors.damage_map ) {
        const auto iter = damage_map.find( type );
        if( iter != damage_map.end() ) {
            iter->second = std::floor( iter->second * factor );
        }
    }
}

item_melee_damage &item_melee_damage::operator+=( const item_melee_damage &rhs )
{
    for( const std::pair<const damage_type_id, float> &dt : rhs.damage_map ) {
        const auto iter = damage_map.find( dt.first );
        if( iter != damage_map.end() ) {
            iter->second += dt.second;
            // For maintaining legacy behaviour (when melee damage used ints)
            iter->second = std::floor( iter->second );
        }
    }
    return *this;
}

void item_melee_damage::finalize()
{
    finalize_damage_map( damage_map, false, default_value );
}

void item_melee_damage::deserialize( const JsonObject &jo )
{
    damage_map = load_damage_map( jo );
    //we can do this because items are always loaded after damage types
    // ^this is not true, objects are loaded as they are encountered, and in mod load order
    // Being loaded in mod load order particularly is the risk here!
    // FIXME: call finalize in the right place
    if( !damage_type::get_all().empty() ) {
        finalize();
    }
}
