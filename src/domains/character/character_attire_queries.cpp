#include "domains/character/character_attire.h"
#include "sim/prompts/inventory_prompt_port.h"

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/color.h"
#include <item.h>
#include "domains/items/item_location.h"
#include "domains/systems/ret_val.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <ostream>

#include "domains/character/avatar_action.h"
#include "domains/character/bodygraph.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/items/item_source.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/fire.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/combat/melee.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/items/relic.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/value_ptr.h"
#include "domains/game/viewer.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/player_control.h"

#include "domains/character/character_attire_split_internal.h"

static const flag_id json_flag_ONE_PER_LAYER( "ONE_PER_LAYER" );
static const flag_id json_flag_SHAPESHIFTED_ARMOR( "SHAPESHIFTED_ARMOR" );

ret_val<void> Character::can_takeoff( const item &it, const std::list<item> *res )
{
    if( !inventory_.worn.is_worn( it ) ) {
        return ret_val<void>::make_failure( attire_character_controlled( *this ) ? _( "You are not wearing that item." ) :
                                            _( "<npcname> isn't wearing that item." ) );
    }

    if( it.has_flag( flag_INTEGRATED ) ) {
        return ret_val<void>::make_failure( attire_character_controlled( *this ) ?
                                            _( "You can't remove a part of your body." ) :
                                            _( "<npcname> can't remove a part of their body." ) );
    }
    if( res == nullptr && !ccb::domains::character::get_dependent_worn_items( *this,  it ).empty() ) {
        return ret_val<void>::make_failure( attire_character_controlled( *this ) ?
                                            _( "You can't take off power armor while wearing other power armor components." ) :
                                            _( "<npcname> can't take off power armor while wearing other power armor components." ) );
    }
    if( it.has_flag( flag_NO_TAKEOFF ) ) {
        return ret_val<void>::make_failure( attire_character_controlled( *this ) ?
                                            _( "You can't take that item off." ) :
                                            _( "<npcname> can't take that item off." ) );
    }
    if( it.has_flag( json_flag_SHAPESHIFTED_ARMOR ) ) {
        return ret_val<void>::make_failure( attire_character_controlled( *this ) ?
                                            _( "That item is currently shapeshifted into your form." ) :
                                            _( "That item is currently shapeshifted into <npcname>'s form." ) );
    }
    return ret_val<void>::make_success();
}

bool Character::takeoff( item_location loc, std::list<item> *res )
{
    const std::string name = loc->tname();
    const bool success = inventory_.worn.takeoff( loc, res, *this );

    if( success ) {
        add_msg_player_or_npc( _( "You take off your %s." ),
                               _( "<npcname> takes off their %s." ),
                               name );

        ccb::domains::character::recalc_sight_limits( *this );
        calc_encumbrance();
        inventory_.worn.recalc_ablative_blocking( this );
        ccb::domains::character::calc_discomfort( *this );
        body_state_.recoil = MAX_RECOIL;
        return true;
    } else {
        return false;
    }
}

bool Character::takeoff( int pos )
{
    item_location loc = item_location( *this, &ccb::domains::character::i_at( *this,  pos ) );
    return takeoff( loc );
}

bool Character::is_wearing( const itype_id &it ) const
{
    return inventory_.worn.is_worn( it );
}

bool ccb::domains::character::is_wearing_on_bp( const Character &char_self,  const itype_id &it, const bodypart_id &bp )
{
    return char_self.inventory_state().worn.is_wearing_on_bp( it, bp );
}

bool Character::worn_with_flag( const flag_id &f, const bodypart_id &bp ) const
{
    return inventory_.worn.worn_with_flag( f, bp );
}

bool Character::worn_with_flag( const flag_id &f ) const
{
    return inventory_.worn.worn_with_flag( f );
}

item ccb::domains::character::item_worn_with_flag( const Character &char_self,  const flag_id &f, const bodypart_id &bp )
{
    return char_self.inventory_state().worn.item_worn_with_flag( f, bp );
}

item ccb::domains::character::item_worn_with_flag( const Character &char_self,  const flag_id &f )
{
    return char_self.inventory_state().worn.item_worn_with_flag( f );
}

item *ccb::domains::character::item_worn_with_id( Character &char_self,  const itype_id &i )
{
    return char_self.inventory_state().worn.item_worn_with_id( i );
}

bool ccb::domains::character::wearing_something_on( const Character &char_self,  const bodypart_id &bp )
{
    return char_self.inventory_state().worn.wearing_something_on( bp );
}

bool ccb::domains::character::wearing_fitting_on( const Character &char_self,  const bodypart_id &bp )
{
    return char_self.inventory_state().worn.wearing_fitting_on( bp );
}

bool ccb::domains::character::is_barefoot( const Character &char_self )
{
    return char_self.inventory_state().worn.is_barefoot();
}

std::optional<const item *> outfit::item_worn_with_inv_let( const char invlet ) const
{
    for( const item &i : worn ) {
        if( i.invlet == invlet ) {
            return &i;
        }
    }
    return std::nullopt;
}

side outfit::is_wearing_shoes( const bodypart_id &bp ) const
{
    bool any_left_foot_is_covered = false;
    bool any_right_foot_is_covered = false;
    const auto exempt = []( const item & worn_item ) {
        return worn_item.has_flag( flag_BELTED ) ||
               worn_item.has_flag( flag_PERSONAL ) ||
               worn_item.has_flag( flag_AURA ) ||
               worn_item.has_flag( flag_SEMITANGIBLE ) ||
               worn_item.has_flag( flag_SKINTIGHT );
    };
    for( const item &worn_item : worn ) {
        // ... wearing...
        if( !ccb::domains::items::covers( worn_item,  bp ) ) {
            continue;
        }
        // ... a shoe?
        if( exempt( worn_item ) ) {
            continue;
        }
        any_left_foot_is_covered = bp->part_side == side::LEFT ||
                                   bp->part_side == side::BOTH ||
                                   any_left_foot_is_covered;
        any_right_foot_is_covered = bp->part_side == side::RIGHT ||
                                    bp->part_side == side::BOTH ||
                                    any_right_foot_is_covered;
    }

    if( any_left_foot_is_covered && any_right_foot_is_covered ) {
        return side::BOTH;
    } else if( any_left_foot_is_covered ) {
        return side::LEFT;
    } else if( any_right_foot_is_covered ) {
        return side::RIGHT;
    } else {
        return side::num_sides;
    }
}

bool ccb::domains::character::is_wearing_shoes( const Character &char_self,  const side &check_side )
{
    side side_covered = side::num_sides;
    bool any_left_foot_is_covered = false;
    bool any_right_foot_is_covered = false;

    for( const bodypart_id &part : char_self.get_all_body_parts() ) {
        // Is any right|left foot...
        if( !part->has_type( bp_type::foot ) ) {
            continue;
        }
        side_covered = char_self.inventory_state().worn.is_wearing_shoes( part );

        // early return if we've found a match
        switch( side_covered ) {
            case side::RIGHT:
                if( check_side == side::RIGHT ) {
                    return true;
                }
                any_right_foot_is_covered = true;
                break;
            case side::LEFT:
                if( check_side == side::LEFT ) {
                    return true;
                }
                any_left_foot_is_covered = true;
                break;
            case side::BOTH:
                // if we returned both
                return true;
                break;
            case side::num_sides:
                break;
        }

        // check if we've found both sides and are looking for both sides
        if( check_side == side::BOTH && any_right_foot_is_covered && any_left_foot_is_covered ) {
            return true;
        }
    }

    // fall through return if we haven't found a match
    return false;
}

bool ccb::domains::character::is_worn_item_visible( const Character &char_self,  std::list<item>::const_iterator worn_item )
{
    const body_part_set worn_item_body_parts = ccb::domains::items::get_covered_body_parts( *(worn_item) );
    return char_self.inventory_state().worn.is_worn_item_visible( worn_item, worn_item_body_parts );
}

std::list<item_location> ccb::domains::character::get_visible_worn_items( const Character &char_self )
{
    return const_cast<outfit &>( char_self.inventory_state().worn ).get_visible_worn_items( char_self );
}

double ccb::domains::character::armwear_factor( const Character &char_self )
{
    double ret = 0;
    if( ccb::domains::character::wearing_something_on( char_self,  body_part_arm_l ) ) {
        ret += .5;
    }
    if( ccb::domains::character::wearing_something_on( char_self,  body_part_arm_r ) ) {
        ret += .5;
    }
    return ret;
}

int ccb::domains::character::shoe_type_count( const Character &char_self,  const itype_id &it )
{
    int ret = 0;
    if( ccb::domains::character::is_wearing_on_bp( char_self,  it, body_part_foot_l ) ) {
        ret++;
    }
    if( ccb::domains::character::is_wearing_on_bp( char_self,  it, body_part_foot_r ) ) {
        ret++;
    }
    return ret;
}

bool outfit::one_per_layer_change_side( item &it, const Character &guy ) const
{
    // test with a swapped side
    item it_copy( it );
    ccb::domains::items::swap_side( it_copy );

    const bool item_one_per_layer = it_copy.has_flag( json_flag_ONE_PER_LAYER );
    for( const item &worn_item : worn ) {
        if( &worn_item == &it ) {
            continue;
        }
        if( item_one_per_layer && worn_item.has_flag( json_flag_ONE_PER_LAYER ) ) {
            const std::optional<side> sidedness_conflict = ccb::domains::items::covers_overlaps( it_copy,  worn_item );
            if( sidedness_conflict ) {
                const std::string player_msg = string_format(
                                                   _( "Your %s conflicts with %s, so you cannot swap its side." ),
                                                   it_copy.tname(), worn_item.tname() );
                const std::string npc_msg = string_format(
                                                _( "<npcname>'s %s conflicts with %s so they cannot swap its side." ),
                                                it_copy.tname(), worn_item.tname() );
                guy.add_msg_player_or_npc( m_info, player_msg, npc_msg );
                return false;
            }
        }
    }
    return true;
}

bool outfit::check_rigid_change_side( item &it, const Character &guy ) const
{
    if( !check_rigid_conflicts( it,
                                ccb::domains::items::get_side( it ) == side::LEFT ? side::RIGHT : side::LEFT ).success() ) {
        const std::string player_msg = string_format(
                                           _( "Your %s conflicts with hard armor on your other side so you can't swap it." ),
                                           it.tname() );
        const std::string npc_msg = string_format(
                                        _( "<npcname>'s %s conflicts with hard armor on your other side so they can't swap it." ),
                                        it.tname() );
        guy.add_msg_player_or_npc( m_info, player_msg, npc_msg );
        return false;
    }
    return true;
}

bool ccb::domains::character::change_side( Character &char_self,  item &it, bool interactive )
{
    if( !ccb::domains::items::is_sided( it ) ) {
        if( interactive ) {
            char_self.add_msg_player_or_npc( m_info,
                                   _( "You cannot swap the side on which your %s is worn." ),
                                   _( "<npcname> cannot swap the side on which their %s is worn." ),
                                   it.tname() );
        }
        return false;
    }

    if( !char_self.inventory_state().worn.one_per_layer_change_side( it, char_self ) ) {
        return false;
    }

    if( !char_self.inventory_state().worn.check_rigid_change_side( it, char_self ) ) {
        return false;
    }

    //if made it here then swap the item
    ccb::domains::items::swap_side( it );

    if( interactive ) {
        char_self.add_msg_player_or_npc( m_info, _( "You swap the side on which your %s is worn." ),
                               _( "<npcname> swaps the side on which their %s is worn." ),
                               it.tname() );
    }

    char_self.mod_moves( -250 );
    char_self.calc_encumbrance();
    ccb::domains::character::calc_discomfort( char_self );

    return true;
}

bool ccb::domains::character::change_side( Character &char_self,  item_location &loc, bool interactive )
{
    if( !loc || !char_self.is_worn( *loc ) ) {
        if( interactive ) {
            char_self.add_msg_player_or_npc( m_info,
                                   _( "You are not wearing that item." ),
                                   _( "<npcname> isn't wearing that item." ) );
        }
        return false;
    }

    return ccb::domains::character::change_side( char_self,  *loc, interactive );
}

bool ccb::domains::character::is_wearing_power_armor( const Character &char_self,  bool *hasHelmet )
{
    return char_self.inventory_state().worn.is_wearing_power_armor( hasHelmet );
}

bool ccb::domains::character::is_wearing_active_power_armor( const Character &char_self )
{
    return char_self.inventory_state().worn.is_wearing_active_power_armor();
}

bool ccb::domains::character::is_wearing_active_optcloak( const Character &char_self )
{
    return char_self.inventory_state().worn.is_wearing_active_optcloak();
}

static void layer_item( std::map<bodypart_id, encumbrance_data> &vals, const item &it,
                        std::map<sub_bodypart_id, layer_level> &highest_layer_so_far, const Character &c )
{
    body_part_set covered_parts = ccb::domains::items::get_covered_body_parts( it );
    for( const bodypart_id &bp : c.get_all_body_parts() ) {
        if( !covered_parts.test( bp.id() ) ) {
            continue;
        }

        const std::vector<layer_level> item_layers = ccb::domains::items::get_layer( it,  bp );
        int encumber_val = ccb::domains::items::get_encumber( it,  c, bp.id() );
        int layering_encumbrance = clamp( encumber_val, 2, 10 );

        /*
         * Setting layering_encumbrance to 0 at this point makes the item cease to exist
         * for the purposes of the layer penalty system. (normally an item has a minimum
         * layering_encumbrance of 2 )
         * Personal layer items and semitangible items do not conflict.
         */
        if( it.has_flag( flag_SEMITANGIBLE ) ) {
            encumber_val = 0;
            layering_encumbrance = 0;
        }
        if( it.has_flag( flag_PERSONAL ) ) {
            layering_encumbrance = 0;
        }
        for( layer_level item_layer : item_layers ) {
            // do the sublayers of this armor conflict
            bool conflicts = false;

            // check if we've already added conflict for the layer and body part since each sbp is checked individually
            std::map<layer_level, bool> bpcovered;

            // add the sublocations to the overall body part layer and update if we are conflicting
            for( sub_bodypart_id &sbp : ccb::domains::items::get_covered_sub_body_parts( it ) ) {
                if( std::count_if( bp->sub_parts.begin(),
                bp->sub_parts.end(), [sbp]( const sub_bodypart_str_id & bpid ) {
                return sbp.id() == bpid;
                } ) == 0 ) {
                    // the sub part isn't part of the bodypart we are checking
                    continue;
                }
                // bit hacky but needed since we are doing one layer at a time
                std::vector<layer_level> ll;
                ll.push_back( item_layer );
                if( !ccb::domains::items::has_layer( it,  ll, sbp ) ) {
                    // skip this layer and sbp if it doesn't cover it
                    continue;
                }

                if( item_layer >= highest_layer_so_far[sbp] ) {
                    conflicts = vals[bp].add_sub_location( item_layer, sbp );
                } else {
                    // if it is on a lower layer it conflicts for sure
                    conflicts = true;
                }

                highest_layer_so_far[sbp] = std::max( highest_layer_so_far[sbp], item_layer );

                // Apply layering penalty to this layer, as well as any layer worn
                // within it that would normally be worn outside of it.
                for( layer_level penalty_layer = item_layer;
                     penalty_layer <= highest_layer_so_far[sbp]; ++penalty_layer ) {

                    // make sure we haven't already found a subpart that covers and would cause penalty
                    if( !bpcovered[penalty_layer] ) {
                        vals[bp].layer( penalty_layer, layering_encumbrance, conflicts );
                        bpcovered[penalty_layer] = true;
                    }
                }
            }
        }
        vals[bp].armor_encumbrance += encumber_val;
    }
}

/*
 * Encumbrance logic:
 * Some clothing is intrinsically encumbering, such as heavy jackets, backpacks, body armor, etc.
 * These simply add their encumbrance value to each body part they cover.
 * In addition, each article of clothing after the first in a layer imposes an additional penalty.
 * e.g. one shirt will not encumber you, but two is tight and starts to restrict movement.
 * Clothes on separate layers don't interact, so if you wear e.g. a light jacket over a shirt,
 * they're intended to be worn that way, and don't impose a penalty.
 * The default is to assume that clothes do not fit, clothes that are "fitted" either
 * reduce the encumbrance penalty by ten, or if that is already 0, they reduce the layering effect.
 *
 * Use cases:
 * What would typically be considered normal "street clothes" should not be considered encumbering.
 * T-shirt, shirt, jacket on torso/arms, underwear and pants on legs, socks and shoes on feet.
 * This is currently handled by each of these articles of clothing
 * being on a different layer and/or body part, therefore accumulating no encumbrance.
 */
void outfit::item_encumb( std::map<bodypart_id, encumbrance_data> &vals,
                          const item &new_item, const Character &guy ) const
{
    // reset all layer data
    vals = std::map<bodypart_id, encumbrance_data>();

    // Figure out where new_item would be worn
    std::list<item>::const_iterator new_item_position = worn.end();
    if( !new_item.is_null() ) {
        // const_cast required to work around g++-4.8 library bug
        // see the commit that added this comment to understand why
        new_item_position =
            const_cast<outfit *>( this )->position_to_wear_new_item( new_item );
    }

    // Track highest layer observed so far so we can penalize out-of-order
    // items
    std::map<sub_bodypart_id, layer_level> highest_layer_so_far;

    for( auto w_it = worn.begin(); w_it != worn.end(); ++w_it ) {
        if( w_it == new_item_position ) {
            layer_item( vals, new_item, highest_layer_so_far, guy );
        }
        layer_item( vals, *w_it, highest_layer_so_far, guy );
    }

    if( worn.end() == new_item_position && !new_item.is_null() ) {
        layer_item( vals, new_item, highest_layer_so_far, guy );
    }

    // make sure values are sane
    for( const bodypart_id &bp : guy.get_all_body_parts() ) {
        encumbrance_data &elem = vals[bp];

        for( const layer_details &cur_layer : elem.layer_penalty_details ) {
            // only apply the layers penalty to the limb if it is conflicting
            if( cur_layer.is_conflicting ) {
                elem.layer_penalty += cur_layer.total;
            }
        }

        elem.armor_encumbrance = std::max( 0, elem.armor_encumbrance );

        // Add armor and layering penalties for the final values
        elem.encumbrance += elem.armor_encumbrance + elem.layer_penalty;
    }
}
