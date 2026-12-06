#include "domains/items/item_source.h"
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
#include "domains/items/item_activation.h"
#include "domains/items/item_contents.h"
#include "domains/game/init.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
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
#include "sim/items/item_finalize_pipeline.h"

namespace
{

void armor_stage_expand_covers_all( void *raw )
{
    itype &obj = *static_cast<itype *>( raw );
    // Expand covers_all portions into explicit coverage before consolidation.
    for( armor_portion_data &data : obj.armor->sub_data ) {
        if( data.covers_all ) {
            data.covers = body_part_set();
            for( const body_part_type &bp : body_part_type::get_all() ) {
                if( !data.covers_except.test( bp.id ) ) {
                    data.covers->set( bp.id );
                }
            }
            for( const bodypart_str_id &bp : data.covers.value() ) {
                for( const sub_bodypart_str_id &sbp : bp->sub_parts ) {
                    if( !data.sub_coverage_except.count( sbp ) ) {
                        data.sub_coverage.insert( sbp );
                    }
                }
            }
        } else if( !data.sub_coverage_except.empty() && data.covers.has_value() ) {
            // Widens sub coverage to covered body parts minus exclusions.
            for( const bodypart_str_id &bp : data.covers.value() ) {
                for( const sub_bodypart_str_id &sbp : bp->sub_parts ) {
                    if( !data.sub_coverage_except.count( sbp ) ) {
                        data.sub_coverage.insert( sbp );
                    }
                }
            }
        }
    }
}

void armor_stage_expand_similar_bps( void *raw )
{
    itype &obj = *static_cast<itype *>( raw );
    body_part_set all_explicit_covers;
    for( const armor_portion_data &data : obj.armor->sub_data ) {
        if( data.covers.has_value() ) {
            all_explicit_covers.unify_set( data.covers.value() );
        }
    }
    for( armor_portion_data &data : obj.armor->sub_data ) {
        body_part_set similar_bp;
        if( data.covers.has_value() ) {
            for( const bodypart_str_id &bp : data.covers.value() ) {
                for( const bodypart_str_id &combined : bp->get_all_combined_similar_bodyparts() ) {
                    if( all_explicit_covers.test( combined ) ) {
                        continue;
                    }
                    bool bridges_portions = false;
                    for( const bodypart_str_id &sibling :
                         combined->get_all_combined_similar_bodyparts() ) {
                        if( all_explicit_covers.test( sibling ) &&
                            !data.covers.value().test( sibling ) ) {
                            bridges_portions = true;
                            break;
                        }
                    }
                    if( !bridges_portions ) {
                        similar_bp.set( combined );
                    }
                }
            }
        }
        data.covers->unify_set( similar_bp );
    }
    for( armor_portion_data &data : obj.armor->sub_data ) {
        if( data.covers_all && data.covers.has_value() ) {
            for( const bodypart_str_id &bp : data.covers_except ) {
                data.covers->reset( bp );
            }
        }
    }
}

void armor_stage_expand_sub_coverage( void *raw )
{
    itype &obj = *static_cast<itype *>( raw );
    for( armor_portion_data &data : obj.armor->sub_data ) {
        if( data.covers.has_value() && data.sub_coverage.empty() ) {
            for( const bodypart_str_id &bp : data.covers.value() ) {
                for( const sub_bodypart_str_id &sbp : bp->sub_parts ) {
                    if( !sbp->secondary ) {
                        data.sub_coverage.insert( sbp );
                    }
                }
            }
        }
    }
    std::set<sub_bodypart_str_id> all_explicit_sub_covers;
    for( const armor_portion_data &data : obj.armor->sub_data ) {
        all_explicit_sub_covers.insert( data.sub_coverage.begin(), data.sub_coverage.end() );
    }
    for( armor_portion_data &data : obj.armor->sub_data ) {
        std::set<sub_bodypart_str_id> similar_sbp;
        if( !data.sub_coverage.empty() ) {
            for( const sub_bodypart_str_id &sbp : data.sub_coverage ) {
                for( const sub_bodypart_str_id &combined : sbp->get_all_combined_similar_sub_bodyparts() ) {
                    if( all_explicit_sub_covers.count( combined ) ) {
                        continue;
                    }
                    bool bridges_portions = false;
                    for( const sub_bodypart_str_id &sibling :
                         combined->get_all_combined_similar_sub_bodyparts() ) {
                        if( all_explicit_sub_covers.count( sibling ) &&
                            !data.sub_coverage.count( sibling ) ) {
                            bridges_portions = true;
                            break;
                        }
                    }
                    if( !bridges_portions ) {
                        similar_sbp.emplace( combined );
                    }
                }
            }
        }
        data.sub_coverage.merge( similar_sbp );
        if( !data.sub_coverage.empty() ) {
            for( const sub_bodypart_str_id &sbp : data.sub_coverage ) {
                if( !data.covers->test( sbp->parent ) ) {
                    data.covers->set( sbp->parent );
                }
            }
        }
    }
}

void armor_stage_portion_materials_and_metrics( void *raw )
{
    itype &obj = *static_cast<itype *>( raw );
    for( armor_portion_data &data : obj.armor->sub_data ) {
        if( data.materials.empty() ) {
            bool skip_scale = obj.mat_portion_total == 0;
            for( const auto &m : obj.materials ) {
                float factor = skip_scale
                               ? obj.materials.size()
                               : static_cast<float>( m.second ) / static_cast<float>( obj.mat_portion_total );
                part_material pm( m.first, 100, factor * data.avg_thickness );
                pm.ignore_sheet_thickness = true;
                data.materials.push_back( pm );
            }
        }
    }
    for( armor_portion_data &data : obj.armor->sub_data ) {
        if( data.max_encumber == -1 ) {
            units::volume total_nonrigid_volume = 0_ml;
            for( const pocket_data &pocket : obj.pockets ) {
                bool pocket_is_standard = pocket.type == pocket_type::CONTAINER ||
                                          pocket.type == pocket_type::MAGAZINE ||
                                          pocket.type == pocket_type::MAGAZINE_WELL;
                if( !pocket.rigid && pocket_is_standard ) {
                    total_nonrigid_volume += pocket.volume_capacity() * pocket.volume_encumber_modifier;
                }
            }
            data.max_encumber = data.encumber + total_nonrigid_volume * data.volume_encumber_modifier /
                                armor_portion_data::volume_per_encumbrance;
        }
        int data_count = 0;
        float thic_acc = 0.0f;
        for( part_material &m : data.materials ) {
            thic_acc += m.thickness * m.cover / 100.0f;
            data_count++;
        }
        if( data_count > 0 && thic_acc > std::numeric_limits<float>::epsilon() ) {
            data.avg_thickness = thic_acc;
        }
        for( const part_material &m : data.materials ) {
            if( m.cover > islot_armor::test_threshold ) {
                if( m.id->soft() ) {
                    data.comfortable = true;
                } else {
                    data.rigid = true;
                }
                if( m.id->uncomfortable() ) {
                    data.comfortable = false;
                }
            }
        }
    }
}

void merge_sub_armor_into_limb( const itype &obj, const bodypart_str_id &bp,
                                const armor_portion_data &sub_armor, armor_portion_data &it )
{
    it.encumber += sub_armor.encumber;
    it.max_encumber += sub_armor.max_encumber;
    for( const encumbrance_modifier &en : sub_armor.encumber_modifiers ) {
        it.encumber_modifiers.push_back( en );
    }
    float scale = sub_armor.max_coverage( bp ) / 100.0;
    float it_scale = it.max_coverage( bp ) / 100.0;
    it.coverage += sub_armor.coverage * scale;
    it.cover_melee += sub_armor.cover_melee * scale;
    it.cover_ranged += sub_armor.cover_ranged * scale;
    it.cover_vitals += sub_armor.cover_vitals;
    it.avg_thickness = ( sub_armor.avg_thickness * scale + it.avg_thickness * it_scale ) /
                       ( scale + it_scale );
    it.env_resist = ( sub_armor.env_resist * scale + it.env_resist * it_scale ) /
                    ( scale + it_scale );
    it.env_resist_w_filter = ( sub_armor.env_resist_w_filter * scale + it.env_resist_w_filter *
                               it_scale ) / ( scale + it_scale );
    for( const layer_level &ll : sub_armor.layers ) {
        it.layers.insert( ll );
    }
    if( it.sub_coverage.empty() || sub_armor.sub_coverage.empty() ) {
        debugmsg( "item %s has multiple entries for %s.", obj.id.str(), bp.str() );
    }
    for( const part_material &new_mat : sub_armor.materials ) {
        bool mat_found = false;
        for( part_material &old_mat : it.materials ) {
            if( old_mat.id == new_mat.id ) {
                mat_found = true;
                float max_coverage_new = sub_armor.max_coverage( bp );
                float max_coverage_mats = it.max_coverage( bp );
                float coverage_multiplier = sub_armor.coverage * max_coverage_new / 100.0f;
                old_mat.cover = old_mat.cover + static_cast<float>( new_mat.cover ) * coverage_multiplier / 100.0f;
                old_mat.thickness = ( max_coverage_new * new_mat.thickness + max_coverage_mats *
                                      old_mat.thickness ) / ( max_coverage_mats + max_coverage_new );
            }
        }
        if( !mat_found ) {
            float max_coverage_new = sub_armor.max_coverage( bp );
            float coverage_multiplier = sub_armor.coverage * max_coverage_new / 100.0f;
            part_material modified_mat = new_mat;
            modified_mat.cover = static_cast<float>( new_mat.cover ) * coverage_multiplier / 100.0f;
            it.materials.push_back( modified_mat );
        }
    }
    for( const sub_bodypart_str_id &sbp : sub_armor.sub_coverage ) {
        it.sub_coverage.insert( sbp );
    }
}

void armor_stage_consolidate_portions( void *raw )
{
    itype &obj = *static_cast<itype *>( raw );
    for( auto itt = obj.armor->sub_data.begin(); itt != obj.armor->sub_data.end(); ++itt ) {
        if( !itt->sub_coverage.empty() ) {
            for( auto comp_itt = std::next( itt ); comp_itt != obj.armor->sub_data.end(); ++comp_itt ) {
                if( armor_portion_data::should_consolidate( *itt, *comp_itt ) ) {
                    itt->covers->unify_set( comp_itt->covers.value() );
                    itt->sub_coverage.insert( comp_itt->sub_coverage.begin(), comp_itt->sub_coverage.end() );
                    comp_itt->covers->clear();
                    comp_itt->sub_coverage.clear();
                }
            }
        }
    }
    auto remove_itt = std::remove_if( obj.armor->sub_data.begin(),
    obj.armor->sub_data.end(), [&]( const armor_portion_data & data ) {
        return data.sub_coverage.empty() && data.covers.value().none();
    } );
    obj.armor->sub_data.erase( remove_itt, obj.armor->sub_data.end() );

    for( const armor_portion_data &sub_armor : obj.armor->sub_data ) {
        if( !sub_armor.covers.has_value() ) {
            continue;
        }
        for( const bodypart_str_id &bp : sub_armor.covers.value() ) {
            bool found = false;
            for( armor_portion_data &it : obj.armor->data ) {
                if( it.covers->test( bp ) ) {
                    found = true;
                    merge_sub_armor_into_limb( obj, bp, sub_armor, it );
                }
            }
            if( !found ) {
                armor_portion_data new_limb = sub_armor;
                new_limb.covers->clear();
                new_limb.covers->set( bp );
                float scale = new_limb.max_coverage( bp ) / 100.0;
                new_limb.coverage = new_limb.coverage * scale;
                new_limb.cover_melee = new_limb.cover_melee * scale;
                new_limb.cover_ranged = new_limb.cover_ranged * scale;
                for( part_material &mat : new_limb.materials ) {
                    mat.cover = static_cast<float>( mat.cover ) * new_limb.coverage / 100.0f;
                }
                obj.armor->data.push_back( new_limb );
            }
        }
    }
}

void compute_portion_protection_bounds( std::vector<armor_portion_data> &portions )
{
    for( armor_portion_data &armor_data : portions ) {
        float tempbest = 1.0f;
        float tempworst = 1.0f;
        for( const part_material &mat : armor_data.materials ) {
            float cover = mat.cover * .01f;
            float cover_invert = 1.0f - cover;
            tempbest *= cover;
            if( cover_invert > 0 ) {
                tempworst *= cover_invert;
            }
        }
        if( tempworst == 1 ) {
            tempworst = 0;
        }
        armor_data.worst_protection_chance = tempworst > 0 ? std::max( 1.0f, tempworst * 100.0f ) : 0;
        armor_data.best_protection_chance = tempbest > 0 ? std::max( 1.0f, tempbest * 100.0f ) : 0;
    }
}

void armor_stage_encumbrance_and_protection( void *raw )
{
    itype &obj = *static_cast<itype *>( raw );
    for( armor_portion_data &data : obj.armor->data ) {
        if( !data.encumber_modifiers.empty() ) {
            data.encumber = data.calc_encumbrance( obj.weight, *data.covers.value().begin() );
            if( obj.has_flag( flag_VARSIZE ) ) {
                data.encumber = std::min( data.encumber * 2, data.encumber + 10 );
            }
            units::volume total_nonrigid_volume = 0_ml;
            for( const pocket_data &pocket : obj.pockets ) {
                if( !pocket.rigid ) {
                    total_nonrigid_volume += pocket.volume_capacity() * pocket.volume_encumber_modifier;
                }
            }
            data.max_encumber = data.encumber + total_nonrigid_volume * data.volume_encumber_modifier /
                                armor_portion_data::volume_per_encumbrance;
        }
    }
    for( armor_portion_data &it : obj.armor->data ) {
        for( part_material &mat : it.materials ) {
            if( it.coverage == 0 ) {
                mat.cover = 100;
            } else {
                mat.cover = std::round( static_cast<float>( mat.cover ) / ( static_cast<float>
                    ( it.coverage ) / 100.0f ) );
            }
        }
    }
    for( const armor_portion_data &armor_data : obj.armor->data ) {
        if( obj.armor->has_sub_coverage ) {
            break;
        }
        if( !armor_data.sub_coverage.empty() ) {
            for( const sub_bodypart_str_id &compare_sbp : armor_data.covers->begin()->obj().sub_parts ) {
                if( compare_sbp->secondary ) {
                    continue;
                }
                bool found = false;
                for( const sub_bodypart_str_id &sbp : armor_data.sub_coverage ) {
                    if( compare_sbp == sbp ) {
                        found = true;
                    }
                }
                if( !found ) {
                    obj.armor->has_sub_coverage = true;
                }
            }
        }
    }
    compute_portion_protection_bounds( obj.armor->data );
    compute_portion_protection_bounds( obj.armor->sub_data );
}

void armor_stage_layers_and_pockets( void *raw )
{
    itype &obj = *static_cast<itype *>( raw );
    const std::array<std::pair<const flag_id *, layer_level>, 7> flag_layers = {{
        { &flag_PERSONAL, layer_level::PERSONAL },
        { &flag_SKINTIGHT, layer_level::SKINTIGHT },
        { &flag_NORMAL, layer_level::NORMAL },
        { &flag_WAIST, layer_level::WAIST },
        { &flag_OUTER, layer_level::OUTER },
        { &flag_BELTED, layer_level::BELTED },
        { &flag_AURA, layer_level::AURA }
    }};
    for( const auto &[flg, lvl] : flag_layers ) {
        if( obj.has_flag( *flg ) ) {
            obj.armor->all_layers.push_back( lvl );
        }
    }
    if( obj.armor->all_layers.empty() ) {
        obj.armor->all_layers.push_back( layer_level::NORMAL );
    }
    std::vector<layer_level> default_layers = obj.armor->all_layers;
    for( armor_portion_data &armor_data : obj.armor->data ) {
        if( armor_data.layers.empty() ) {
            for( const layer_level &ll : default_layers ) {
                armor_data.layers.insert( ll );
            }
        } else {
            armor_data.has_unique_layering = true;
            for( const layer_level &ll : armor_data.layers ) {
                if( std::count( obj.armor->all_layers.begin(), obj.armor->all_layers.end(), ll ) == 0 ) {
                    obj.armor->all_layers.push_back( ll );
                }
            }
        }
    }
    for( armor_portion_data &armor_data : obj.armor->sub_data ) {
        if( armor_data.layers.empty() ) {
            for( const layer_level &ll : default_layers ) {
                armor_data.layers.insert( ll );
            }
        } else {
            armor_data.has_unique_layering = true;
        }
        auto clothing_layer = std::find_if( armor_data.layers.begin(),
        armor_data.layers.end(), []( const layer_level ll ) {
            return ll == layer_level::SKINTIGHT || ll == layer_level::NORMAL || ll == layer_level::OUTER;
        } );
        if( clothing_layer == armor_data.layers.end() ) {
            armor_data.rigid = false;
        }
    }
    bool all_rigid = true;
    bool all_comfortable = true;
    for( armor_portion_data &data : obj.armor->sub_data ) {
        all_rigid = all_rigid && data.rigid;
        all_comfortable = all_comfortable && data.comfortable;
    }
    obj.armor->rigid = all_rigid;
    obj.armor->comfortable = all_comfortable;
    for( const pocket_data &pocket : obj.pockets ) {
        if( pocket.ablative ) {
            obj.armor->ablative = true;
            break;
        }
        if( pocket.extra_encumbrance > 0 ) {
            obj.armor->additional_pocket_enc = true;
        }
        if( pocket.ripoff > 0 ) {
            obj.armor->ripoff_chance = true;
        }
        if( pocket.activity_noise.chance > 0 ) {
            obj.armor->noisy = true;
        }
    }
}

void armor_stage_materials_and_breathability( void *raw )
{
    itype &obj = *static_cast<itype *>( raw );
    if( obj.materials.empty() ) {
        obj.mat_portion_total = 0;
        for( const armor_portion_data &armor_data : obj.armor->data ) {
            for( const part_material &mat : armor_data.materials ) {
                if( obj.materials.find( mat.id ) == obj.materials.end() ) {
                    obj.materials[mat.id] = mat.thickness * 100;
                } else {
                    obj.materials[mat.id] += mat.thickness * 100;
                }
                obj.mat_portion_total += mat.thickness * 100;
            }
        }
    }
    for( armor_portion_data &armor_data : obj.armor->data ) {
        if( armor_data.breathability < 0 ) {
            std::vector<part_material> sorted_mats = armor_data.materials;
            std::sort( sorted_mats.begin(), sorted_mats.end(), []( const part_material & lhs,
            const part_material & rhs ) {
                return lhs.id->breathability() < rhs.id->breathability();
            } );
            int coverage_counted = 0;
            int combined_breathability = 0;
            for( const part_material &mat : sorted_mats ) {
                combined_breathability += std::max( ( mat.cover - coverage_counted ) * mat.id->breathability(), 0 );
                coverage_counted = std::max( mat.cover, coverage_counted );
                if( coverage_counted == 100 ) {
                    break;
                }
            }
            armor_data.breathability = ( combined_breathability / 100 ) + ( 100 - coverage_counted );
        }
    }
    for( const armor_portion_data &armor_data : obj.armor->data ) {
        for( const part_material &mat : armor_data.materials ) {
            if( mat.cover > 100 || mat.cover < 0 ) {
                debugmsg( "item %s has coverage %d for material %s.",
                          obj.id.str(), mat.cover, mat.id.str() );
            }
        }
    }
}

const ccb::sim::items::ItemFinalizePipeline &armor_finalize_pipeline()
{
    static const ccb::sim::items::ItemFinalizePipeline pipeline = []() {
        ccb::sim::items::ItemFinalizePipeline p;
        constexpr std::array<std::pair<const char *, void( * )( void * )>, 7> stages = {{
            { "expand_covers_all", &armor_stage_expand_covers_all },
            { "expand_similar_bps", &armor_stage_expand_similar_bps },
            { "expand_sub_coverage", &armor_stage_expand_sub_coverage },
            { "portion_materials_and_metrics", &armor_stage_portion_materials_and_metrics },
            { "consolidate_portions", &armor_stage_consolidate_portions },
            { "encumbrance_and_protection", &armor_stage_encumbrance_and_protection },
            { "layers_and_pockets", &armor_stage_layers_and_pockets }
        }};
        for( const auto &[name, fn] : stages ) {
            p.add_stage( name, fn );
        }
        p.add_stage( "materials_and_breathability", &armor_stage_materials_and_breathability );
        return p;
    }();
    return pipeline;
}

} // namespace

void Item_factory::finalize_post_armor( itype &obj )
{
    armor_finalize_pipeline().run_all( &obj );
}
