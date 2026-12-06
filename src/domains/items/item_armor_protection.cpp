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


static const std::string CLOTHING_MOD_VAR_PREFIX( "clothing_mod_" );
static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_heat( "heat" );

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

void ccb::domains::items::update_clothing_mod_val( item &item_self,
        const Character *const viewer )
{
    for( const clothing_mod_type &type : clothing_mods::all_clothing_mod_types ) {
        float tmp = 0.0f;
        for( const clothing_mod &cm : clothing_mods::get_all_with( type ) ) {
            if( item_self.has_own_flag( cm.flag ) ) {
                tmp += cm.get_mod_val( type, item_self, viewer );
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
