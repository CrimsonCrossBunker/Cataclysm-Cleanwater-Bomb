#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/items/item_armor_split_internal.h"
#include "domains/character/character_id.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/items/material.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"


static const sub_bodypart_str_id sub_body_part_torso_lower( "torso_lower" );
static const sub_bodypart_str_id sub_body_part_torso_upper( "torso_upper" );

int ccb::domains::items::get_avg_encumber( const item &item_self,  const Character &p, item::encumber_flags flags )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( !t ) {
        return 0;
    }

    int avg_encumber = 0;
    int avg_ctr = 0;

    for( const armor_portion_data &entry : t->data ) {
        if( entry.covers.has_value() ) {
            for( const bodypart_str_id &limb : entry.covers.value() ) {
                if( !p.has_part( limb ) ) {
                    continue;
                }
                int encumber = ccb::domains::items::get_encumber( item_self,  p, bodypart_id( limb ), flags );
                if( encumber ) {
                    avg_encumber += encumber;
                    ++avg_ctr;
                }
            }
        }
    }
    if( avg_encumber == 0 ) {
        return 0;
    } else {
        avg_encumber /= avg_ctr;
        return avg_encumber;
    }
}

int ccb::domains::items::get_encumber( const item &item_self,  const Character &p, const bodypart_id &bodypart,
                        item::encumber_flags flags )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    int encumber = 0;
    if( !t ) {
        return 0;
    }

    float relative_encumbrance;

    if( flags & item::encumber_flags::assume_full ) {
        relative_encumbrance = 1.0f;
    } else if( flags & item::encumber_flags::assume_empty ) {
        relative_encumbrance = 0.0f;
    } else {
        // Additional encumbrance from non-rigid pockets

        // p.get_check_encumbrance() may be set when it's not possible
        // to reset `cached_relative_encumbrance` for individual items
        // (e.g. when dropping via AIM, see #42983)
        if( !item_self.runtime_state().cached_relative_encumbrance || ccb::domains::character::get_check_encumbrance( p ) ) {
            item_self.runtime_state().cached_relative_encumbrance = item_self.get_contents().relative_encumbrance();
        }
        relative_encumbrance = *item_self.runtime_state().cached_relative_encumbrance;
    }

    if( const armor_portion_data *portion_data = ccb::domains::items::portion_for_bodypart( item_self,  bodypart ) ) {
        encumber = portion_data->encumber;
        if( item_self.is_gun() ) {
            encumber += item_self.volume() * portion_data->volume_encumber_modifier /
                        armor_portion_data::volume_per_encumbrance;
        }

        // encumbrance from added or modified pockets
        int additional_encumbrance = item_self.get_contents().get_additional_pocket_encumbrance(
                                         portion_data->volume_encumber_modifier );
        encumber += std::ceil( relative_encumbrance * ( portion_data->max_encumber +
            additional_encumbrance - portion_data->encumber ) );

        // add the encumbrance values of any ablative plates and additional encumbrance pockets
        if( ccb::domains::items::has_additional_encumbrance( item_self ) ) {
            for( const item_pocket *pocket : item_self.get_contents().get_container_pockets() ) {
                if( pocket->get_pocket_data()->extra_encumbrance > 0 && !pocket->empty() ) {
                    encumber += pocket->get_pocket_data()->extra_encumbrance;
                }
            }
        }
    }

    // even if we don't have data we might have ablative armor draped over it
    if( ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();
                encumber += ccb::domains::items::get_encumber( ablative_armor,  p, bodypart, flags );
            }
        }
    }

    // Fit checked before changes, fitting shouldn't reduce penalties from patching.
    if( item_self.has_flag( flag_FIT ) && item_self.has_flag( flag_VARSIZE ) ) {
        encumber = std::max( encumber / 2, encumber - 10 );
    }

    // TODO: Should probably have sizing affect coverage
    const item::sizing sizing_level = ccb::domains::items::get_sizing( item_self,  p );
    switch( sizing_level ) {
        case item::sizing::small_sized_human_char:
        case item::sizing::small_sized_big_char:
            // non small characters have a HARD time wearing undersized clothing
            encumber *= 3;
            break;
        case item::sizing::human_sized_small_char:
        case item::sizing::big_sized_small_char:
            // clothes bag up around smol characters and encumber them more
            encumber *= 2;
            break;
        default:
            break;
    }

    encumber += static_cast<int>( std::ceil( ccb::domains::items::get_clothing_mod_val( item_self,  clothing_mod_type_encumbrance ) ) );

    if( !item_self.faults.empty() ) {
        int add = 0;
        float mult = 1.f;
        for( const fault_id fault : item_self.faults ) {
            add += fault->encumb_mod_flat();
            mult *= fault->encumb_mod_mult();
        }
        encumber = std::max( 0.f, ( encumber + add ) * mult );
    }

    return encumber;
}

std::vector<layer_level> ccb::domains::items::get_layer( const item &item_self )
{
    const islot_armor *armor = ccb::domains::items::find_armor_data( item_self );
    if( armor == nullptr ) {
        return std::vector<layer_level>();
    }
    return armor->all_layers;
}

static void get_layer_helper( const item *i, bodypart_id bp, std::set<layer_level> &layers )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( *(i) );
    if( t == nullptr ) {
        return;
    }

    for( const armor_portion_data &data : t->data ) {
        if( !data.covers.has_value() ) {
            continue;
        }
        for( const bodypart_str_id &bpid : data.covers.value() ) {
            if( bp == bpid ) {
                layers.insert( data.layers.begin(), data.layers.end() );
            }
        }
    }
}

std::vector<layer_level> ccb::domains::items::get_layer( const item &item_self,  bodypart_id bp )
{

    std::set<layer_level> layers;

    get_layer_helper( (&item_self), bp, layers );

    //get layers for ablative armor too
    if( ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : ccb::domains::items::get_ablative_pockets( item_self ) ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();
                get_layer_helper( &ablative_armor, bp, layers );
            }
        }
    }

    // if the item has additional pockets and is on the torso it should also be strapped
    if( bp == body_part_torso && item_self.get_contents().has_additional_pockets() ) {
        layers.insert( layer_level::BELTED );
    }

    return std::vector<layer_level>( layers.begin(), layers.end() );
}

std::vector<layer_level> ccb::domains::items::get_layer( const item &item_self,  sub_bodypart_id sbp )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( t == nullptr ) {
        return std::vector<layer_level>();
    }

    for( const armor_portion_data &data : t->sub_data ) {
        for( const sub_bodypart_str_id &bpid : data.sub_coverage ) {
            if( sbp == bpid ) {
                // if the item has additional pockets and is on the torso it should also be strapped
                if( ( sbp == sub_body_part_torso_upper || sbp == sub_body_part_torso_lower ) &&
                    item_self.get_contents().has_additional_pockets() ) {
                    std::set<layer_level> with_belted = data.layers;
                    with_belted.insert( layer_level::BELTED );
                    return std::vector<layer_level>( with_belted.begin(), with_belted.end() );
                } else {
                    return std::vector<layer_level>( data.layers.begin(), data.layers.end() );
                }
            }
        }
    }
    // body part not covered by this armour
    return std::vector<layer_level>();
}

bool ccb::domains::items::has_layer( const item &item_self,  const std::vector<layer_level> &ll )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( t == nullptr ) {
        return false;
    }
    for( const layer_level &test_level : ll ) {
        if( std::find( t->all_layers.begin(), t->all_layers.end(), test_level ) != t->all_layers.end() ) {
            return true;
        }
    }
    return false;
}

bool ccb::domains::items::has_layer( const item &item_self,  const std::vector<layer_level> &ll, const bodypart_id &bp )
{
    const std::vector<layer_level> layers = ccb::domains::items::get_layer( item_self,  bp );
    for( const layer_level &test_level : ll ) {
        if( std::find( layers.begin(), layers.end(), test_level ) != layers.end() ) {
            return true;
        }
    }
    return false;
}

bool ccb::domains::items::has_layer( const item &item_self,  const std::vector<layer_level> &ll, const sub_bodypart_id &sbp )
{
    const std::vector<layer_level> layers = ccb::domains::items::get_layer( item_self,  sbp );
    for( const layer_level &test_level : ll ) {
        if( std::find( layers.begin(), layers.end(), test_level ) != layers.end() ) {
            return true;
        }
    }
    return false;
}

layer_level ccb::domains::items::get_highest_layer( const item &item_self,  const sub_bodypart_id &sbp )
{
    layer_level highest_layer = layer_level::PERSONAL;

    // find highest layer from this item
    for( layer_level our_layer : ccb::domains::items::get_layer( item_self,  sbp ) ) {
        if( our_layer > highest_layer ) {
            highest_layer = our_layer;
        }
    }

    return highest_layer;
}

item::cover_type ccb::domains::items::get_cover_type(  const damage_type_id &type )
{
    item::cover_type ctype = item::cover_type::COVER_DEFAULT;
    if( type->physical ) {
        if( type->melee_only ) {
            ctype = item::cover_type::COVER_MELEE;
        } else {
            ctype = item::cover_type::COVER_RANGED;
        }
    }
    return ctype;
}

int ccb::domains::items::get_avg_coverage( const item &item_self,
        const ccb::sim::WorldRuntime *const world, const item::cover_type &type )
{
    if( world == nullptr || world->primary_avatar() == nullptr ) {
        return 0;
    }
    return ccb::domains::items::get_avg_coverage( item_self, world->player(), type );
}

int ccb::domains::items::get_avg_coverage( const item &item_self, const Character &viewer,
        const item::cover_type &type )
{
    body_part_set viewer_parts;
    viewer_parts.fill( viewer.get_all_body_parts() );
    return ccb::domains::items::get_avg_coverage( item_self, viewer_parts, type );
}

int ccb::domains::items::get_avg_coverage( const item &item_self,  const body_part_set &relevant_parts,
                            const item::cover_type &type )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( !t ) {
        return 0;
    }
    int avg_coverage = 0;
    int avg_ctr = 0;
    for( const armor_portion_data &entry : t->data ) {
        if( entry.covers.has_value() ) {
            for( const bodypart_str_id &limb : entry.covers.value() ) {
                if( !relevant_parts.test( limb ) ) {
                    continue;
                }
                int coverage = ccb::domains::items::get_coverage( item_self,  limb, type );
                if( coverage ) {
                    avg_coverage += coverage;
                    ++avg_ctr;
                }
            }
        }
    }
    return avg_ctr > 0 ? avg_coverage / avg_ctr : 0;
}

int ccb::domains::items::get_coverage( const item &item_self,  const bodypart_id &bodypart, const item::cover_type &type )
{
    int coverage = 0;
    if( const armor_portion_data *portion_data = ccb::domains::items::portion_for_bodypart( item_self,  bodypart ) ) {
        switch( type ) {
            case item::cover_type::COVER_DEFAULT: {
                coverage = portion_data->coverage;
                break;
            }
            case item::cover_type::COVER_MELEE: {
                coverage = portion_data->cover_melee;
                break;
            }
            case item::cover_type::COVER_RANGED: {
                coverage = portion_data->cover_ranged;
                break;
            }
            case item::cover_type::COVER_VITALS: {
                coverage = portion_data->cover_vitals;
                break;
            }
        }
    }
    if( ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();
                //Rationale for this kind of aggregation is that ablative armor
                //can't be bigger than an armor that contains it. But it may cover
                //new body parts, e.g. face shield attached to hard hat.
                coverage = std::max( coverage, ccb::domains::items::get_coverage( ablative_armor,  bodypart ) );
            }
        }
    }
    return coverage;
}

int ccb::domains::items::get_coverage( const item &item_self,  const sub_bodypart_id &bodypart, const item::cover_type &type )
{
    int coverage = 0;
    if( const armor_portion_data *portion_data = ccb::domains::items::portion_for_bodypart( item_self,  bodypart ) ) {
        switch( type ) {
            case item::cover_type::COVER_DEFAULT: {
                coverage = portion_data->coverage;
                break;
            }
            case item::cover_type::COVER_MELEE: {
                coverage = portion_data->cover_melee;
                break;
            }
            case item::cover_type::COVER_RANGED: {
                coverage = portion_data->cover_ranged;
                break;
            }
            case item::cover_type::COVER_VITALS: {
                coverage = portion_data->cover_vitals;
                break;
            }
        }
    }
    if( ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();
                coverage = std::max( coverage, ccb::domains::items::get_coverage( ablative_armor,  bodypart ) );
            }
        }
    }
    return coverage;
}

bool ccb::domains::items::has_sublocations( const item &item_self )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( !t ) {
        return false;
    }
    return t->has_sub_coverage;
}

const armor_portion_data *ccb::domains::items::portion_for_bodypart( const item &item_self,  const bodypart_id &bodypart )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( !t ) {
        return nullptr;
    }
    for( const armor_portion_data &entry : t->data ) {
        if( entry.covers.has_value() && entry.covers->test( bodypart.id() ) ) {
            return &entry;
        }
    }
    return nullptr;
}

const armor_portion_data *ccb::domains::items::portion_for_bodypart( const item &item_self,  const sub_bodypart_id &bodypart )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( !t ) {
        return nullptr;
    }
    for( const armor_portion_data &entry : t->sub_data ) {
        for( const sub_bodypart_str_id &tmp : entry.sub_coverage ) {
            const sub_bodypart_id &subpart = tmp;
            if( subpart == bodypart ) {
                return &entry;
            }
        }
    }
    return nullptr;
}

float ccb::domains::items::get_thickness( const item &item_self )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    // if an item isn't armor we assume it is 1mm thick
    // TODO: Estimate normal items thickness or protection based on weight and density
    if( t == nullptr ) {
        return ccb::domains::items::is_pet_armor( item_self ) ? item_self.type->pet_armor->thickness : 1.0f;
    }
    return t->avg_thickness();
}

float ccb::domains::items::get_thickness( const item &item_self,  const bodypart_id &bp )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    // don't return a fixed value for this one since an item is never going to be covering a body part
    if( t == nullptr ) {
        return ccb::domains::items::is_pet_armor( item_self ) ? item_self.type->pet_armor->thickness : 0.0f;
    }
    float avg_thickness = 0.0f;

    for( const armor_portion_data &data : t->data ) {
        if( !data.covers.has_value() ) {
            continue;
        }
        for( const bodypart_str_id &bpid : data.covers.value() ) {
            if( bp == bpid ) {
                avg_thickness = data.avg_thickness;
                break;
            }
        }
        if( avg_thickness > 0.0f ) {
            break;
        }
    }
    if( ccb::domains::items::is_ablative( item_self ) ) {
        int ablatives = 0;
        float ablative_thickness = 0.0;
        for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();
                float tmp_thickness = ccb::domains::items::get_thickness( ablative_armor,  bp );
                if( tmp_thickness > 0.0f ) {
                    ablative_thickness += tmp_thickness;
                    ablatives += 1;
                }
            }
        }
        if( ablatives ) {
            avg_thickness += ablative_thickness / ablatives;
        }
    }
    return avg_thickness;
}

float ccb::domains::items::get_thickness( const item &item_self,  const sub_bodypart_id &bp )
{
    return ccb::domains::items::get_thickness( item_self,  bp->parent );
}

int ccb::domains::items::get_warmth( const item &item_self )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( t == nullptr ) {
        return 0;
    }
    int result = t->warmth;

    result += ccb::domains::items::get_clothing_mod_val( item_self,  clothing_mod_type_warmth );

    return result;
}

int ccb::domains::items::get_warmth( const item &item_self,  const bodypart_id &bp )
{
    double warmth_val = 0.0;
    float limb_coverage = 0.0f;
    bool check_ablative_armor = false;
    if( !ccb::domains::items::covers( item_self,  bp, check_ablative_armor ) ) {
        return 0;
    }
    warmth_val = ccb::domains::items::get_warmth( item_self );
    // calculate how much of the limb the armor ideally covers
    // idea being that an item that covers the shoulders and torso shouldn't
    // heat the whole arm like it covers it
    // TODO: fully configure this per armor entry
    if( !ccb::domains::items::has_sublocations( item_self ) ) {
        // if it doesn't have sublocations it has 100% covered
        limb_coverage = 100;
    } else {
        for( const sub_bodypart_str_id &sbp : bp->sub_parts ) {
            if( !ccb::domains::items::covers( item_self,  sbp, check_ablative_armor ) ) {
                continue;
            }

            // TODO: handle non 100% sub body part coverages
            limb_coverage += sbp->max_coverage;
        }
    }
    int warmth = std::round( warmth_val * limb_coverage / 100.0f );

    if( ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();
                warmth += ccb::domains::items::get_warmth( ablative_armor,  bp );
            }
        }
    }

    return warmth;
}

void ccb::domains::items::get_warmth_by_bodypart( const item &item_self,  std::vector<std::pair<bodypart_id, int>> &result )
{
    result.clear();
    const islot_armor *armor = ccb::domains::items::find_armor_data( item_self );
    if( armor == nullptr ) {
        return;
    }

    const side side = ccb::domains::items::get_side( item_self );
    const int warmth = ccb::domains::items::get_warmth( item_self );

    body_part_set covered_bodyparts;
    ccb::domains::items::iterate_covered_body_parts_internal( item_self,  side, [&]( const bodypart_str_id & bp ) {
        covered_bodyparts.set( bp );
    }, false );
    result.reserve( covered_bodyparts.count() );

    const auto find_result = [&]( const bodypart_id & bp ) {
        return std::find_if( result.begin(), result.end(), [&]( const auto & entry ) {
            return entry.first == bp;
        } );
    };

    for( const bodypart_str_id &bp : covered_bodyparts ) {
        result.emplace_back( bp.id(), ccb::domains::items::has_sublocations( item_self ) ? 0 : warmth );
    }

    if( ccb::domains::items::has_sublocations( item_self ) ) {
        // Dedupe, `iterate_covered_sub_body_parts_internal` can call cb few times for single sub-bp
        cata::flat_set<sub_bodypart_str_id> covered_sub_bodyparts;
        ccb::domains::items::iterate_covered_sub_body_parts_internal( item_self,  side, [&]( const sub_bodypart_str_id & sbp ) {
            covered_sub_bodyparts.insert( sbp );
        }, false );

        for( const sub_bodypart_str_id &sbp : covered_sub_bodyparts ) {
            const bodypart_id bp = sbp->parent.id();
            const auto entry = find_result( bp );
            if( entry != result.end() ) {
                entry->second += sbp->max_coverage;
            }
        }

        for( auto &entry : result ) {
            entry.second = static_cast<int>( std::round( warmth * entry.second / 100.0 ) );
        }
    }

    if( ccb::domains::items::is_ablative( item_self ) ) {
        std::vector<std::pair<bodypart_id, int>> ablative_warmth;
        for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
            if( pocket->empty() ) {
                continue;
            }
            ccb::domains::items::get_warmth_by_bodypart( pocket->front(),  ablative_warmth );
            for( const auto &[bp, w] : ablative_warmth ) {
                if( !covered_bodyparts.test( bp.id() ) ) {
                    continue;
                }
                const auto entry = find_result( bp );
                if( entry != result.end() ) {
                    entry->second += w;
                }
            }
        }
    }
}

