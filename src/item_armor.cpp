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

#include "body_part_set.h"
#include "bodypart.h"
#include "character.h"
#include "character_id.h"
#include "clothing_mod.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "enum_traits.h"
#include "enums.h"
#include "fault.h"
#include "flag.h"
#include "item.h"
#include "flat_set.h"
#include "item_contents.h"
#include "item_pocket.h"
#include "itype.h"
#include "material.h"
#include "subbodypart.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "game.h"
#include "sim/world/world_runtime.h"

static const std::string CLOTHING_MOD_VAR_PREFIX( "clothing_mod_" );
static const std::string var_lateral( "lateral" );

static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_heat( "heat" );

static const efftype_id effect_bleed( "bleed" );

static const sub_bodypart_str_id sub_body_part_torso_lower( "torso_lower" );
static const sub_bodypart_str_id sub_body_part_torso_upper( "torso_upper" );

bool ccb::domains::items::covers( const item &item_self,  const sub_bodypart_id &bp, bool check_ablative_armor )
{
    // if the item has no armor data it doesn't cover that part
    const islot_armor *armor = ccb::domains::items::find_armor_data( item_self );
    if( armor == nullptr ) {
        return false;
    }

    bool has_sub_data = false;

    // If the item has no sub location info and covers the part's parent,
    // then assume that the item covers that sub body part.
    for( const armor_portion_data &data : armor->sub_data ) {
        if( !data.sub_coverage.empty() ) {
            has_sub_data = true;
        }
    }

    if( !has_sub_data ) {
        return ccb::domains::items::covers( item_self,  bp->parent );
    }

    bool does_cover = false;
    bool subpart_cover = false;

    ccb::domains::items::iterate_covered_sub_body_parts_internal( item_self,  ccb::domains::items::get_side( item_self ), [&]( const sub_bodypart_str_id & covered ) {
        does_cover = does_cover || bp == covered;
    }, check_ablative_armor );

    return does_cover || subpart_cover;
}

bool ccb::domains::items::covers( const item &item_self,  const bodypart_id &bp, bool check_ablative_armor )
{
    bool does_cover = false;
    bool subpart_cover = false;
    ccb::domains::items::iterate_covered_body_parts_internal( item_self,  ccb::domains::items::get_side( item_self ), [&]( const bodypart_str_id & covered ) {
        does_cover = does_cover || bp == covered;
    }, check_ablative_armor );

    return does_cover || subpart_cover;
}

std::optional<side> ccb::domains::items::covers_overlaps( const item &item_self,  const item &rhs )
{
    if( ccb::domains::items::get_layer( item_self ) != ccb::domains::items::get_layer( rhs ) ) {
        return std::nullopt;
    }
    const islot_armor *armor = ccb::domains::items::find_armor_data( item_self );
    if( armor == nullptr ) {
        return std::nullopt;
    }
    const islot_armor *rhs_armor = ccb::domains::items::find_armor_data( rhs );
    if( rhs_armor == nullptr ) {
        return std::nullopt;
    }
    body_part_set this_covers;
    for( const armor_portion_data &data : armor->data ) {
        if( data.covers.has_value() ) {
            this_covers.unify_set( *data.covers );
        }
    }
    body_part_set rhs_covers;
    for( const armor_portion_data &data : rhs_armor->data ) {
        if( data.covers.has_value() ) {
            rhs_covers.unify_set( *data.covers );
        }
    }
    if( this_covers.intersect_set( rhs_covers ).any() ) {
        return ccb::domains::items::get_side( rhs );
    } else {
        return std::nullopt;
    }
}

std::vector<sub_bodypart_id> ccb::domains::items::get_covered_sub_body_parts( const item &item_self )
{
    return ccb::domains::items::get_covered_sub_body_parts( item_self,  ccb::domains::items::get_side( item_self ) );
}

std::vector<sub_bodypart_id> ccb::domains::items::get_covered_sub_body_parts( const item &item_self,  const side s )
{
    std::vector<sub_bodypart_id> res;
    ccb::domains::items::iterate_covered_sub_body_parts_internal( item_self,  s, [&]( const sub_bodypart_id & bp ) {
        res.push_back( bp );
    } );
    return res;
}

body_part_set ccb::domains::items::get_covered_body_parts( const item &item_self )
{
    return ccb::domains::items::get_covered_body_parts( item_self,  ccb::domains::items::get_side( item_self ) );
}

body_part_set ccb::domains::items::get_covered_body_parts( const item &item_self,  const side s )
{
    body_part_set res;
    ccb::domains::items::iterate_covered_body_parts_internal( item_self,  s, [&]( const bodypart_str_id & bp ) {
        res.set( bp );
    } );
    return res;
}

namespace
{

const std::array<bodypart_str_id, 4> &left_side_parts()
{
    static const std::array<bodypart_str_id, 4> result{ {
            body_part_arm_l,
            body_part_hand_l,
            body_part_leg_l,
            body_part_foot_l
        } };
    return result;
}

const std::array<bodypart_str_id, 4> &right_side_parts()
{
    static const std::array<bodypart_str_id, 4> result{ {
            body_part_arm_r,
            body_part_hand_r,
            body_part_leg_r,
            body_part_foot_r
        } };
    return result;
}

} // namespace

static void iterate_helper_sbp( const item *i, const side s,
                                const std::function<void( const sub_bodypart_str_id & )> &cb )
{
    const islot_armor *armor = ccb::domains::items::find_armor_data( *(i) );
    if( armor == nullptr ) {
        return;
    }

    for( const armor_portion_data &data : armor->sub_data ) {
        if( !data.sub_coverage.empty() ) {
            if( !armor->sided || s == side::BOTH || s == side::num_sides ) {
                for( const sub_bodypart_str_id &bpid : data.sub_coverage ) {
                    cb( bpid );
                }
                continue;
            }
            for( const sub_bodypart_str_id &bpid : data.sub_coverage ) {
                if( bpid->part_side == s || bpid->part_side == side::BOTH ) {
                    cb( bpid );
                }
            }
        }
    }
}

void ccb::domains::items::iterate_covered_sub_body_parts_internal( const item &item_self,  const side s,
        const std::function<void( const sub_bodypart_str_id & )> &cb,
        bool check_ablative_armor )

{
    iterate_helper_sbp( (&item_self), s, cb );

    //check for ablative armor too
    if( check_ablative_armor && ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : ccb::domains::items::get_ablative_pockets( item_self ) ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();

                iterate_helper_sbp( &ablative_armor, s, cb );
            }
        }
    }
}

static void iterate_helper( const item *i, const side s,
                            const std::function<void( const bodypart_str_id & )> &cb )
{
    const islot_armor *armor = ccb::domains::items::find_armor_data( *(i) );
    if( armor == nullptr ) {
        return;
    }

    // If we are querying for only one side of the body, we ignore coverage
    // for parts on the opposite side of the body.
    const auto &opposite_side_parts = s == side::LEFT ? right_side_parts() : left_side_parts();

    for( const armor_portion_data &data : armor->data ) {
        if( data.covers.has_value() ) {
            if( !armor->sided || s == side::BOTH || s == side::num_sides ) {
                for( const bodypart_str_id &bpid : data.covers.value() ) {
                    cb( bpid );
                }
                continue;
            }
            for( const bodypart_str_id &bpid : data.covers.value() ) {
                if( std::find( opposite_side_parts.begin(), opposite_side_parts.end(),
                               bpid ) == opposite_side_parts.end() ) {
                    cb( bpid );
                }
            }
        }
    }
}

void ccb::domains::items::iterate_covered_body_parts_internal( const item &item_self,  const side s,
        const std::function<void( const bodypart_str_id & )> &cb,
        bool check_ablative_armor )
{
    iterate_helper( (&item_self), s, cb );

    //check for ablative armor too
    if( check_ablative_armor && ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : ccb::domains::items::get_ablative_pockets( item_self ) ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();

                iterate_helper( &ablative_armor, s, cb );
            }
        }
    }
}

bool ccb::domains::items::is_sided( const item &item_self )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    return t ? t->sided : false;
}

side ccb::domains::items::get_side( const item &item_self )
{
    // MSVC complains if directly cast double to enum
    return static_cast<side>(
               static_cast<int>(
                   item_self.get_var( var_lateral, static_cast<int>( side::BOTH ) )
               )
           );
}

bool ccb::domains::items::set_side( item &item_self,  side s )
{
    if( !ccb::domains::items::is_sided( item_self ) ) {
        return false;
    }

    if( s == side::BOTH ) {
        item_self.erase_var( var_lateral );
    } else {
        item_self.set_var( var_lateral, static_cast<int>( s ) );
    }

    return true;
}

bool ccb::domains::items::swap_side( item &item_self )
{
    return ccb::domains::items::set_side( item_self,  opposite_side( ccb::domains::items::get_side( item_self ) ) );
}

bool ccb::domains::items::is_ablative( const item &item_self )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    return t ? t->ablative : false;
}

bool ccb::domains::items::has_additional_encumbrance( const item &item_self )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    return t ? t->additional_pocket_enc : false;
}

bool ccb::domains::items::has_ripoff_pockets( const item &item_self )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    return t ? t->ripoff_chance : false;
}

bool ccb::domains::items::has_noisy_pockets( const item &item_self )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    return t ? t->noisy : false;
}

bool ccb::domains::items::is_worn_only_with( const item &item_self,  const item &it )
{
    return ccb::domains::items::is_power_armor( item_self ) && ccb::domains::items::is_power_armor( it ) && ccb::domains::items::covers( it,  bodypart_id( "torso" ) );
}
bool ccb::domains::items::is_worn_by_player( const item &item_self )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr ); // STEP3-LEGACY-WRAPPER (LF-ONLY)
    return world != nullptr && world->primary_avatar() != nullptr &&
           world->player().is_worn( item_self );
}

item::sizing ccb::domains::items::get_sizing( const item &item_self,  const Character &p )
{
    const islot_armor *armor_data = ccb::domains::items::find_armor_data( item_self );
    if( !armor_data ) {
        return item::sizing::ignore;
    }
    bool to_ignore = true;
    for( const armor_portion_data &piece : armor_data->data ) {
        if( piece.encumber != 0 ) {
            to_ignore = false;
        }
    }
    if( to_ignore ) {
        return item::sizing::ignore;
    } else {
        const bool small = p.get_size() == creature_size::tiny;

        const bool big = p.get_size() == creature_size::huge;

        if( item_self.has_flag( flag_INTEGRATED ) ) {
            if( big ) {
                return item::sizing::big_sized_big_char;
            } else if( small ) {
                return item::sizing::small_sized_small_char;
            } else {
                return item::sizing::human_sized_human_char;
            }
        }

        if( item_self.has_flag( flag_MORPHIC ) ) {
            if( big ) {
                return item::sizing::big_sized_big_char;
            } else if( small ) {
                return item::sizing::small_sized_small_char;
            } else {
                return item::sizing::human_sized_human_char;
            }
        }

        // due to the iterative nature of these features, something can fit and be undersized/oversized
        // but that is fine because we have separate logic to adjust encumbrance per each. One day we
        // may want to have fit be a flag that only applies if a piece of clothing is sized for you as there
        // is a bit of cognitive dissonance when something 'fits' and is 'oversized' and the same time
        const bool undersize = item_self.has_flag( flag_UNDERSIZE );
        const bool oversize = item_self.has_flag( flag_OVERSIZE );

        if( undersize ) {
            if( small ) {
                return item::sizing::small_sized_small_char;
            } else if( big ) {
                return item::sizing::small_sized_big_char;
            } else {
                return item::sizing::small_sized_human_char;
            }
        } else if( oversize ) {
            if( big ) {
                return item::sizing::big_sized_big_char;
            } else if( small ) {
                return item::sizing::big_sized_small_char;
            } else {
                return item::sizing::big_sized_human_char;
            }
        } else {
            if( big ) {
                return item::sizing::human_sized_big_char;
            } else if( small ) {
                return item::sizing::human_sized_small_char;
            } else {
                return item::sizing::human_sized_human_char;
            }
        }
    }
}

void ccb::domains::items::on_wear( item &item_self,  Character &p )
{
    if( ccb::domains::items::is_sided( item_self ) && ccb::domains::items::get_side( item_self ) == side::BOTH ) {
        if( item_self.has_flag( flag_SPLINT ) ) {
            ccb::domains::items::set_side( item_self,  side::LEFT );
            if( ( ccb::domains::items::covers( item_self,  bodypart_id( "leg_l" ) ) && p.is_limb_broken( bodypart_id( "leg_r" ) ) &&
                  !p.worn_with_flag( flag_SPLINT, bodypart_id( "leg_r" ) ) ) ||
                ( ccb::domains::items::covers( item_self,  bodypart_id( "arm_l" ) ) && p.is_limb_broken( bodypart_id( "arm_r" ) ) &&
                  !p.worn_with_flag( flag_SPLINT, bodypart_id( "arm_r" ) ) ) ) {
                ccb::domains::items::set_side( item_self,  side::RIGHT );
            }
        } else if( item_self.has_flag( flag_TOURNIQUET ) ) {
            ccb::domains::items::set_side( item_self,  side::LEFT );
            if( ( ccb::domains::items::covers( item_self,  bodypart_id( "leg_l" ) ) &&
                  p.has_effect( effect_bleed, body_part_leg_r ) &&
                  !p.worn_with_flag( flag_TOURNIQUET, bodypart_id( "leg_r" ) ) ) ||
                ( ccb::domains::items::covers( item_self,  bodypart_id( "arm_l" ) ) && p.has_effect( effect_bleed, body_part_arm_r ) &&
                  !p.worn_with_flag( flag_TOURNIQUET, bodypart_id( "arm_r" ) ) ) ) {
                ccb::domains::items::set_side( item_self,  side::RIGHT );
            }
        } else {
            // for sided items wear the item on the side which results in least encumbrance
            int lhs = 0;
            int rhs = 0;
            ccb::domains::items::set_side( item_self,  side::LEFT );
            for( const bodypart_id &bp : p.get_all_body_parts() ) {
                lhs += p.get_part_encumbrance( bp );
            }

            ccb::domains::items::set_side( item_self,  side::RIGHT );
            for( const bodypart_id &bp : p.get_all_body_parts() ) {
                rhs += p.get_part_encumbrance( bp );
            }

            ccb::domains::items::set_side( item_self,  lhs <= rhs ? side::LEFT : side::RIGHT );
        }
    }

    // if game is loaded - don't want ownership assigned during char creation
    if( p.world() != nullptr && p.world()->primary_avatar() != nullptr &&
        p.world()->player().getID().is_valid() ) {
        ccb::domains::items::handle_pickup_ownership( item_self,  p );
    }
    ccb::domains::character::on_item_acquire( p,  item_self );
    ccb::domains::character::on_item_wear( p,  item_self );
}

void ccb::domains::items::on_takeoff( item &item_self,  Character &p )
{
    ccb::domains::character::on_item_takeoff( p,  item_self );

    if( ccb::domains::items::is_sided( item_self ) ) {
        ccb::domains::items::set_side( item_self,  side::BOTH );
    }
    // reset any pockets to not have restrictions
    if( ccb::domains::items::is_ablative( item_self ) ) {
        for( item_pocket *pocket : ccb::domains::items::get_standard_pockets( item_self ) ) {
            pocket->set_no_rigid( {} );
        }
    }
}

bool ccb::domains::items::is_power_armor( const item &item_self )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( t == nullptr ) {
        return ccb::domains::items::is_pet_armor( item_self ) ? item_self.type->pet_armor->power_armor : false;
    }
    return t->power_armor;
}

int ccb::domains::items::max_worn( const item &item_self )
{
    return item_self.type->max_worn;
}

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

int ccb::domains::items::get_avg_coverage( const item &item_self,  const item::cover_type &type )
{
    const ccb::sim::WorldRuntime *const world = item_self.runtime_state().world != nullptr
            ? item_self.runtime_state().world
            : ( g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD: pending clothing_mod.cpp:109, gamemode_tutorial.cpp:381
    return ccb::domains::items::get_avg_coverage( item_self, world, type );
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


units::volume ccb::domains::items::get_pet_armor_max_vol( const item &item_self )
{
    return ccb::domains::items::is_pet_armor( item_self ) ? item_self.type->pet_armor->max_vol : 0_ml;
}

units::volume ccb::domains::items::get_pet_armor_min_vol( const item &item_self )
{
    return ccb::domains::items::is_pet_armor( item_self ) ? item_self.type->pet_armor->min_vol : 0_ml;
}

std::string ccb::domains::items::get_pet_armor_bodytype( const item &item_self )
{
    return ccb::domains::items::is_pet_armor( item_self ) ? item_self.type->pet_armor->bodytype : "";
}

float ccb::domains::items::get_clothing_mod_val_for_damage_type( const item &item_self,  const damage_type_id &dmg_type )
{
    // FIXME: Hardcoded damage types
    if( dmg_type == damage_bash ) {
        return ccb::domains::items::get_clothing_mod_val( item_self,  clothing_mod_type_bash );
    } else if( dmg_type == damage_cut ) {
        return ccb::domains::items::get_clothing_mod_val( item_self,  clothing_mod_type_cut );
    } else if( dmg_type == damage_bullet ) {
        return ccb::domains::items::get_clothing_mod_val( item_self,  clothing_mod_type_bullet );
    } else if( dmg_type == damage_heat ) {
        return ccb::domains::items::get_clothing_mod_val( item_self,  clothing_mod_type_fire );
    } else if( dmg_type == damage_acid ) {
        return ccb::domains::items::get_clothing_mod_val( item_self,  clothing_mod_type_acid );
    }
    return 0.0f; // No mods for other damage types
}

int ccb::domains::items::breathability( const item &item_self,  const bodypart_id &bp )
{
    const bool bp_null = bp == bodypart_id();
    // if the armor doesn't have armor data
    // or its not on a specific limb
    if( bp_null || ccb::domains::items::armor_made_of( item_self,  bp ).empty() ) {
        return ccb::domains::items::breathability( item_self );
    }
    const armor_portion_data *a = ccb::domains::items::portion_for_bodypart( item_self,  bp );
    if( a == nullptr ) {
        //This body part might still be covered by attachments of this armor (for example face shield).
        //Check their breathability.
        if( ccb::domains::items::is_ablative( item_self ) ) {
            for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
                if( !pocket->empty() ) {
                    // get the contained plate
                    const item &ablative_armor = pocket->front();
                    if( ccb::domains::items::covers( ablative_armor,  bp ) ) {
                        return ccb::domains::items::breathability( ablative_armor,  bp );
                    }
                }
            }
        }
        // if it doesn't cover it breathes great
        return 100;
    }

    return a->breathability;
}

int ccb::domains::items::breathability( const item &item_self )
{
    // very rudimentary average for simple armor and non limb based situations
    int breathability = 0;

    const int total = item_self.type->mat_portion_total == 0 ? 1 : item_self.type->mat_portion_total;
    const std::map<material_id, int> mats = item_self.made_of();
    if( !mats.empty() ) {
        for( const auto &m : mats ) {
            breathability += m.first->breathability() * m.second;
        }
        // Average based portion of materials
        breathability /= total;
    }

    return breathability;
}

int ccb::domains::items::chip_resistance( const item &item_self,  bool worst, const bodypart_id &bp )
{
    int res = worst ? INT_MAX : INT_MIN;
    if( bp != bodypart_id() ) {
        const std::vector<const part_material *> &armor_mats = ccb::domains::items::armor_made_of( item_self,  bp );
        // If we have armour portion materials for this body part, use that instead
        if( !armor_mats.empty() ) {
            for( const part_material *m : armor_mats ) {
                const int val = m->id->chip_resist() * m->cover;
                res = worst ? std::min( res, val ) : std::max( res, val );
            }
            if( res == INT_MAX || res == INT_MIN ) {
                return 2;
            }
            res /= 100;
            if( res <= 0 ) {
                return 0;
            }
            return res;
        }
    }

    const int total = item_self.type->mat_portion_total == 0 ? 1 : item_self.type->mat_portion_total;
    for( const std::pair<const material_id, int> &mat : item_self.made_of() ) {
        const int val = ( mat.first->chip_resist() * mat.second ) / total;
        res = worst ? std::min( res, val ) : std::max( res, val );
    }

    if( res == INT_MAX || res == INT_MIN ) {
        return 2;
    }

    if( res <= 0 ) {
        return 0;
    }

    return res;
}

void ccb::domains::items::mitigate_damage( const item &item_self,  damage_unit &du, const bodypart_id &bp, int roll )
{
    const resistances res = resistances( item_self, false, roll, bp );
    const float mitigation = res.get_effective_resist( du );
    // get_effective_resist subtracts the flat penetration value before multiplying the remaining armor.
    // therefore, res_pen is reduced by the full value of the item's armor value even though mitigation might be smaller (such as an attack with a 0.5 armor multiplier)
    du.res_pen -= res.type_resist( du.type );
    du.res_pen = std::max( 0.0f, du.res_pen );
    du.amount -= mitigation;
    du.amount = std::max( 0.0f, du.amount );
}

void ccb::domains::items::mitigate_damage( const item &item_self,  damage_unit &du, const sub_bodypart_id &bp, int roll )
{
    const resistances res = resistances( item_self, false, roll, bp );
    const float mitigation = res.get_effective_resist( du );
    // get_effective_resist subtracts the flat penetration value before multiplying the remaining armor.
    // therefore, res_pen is reduced by the full value of the item's armor value even though mitigation might be smaller (such as an attack with a 0.5 armor multiplier)
    du.res_pen -= res.type_resist( du.type );
    du.res_pen = std::max( 0.0f, du.res_pen );
    du.amount -= mitigation;
    du.amount = std::max( 0.0f, du.amount );
}

std::vector<const part_material *> ccb::domains::items::armor_made_of( const item &item_self,  const bodypart_id &bp )
{
    std::vector<const part_material *> matlist;
    const islot_armor *a = ccb::domains::items::find_armor_data( item_self );
    if( a == nullptr || a->data.empty() || !ccb::domains::items::covers( item_self,  bp ) ) {
        return matlist;
    }
    for( const armor_portion_data &d : a->data ) {
        if( !d.covers.has_value() ) {
            continue;
        }
        for( const bodypart_str_id &bpid : d.covers.value() ) {
            if( bp != bpid ) {
                continue;
            }
            matlist.reserve( matlist.size() + d.materials.size() );
            for( const part_material &m : d.materials ) {
                matlist.emplace_back( &m );
            }
            break;
        }
        if( !matlist.empty() ) {
            break;
        }
    }
    if( ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();
                auto abl_mat = ccb::domains::items::armor_made_of( ablative_armor,  bp );
                //It is not clear how to aggregate armor material from different pockets.
                //A vest might contain two different plates from different materials.
                //But only one plate can be hit at one attack (according to Character::ablative_armor_absorb).
                //So for now return here only material for one plate + base clothing materials.
                if( !abl_mat.empty() ) {
                    matlist.insert( std::end( matlist ), std::begin( abl_mat ), std::end( abl_mat ) );
                    return matlist;
                }

            }
        }
    }
    return matlist;
}

std::vector<const part_material *> ccb::domains::items::armor_made_of( const item &item_self,  const sub_bodypart_id &bp )
{
    std::vector<const part_material *> matlist;
    const islot_armor *a = ccb::domains::items::find_armor_data( item_self );
    if( a == nullptr || a->data.empty() || !ccb::domains::items::covers( item_self,  bp ) ) {
        return matlist;
    }
    for( const armor_portion_data &d : a->sub_data ) {
        if( d.sub_coverage.empty() ) {
            continue;
        }
        for( const sub_bodypart_str_id &bpid : d.sub_coverage ) {
            if( bp != bpid ) {
                continue;
            }
            for( const part_material &m : d.materials ) {
                matlist.emplace_back( &m );
            }
            break;
        }
        if( !matlist.empty() ) {
            break;
        }
    }
    if( ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();
                auto abl_mat = ccb::domains::items::armor_made_of( ablative_armor,  bp );
                if( !abl_mat.empty() ) {
                    matlist.insert( std::end( matlist ), std::begin( abl_mat ), std::end( abl_mat ) );
                    return matlist;
                }

            }
        }
    }
    return matlist;
}

bool ccb::domains::items::is_holster( const item &item_self )
{
    return item_self.type->can_use( "holster" );
}

const islot_armor *ccb::domains::items::find_armor_data( const item &item_self )
{
    if( item_self.type->armor ) {
        return &*item_self.type->armor;
    }
    // Currently the only way to make a non-armor item into armor is to install a gun mod.
    // The gunmods are stored in the items contents, as are the contents of a container, and the
    // tools in a tool belt (a container actually), or the ammo in a quiver (container again).
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        if( mod->type->armor ) {
            return &*mod->type->armor;
        }
    }
    return nullptr;
}

bool ccb::domains::items::is_pet_armor( const item &item_self,  bool on_pet )
{
    bool is_worn = on_pet && !item_self.get_var( "pet_armor", "" ).empty();
    return item_self.has_flag( flag_IS_PET_ARMOR ) && ( is_worn || !on_pet );
}

bool item::is_armor() const
{
    return ccb::domains::items::find_armor_data( *this ) != nullptr || has_flag( flag_IS_ARMOR );
}

int ccb::domains::items::wind_resist( const item &item_self )
{
    std::vector<const material_type *> materials = ccb::domains::items::made_of_types( item_self );
    if( materials.empty() ) {
        debugmsg( "Called item::wind_resist on an item (%s) made of nothing!", item_self.tname() );
        return 99;
    }

    int best = -1;
    for( const material_type *mat : materials ) {
        std::optional<int> resistance = mat->wind_resist();
        if( resistance && *resistance > best ) {
            best = *resistance;
        }
    }

    // Default to 99% effective
    if( best == -1 ) {
        return 99;
    }

    return best;
}

bool ccb::domains::items::is_soft( const item &item_self )
{
    if( item_self.has_flag( flag_SOFT ) ) {
        return true;
    } else if( item_self.has_flag( flag_HARD ) ) {
        return false;
    }

    const std::map<material_id, int> &mats = item_self.made_of();
    return std::all_of( mats.begin(), mats.end(), []( const std::pair<material_id, int> &mid ) {
        return mid.first->soft();
    } );
}

bool ccb::domains::items::is_rigid( const item &item_self )
{
    // overrides for the item overall
    if( item_self.has_flag( flag_SOFT ) ) {
        return false;
    } else if( item_self.has_flag( flag_HARD ) ) {
        return true;
    }

    // if the item has no armor data it isn't rigid
    const islot_armor *armor = ccb::domains::items::find_armor_data( item_self );
    if( armor == nullptr ) {
        return false;
    }

    bool is_rigid = false;

    for( const armor_portion_data &portion : armor->sub_data ) {
        is_rigid |= portion.rigid;
    }

    // check if ablative pieces are rigid too
    if( ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();
                is_rigid |= ccb::domains::items::is_rigid( ablative_armor );
            }
        }
    }

    return is_rigid;
}

bool ccb::domains::items::is_comfortable( const item &item_self )
{
    // overrides for the item overall
    // NO_WEAR_EFFECT is there for jewelry and the like which is too small to be considered
    if( item_self.has_flag( flag_SOFT ) || item_self.has_flag( flag_PADDED ) || item_self.has_flag( flag_NO_WEAR_EFFECT ) ) {
        return true;
    } else if( item_self.has_flag( flag_HARD ) ) {
        return false;
    }

    // if the item has no armor data it isn't rigid
    const islot_armor *armor = ccb::domains::items::find_armor_data( item_self );
    if( armor == nullptr ) {
        return true;
    }

    for( const armor_portion_data &portion : armor->sub_data ) {
        if( portion.comfortable ) {
            return true;
        }
    }

    return false;
}

template <typename T>
bool ccb::domains::items::is_bp_rigid( const item &item_self,  const T &bp )
{
    // overrides for the item overall
    if( item_self.has_flag( flag_SOFT ) ) {
        return false;
    } else if( item_self.has_flag( flag_HARD ) ) {
        return true;
    }

    const armor_portion_data *portion = ccb::domains::items::portion_for_bodypart( item_self, bp );

    bool is_rigid = false;

    if( portion ) {
        is_rigid |= portion->rigid;
    }

    // check if ablative pieces are rigid too
    if( ccb::domains::items::is_ablative( item_self ) ) {
        for( const item_pocket *pocket : item_self.get_contents().get_ablative_pockets() ) {
            if( !pocket->empty() ) {
                // get the contained plate
                const item &ablative_armor = pocket->front();
                is_rigid |= ccb::domains::items::is_bp_rigid( ablative_armor, bp );
            }
        }
    }

    return is_rigid;
}

// initialize for sub_bodyparts and body parts
template bool ccb::domains::items::is_bp_rigid<sub_bodypart_id>( const item &item_self, const sub_bodypart_id &bp );

template bool ccb::domains::items::is_bp_rigid<bodypart_id>( const item &item_self, const bodypart_id &bp );

template <typename T>
bool ccb::domains::items::is_bp_rigid_selective( const item &item_self,  const T &bp )
{
    bool is_rigid;

    const armor_portion_data *portion = ccb::domains::items::portion_for_bodypart( item_self, bp );

    if( !portion ) {
        return false;
    }

    // overrides for the item overall
    if( item_self.has_flag( flag_SOFT ) ) {
        is_rigid = false;
    } else if( item_self.has_flag( flag_HARD ) ) {
        is_rigid = true;
    } else {
        is_rigid = portion->rigid;
    }

    return is_rigid && portion->rigid_layer_only;
}

// initialize for sub_bodyparts and body parts
template bool ccb::domains::items::is_bp_rigid_selective<sub_bodypart_id>( const item &item_self, const sub_bodypart_id &bp );

template bool ccb::domains::items::is_bp_rigid_selective<bodypart_id>( const item &item_self, const bodypart_id &bp );

template <typename T>
bool ccb::domains::items::is_bp_comfortable( const item &item_self,  const T &bp )
{
    // overrides for the item overall
    // NO_WEAR_EFFECT is there for jewelry and the like which is too small to be considered
    if( item_self.has_flag( flag_SOFT ) || item_self.has_flag( flag_PADDED ) || item_self.has_flag( flag_NO_WEAR_EFFECT ) ) {
        return true;
    } else if( item_self.has_flag( flag_HARD ) ) {
        return false;
    }

    const armor_portion_data *portion = ccb::domains::items::portion_for_bodypart( item_self, bp );

    if( !portion ) {
        return false;
    }

    return portion->comfortable;
}

// initialize for sub_bodyparts and body parts
template bool ccb::domains::items::is_bp_comfortable<sub_bodypart_id>( const item &item_self, const sub_bodypart_id &bp );

template bool ccb::domains::items::is_bp_comfortable<bodypart_id>( const item &item_self, const bodypart_id &bp );

bool ccb::domains::items::has_clothing_mod( const item &item_self )
{
    for( const clothing_mod &cm : clothing_mods::get_all() ) {
        if( item_self.has_own_flag( cm.flag ) ) {
            return true;
        }
    }
    return false;
}

static const std::string &get_clothing_mod_val_key( clothing_mod_type type )
{
    const static auto cache = ( []() {
        std::array<std::string, clothing_mods::all_clothing_mod_types.size()> res;
        for( const clothing_mod_type &type : clothing_mods::all_clothing_mod_types ) {
            res[type] = CLOTHING_MOD_VAR_PREFIX + clothing_mods::string_from_clothing_mod_type(
                            clothing_mods::all_clothing_mod_types[type]
                        );
        }
        return res;
    } )();

    return cache[ type ];
}

float ccb::domains::items::get_clothing_mod_val( const item &item_self,  clothing_mod_type type )
{
    return item_self.get_var( get_clothing_mod_val_key( type ), 0.0f );
}

void ccb::domains::items::update_clothing_mod_val( item &item_self )
{
    for( const clothing_mod_type &type : clothing_mods::all_clothing_mod_types ) {
        float tmp = 0.0f;
        for( const clothing_mod &cm : clothing_mods::get_all_with( type ) ) {
            if( item_self.has_own_flag( cm.flag ) ) {
                tmp += cm.get_mod_val( type, item_self );
            }
        }
        item_self.set_var( get_clothing_mod_val_key( type ), tmp );
    }
}

std::list<item *> ccb::domains::items::all_ablative_armor( item &item_self )
{
    return item_self.get_contents().all_ablative_armor();
}

std::list<const item *> ccb::domains::items::all_ablative_armor( const item &item_self )
{
    return item_self.get_contents().all_ablative_armor();
}
