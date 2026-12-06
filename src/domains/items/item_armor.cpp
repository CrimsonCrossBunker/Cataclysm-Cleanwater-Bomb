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


static const std::string var_lateral( "lateral" );
static const efftype_id effect_bleed( "bleed" );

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

