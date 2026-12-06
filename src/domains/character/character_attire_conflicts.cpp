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
static const sub_bodypart_str_id sub_body_part_foot_sole_l( "foot_sole_l" );
static const sub_bodypart_str_id sub_body_part_foot_sole_r( "foot_sole_r" );

units::mass get_selected_stack_weight( const item *i, const std::map<const item *, int> &without )
{
    auto stack = without.find( i );
    if( stack != without.end() ) {
        int selected = stack->second;
        item copy = *i;
        copy.charges = selected;
        return copy.weight();
    }

    return 0_gram;
}

size_t outfit::size() const
{
    return worn.size();
}

bool outfit::is_worn( const item &clothing ) const
{
    for( const item &elem : worn ) {
        if( &clothing == &elem ) {
            return true;
        }
    }
    return false;
}

bool outfit::is_worn( const itype_id &clothing ) const
{
    for( const item &i : worn ) {
        if( i.typeId() == clothing ) {
            return true;
        }
    }
    return false;
}
bool outfit::is_worn_module( const item &thing ) const

{
    return thing.has_flag( flag_CANT_WEAR ) &&
    std::any_of( worn.cbegin(), worn.cend(), [&thing]( item const & elem ) {
        return elem.has_flag( flag_MODULE_HOLDER ) &&
               ccb::domains::items::contained_where( elem,  thing ) != nullptr;
    } );
}

bool outfit::is_wearing_on_bp( const itype_id &clothing, const bodypart_id &bp ) const
{
    for( const item &i : worn ) {
        if( i.typeId() == clothing && ccb::domains::items::covers( i,  bp ) ) {
            return true;
        }
    }
    return false;
}

bool outfit::worn_with_flag( const flag_id &f, const bodypart_id &bp ) const
{
    return std::any_of( worn.begin(), worn.end(), [&f, bp]( const item & it ) {
        return it.has_flag( f ) && ( bp == bodypart_str_id::NULL_ID() || ccb::domains::items::covers( it,  bp ) );
    } );
}

bool outfit::worn_with_flag( const flag_id &f ) const
{
    return std::any_of( worn.begin(), worn.end(), [&f]( const item & it ) {
        return it.has_flag( f );
    } );
}

bool outfit::is_worn_item_visible( std::list<item>::const_iterator worn_item,
                                   const body_part_set &worn_item_body_parts ) const
{
    return std::any_of( worn_item_body_parts.begin(), worn_item_body_parts.end(),
    [this, &worn_item]( const bodypart_str_id & bp ) {
        // no need to check items that are worn under worn_item in the armor sort order
        for( auto i = std::next( worn_item ), end = worn.end(); i != end; ++i ) {
            if( ccb::domains::items::covers( *(i),  bp ) && !ccb::domains::items::has_layer( *(i),  { layer_level::BELTED, layer_level::WAIST } ) &&
                ccb::domains::items::get_coverage( *(i),  bp ) >= ccb::domains::items::get_coverage( *(worn_item),  bp ) ) {
                return false;
            }
        }
        return true;
    } );
}

item outfit::item_worn_with_flag( const flag_id &f, const bodypart_id &bp ) const
{
    item it_with_flag;
    for( const item &it : worn ) {
        if( it.has_flag( f ) && ( bp == bodypart_str_id::NULL_ID() || ccb::domains::items::covers( it,  bp ) ) ) {
            it_with_flag = it;
            break;
        }
    }
    return it_with_flag;
}

item outfit::item_worn_with_flag( const flag_id &f ) const
{
    item it_with_flag;
    for( const item &it : worn ) {
        if( it.has_flag( f ) ) {
            it_with_flag = it;
            break;
        }
    }
    return it_with_flag;
}

item *outfit::item_worn_with_id( const itype_id &i )
{
    item *it_with_id = nullptr;
    for( item &it : worn ) {
        if( it.typeId() == i ) {
            it_with_id = &it;
            break;
        }
    }
    return it_with_id;
}

std::list<item_location> outfit::get_visible_worn_items( const Character &guy )
{
    std::list<item_location> result;
    for( auto i = worn.begin(), end = worn.end(); i != end; ++i ) {
        if( ccb::domains::character::is_worn_item_visible( guy,  i ) ) {
            item_location loc_here( const_cast<Character &>( guy ), &*i );
            result.emplace_back( loc_here );
        }
    }
    return result;
}

bool outfit::wearing_something_on( const bodypart_id &bp ) const
{
    for( const item &i : worn ) {
        if( ccb::domains::items::covers( i,  bp ) && !i.has_flag( flag_INTEGRATED ) ) {
            return true;
        }
    }
    return false;
}

bool outfit::wearing_fitting_on( const bodypart_id &bp ) const
{
    for( const item &i : worn ) {
        if( ccb::domains::items::covers( i,  bp ) && !i.has_flag( flag_INTEGRATED ) && !i.has_flag( flag_OVERSIZE ) &&
            !i.has_flag( flag_UNRESTRICTED ) ) {
            return true;
        }
    }
    return false;
}

bool outfit::is_barefoot() const
{
    for( const item &i : worn ) {
        if( ( ccb::domains::items::covers( i,  sub_body_part_foot_sole_l ) && !i.has_flag( flag_INTEGRATED ) ) ||
            ( ccb::domains::items::covers( i,  sub_body_part_foot_sole_r ) && !i.has_flag( flag_INTEGRATED ) ) ) {
            return false;
        }
    }
    return true;
}

int outfit::swim_modifier( const int swim_skill ) const
{
    int ret = 0;
    if( swim_skill < 10 ) {
        for( const item &i : worn ) {
            ret += i.volume() * ( 10 - swim_skill ) / 125_ml;
        }
    }
    return ret;
}

bool outfit::check_item_encumbrance_flag( bool update_required )
{
    for( item &i : worn ) {
        if( !update_required && i.encumbrance_update_ ) {
            update_required = true;
        }
        i.encumbrance_update_ = false;
    }
    return update_required;
}

static bool check_natural_attack_restricted_on_worn( const item &i )
{
    return !i.has_flag( flag_ALLOWS_NATURAL_ATTACKS ) &&
           !i.has_flag( flag_SEMITANGIBLE ) &&
           !i.has_flag( flag_PERSONAL ) && !i.has_flag( flag_AURA );
}

bool outfit::natural_attack_restricted_on( const bodypart_id &bp ) const
{
    for( const item &i : worn ) {
        if( ccb::domains::items::covers( i,  bp ) && check_natural_attack_restricted_on_worn( i ) ) {
            return true;
        }
    }
    return false;
}

bool outfit::natural_attack_restricted_on( const sub_bodypart_id &bp ) const
{
    for( const item &i : worn ) {
        if( ccb::domains::items::covers( i,  bp ) && check_natural_attack_restricted_on_worn( i ) ) {
            return true;
        }
    }
    return false;
}

std::list<item> outfit::remove_worn_items_with( const std::function<bool( item & )> &filter,
        Character &guy )
{
    std::list<item> result;
    for( auto iter = worn.begin(); iter != worn.end(); ) {
        if( filter( *iter ) ) {
            if( ccb::domains::items::can_unload( *(iter) ) ) {
                ccb::domains::items::spill_contents( *(iter),  guy );
            }
            ccb::domains::items::on_takeoff( *(iter),  guy );
            result.splice( result.begin(), worn, iter++ );
        } else {
            ++iter;
        }
    }
    return result;
}


units::mass outfit::weight() const
{
    return std::accumulate( worn.begin(), worn.end(), 0_gram,
    []( units::mass sum, const item & itm ) {
        return sum + itm.weight();
    } );
}

units::mass outfit::weight_carried_with_tweaks( const std::map<const item *, int> &without ) const
{
    units::mass ret = 0_gram;
    for( const item &i : worn ) {
        if( without.empty() ) {
            ret += i.weight();
        } else if( !without.count( &i ) ) {
            for( const item *j : ccb::domains::items::all_items_ptr( i,  pocket_type::CONTAINER ) ) {
                if( j->count_by_charges() ) {
                    ret -= get_selected_stack_weight( j, without );
                } else if( without.count( j ) ) {
                    ret -= j->weight();
                }
            }
            ret += i.weight();
        }
    }
    return ret;
}

ret_val<void> outfit::power_armor_conflicts( const item &clothing ) const
{
    if( ccb::domains::items::is_power_armor( clothing ) ) {
        for( const item &elem : worn ) {
            // Allow power armor with compatible parts and integrated (Subdermal CBM and mutant skin armor)
            if( ccb::domains::items::get_covered_body_parts( elem ).make_intersection( ccb::domains::items::get_covered_body_parts( clothing ) ).any() &&
                !elem.has_flag( flag_POWERARMOR_COMPATIBLE ) && !elem.has_flag( flag_INTEGRATED ) &&
                !elem.has_flag( flag_AURA ) ) {
                return ret_val<void>::make_failure( _( "Can't wear power armor over other gear!" ) );
            }
        }
        if( !ccb::domains::items::covers( clothing,  body_part_torso ) ) {
            bool power_armor = false;
            for( const item &elem : worn ) {
                if( ccb::domains::items::is_power_armor( elem ) ) {
                    power_armor = true;
                    break;
                }
            }
            if( !power_armor ) {
                return ret_val<void>::make_failure(
                           _( "You can only wear power armor components with power armor!" ) );
            }
        }

        for( const item &i : worn ) {
            if( ccb::domains::items::is_power_armor( i ) && i.typeId() == clothing.typeId() ) {
                return ret_val<void>::make_failure( _( "Can't wear more than one %s!" ), clothing.tname() );
            }
        }
    } else {
        // You can only wear headgear or non-covering items with power armor, except other power armor components.
        // You can't wear headgear if power armor helmet is already sitting on your head.
        bool has_helmet = false;
        if( !ccb::domains::items::get_covered_body_parts( clothing ).none() && !clothing.has_flag( flag_POWERARMOR_COMPATIBLE ) &&
            !clothing.has_flag( flag_AURA ) &&
            ( is_wearing_power_armor( &has_helmet ) &&
              ( has_helmet || !( ccb::domains::items::covers( clothing,  body_part_head ) || ccb::domains::items::covers( clothing,  body_part_mouth ) ||
                                 ccb::domains::items::covers( clothing,  body_part_eyes ) ) ) ) ) {
            return ret_val<void>::make_failure( _( "Can't wear %s with power armor!" ), clothing.tname() );
        }
    }
    return ret_val<void>::make_success();
}

bool outfit::is_wearing_power_armor( bool *has_helmet ) const
{
    bool result = false;
    for( const item &elem : worn ) {
        if( !ccb::domains::items::is_power_armor( elem ) ) {
            continue;
        }
        if( has_helmet == nullptr ) {
            // found power armor, helmet not requested, cancel loop
            return true;
        }
        // found power armor, continue search for helmet
        result = true;
        if( ccb::domains::items::covers( elem,  body_part_head ) ) {
            *has_helmet = true;
            return true;
        }
    }
    return result;
}

bool outfit::is_wearing_active_power_armor() const
{
    for( const item &w : worn ) {
        if( ccb::domains::items::is_power_armor( w ) && w.active ) {
            return true;
        }
    }
    return false;
}

bool outfit::is_wearing_active_optcloak() const
{
    for( const item &w : worn ) {
        if( w.active && w.has_flag( flag_ACTIVE_CLOAKING ) ) {
            return true;
        }
    }
    return false;
}

ret_val<void> outfit::only_one_conflicts( const item &clothing ) const
{
    const bool this_restricts_only_one = clothing.has_flag( json_flag_ONE_PER_LAYER );

    std::map<side, bool> sidedness;
    sidedness[side::BOTH] = false;
    sidedness[side::LEFT] = false;
    sidedness[side::RIGHT] = false;

    const auto sidedness_conflicts = [&sidedness]( side s ) -> bool {
        const bool ret = sidedness[s];
        sidedness[s] = true;
        if( sidedness[side::LEFT] && sidedness[side::RIGHT] )
        {
            sidedness[side::BOTH] = true;
            return true;
        }
        return ret;
    };

    const auto test_conflicts = [&]( const item & i ) -> ret_val<void> {
        if( ccb::domains::items::max_worn( i ) == 1 && i.typeId() == clothing.typeId() )
        {
            return ret_val<void>::make_failure( _( "Can't wear more than one %s!" ), clothing.tname() );
        }

        if( this_restricts_only_one || i.has_flag( json_flag_ONE_PER_LAYER ) )
        {
            std::optional<side> overlaps = ccb::domains::items::covers_overlaps( clothing,  i );
            if( overlaps && sidedness_conflicts( *overlaps ) ) {
                return ret_val<void>::make_failure( _( "%1$s conflicts with %2$s!" ), clothing.tname(), i.tname() );
            }
        }

        return ret_val<void>::make_success();
    };

    for( const item &i : worn ) {
        ret_val<void> result = test_conflicts( i );
        if( !result.success() ) {
            return result;
        }

        if( ccb::domains::items::is_ablative( i ) ) {
            // if item has ablative armor we should check those too.
            for( const item *ablative_armor : ccb::domains::items::all_ablative_armor( i ) ) {
                result = test_conflicts( *ablative_armor );
                if( !result.success() ) {
                    return result;
                }
            }
        }
    }
    return ret_val<void>::make_success();
}

static ret_val<void> rigid_test( const item &clothing, const item &i,
                                 const std::unordered_set<sub_bodypart_id> &to_test )
{
    // check each sublimb individually
    for( const sub_bodypart_id &sbp : to_test ) {
        // skip if the item doesn't currently cover the bp
        if( !ccb::domains::items::covers( i,  sbp ) ) {
            continue;
        }

        // skip if either item cares only about its layer and they don't match up
        if( ( ccb::domains::items::is_bp_rigid_selective( i,  sbp ) || ccb::domains::items::is_bp_rigid_selective( clothing,  sbp ) ) &&
            !ccb::domains::items::has_layer( i,  ccb::domains::items::get_layer( clothing,  sbp ), sbp ) ) {
            continue;
        }

        // allow wearing splints on integrated armor such as protective bark
        if( i.has_flag( flag_INTEGRATED ) && clothing.has_flag( flag_SPLINT ) ) {
            continue;
        }

        if( ccb::domains::items::is_bp_rigid( i,  sbp ) ) {
            return ret_val<void>::make_failure( _( "Can't wear more than one rigid item on %s!" ), sbp->name );
        }
    }

    return ret_val<void>::make_success();
}

ret_val<void> outfit::check_rigid_conflicts( const item &clothing, side s ) const
{

    std::unordered_set<sub_bodypart_id> to_test;

    // if not overridden get the actual side of the item
    if( s == side::num_sides ) {
        s = ccb::domains::items::get_side( clothing );
    }

    // if the clothing is sided and not on the side we want to test
    // create a copy that is swapped in side to test on
    if( ccb::domains::items::is_sided( clothing ) && ccb::domains::items::get_side( clothing ) != s ) {
        item swapped_item( clothing );
        ccb::domains::items::set_side( swapped_item,  s );
        // figure out which sublimbs need to be tested
        for( const sub_bodypart_id &sbp : ccb::domains::items::get_covered_sub_body_parts( swapped_item ) ) {
            if( ccb::domains::items::is_bp_rigid( swapped_item,  sbp ) ) {
                to_test.emplace( sbp );
            }
        }
    } else {
        // figure out which sublimbs need to be tested
        for( const sub_bodypart_id &sbp : ccb::domains::items::get_covered_sub_body_parts( clothing ) ) {
            if( ccb::domains::items::is_bp_rigid( clothing,  sbp ) ) {
                to_test.emplace( sbp );
            }
        }
    }

    // go through all worn and see if already wearing something rigid
    for( const item &i : worn ) {
        ret_val<void> result = rigid_test( clothing, i, to_test );
        if( !result.success() ) {
            return result;
        }
    }

    return ret_val<void>::make_success();
}

ret_val<void> outfit::check_rigid_conflicts( const item &clothing ) const
{
    if( !ccb::domains::items::is_sided( clothing ) ) {
        return check_rigid_conflicts( clothing, side::BOTH );
    }

    ret_val<void> ls = check_rigid_conflicts( clothing, side::LEFT );
    ret_val<void> rs = check_rigid_conflicts( clothing, side::RIGHT );

    if( !ls.success() && !rs.success() ) {
        return ls;
    }

    return ret_val<void>::make_success();
}

void outfit::one_per_layer_sidedness( item &clothing ) const
{
    const bool item_one_per_layer = clothing.has_flag( json_flag_ONE_PER_LAYER );
    if( item_one_per_layer && ccb::domains::items::is_sided( clothing ) && ccb::domains::items::get_side( clothing ) == side::BOTH ) {
        ccb::domains::items::set_side( clothing,  side::LEFT );
    }

    for( const item &worn_item : worn ) {
        const std::optional<side> sidedness_conflict = ccb::domains::items::covers_overlaps( clothing,  worn_item );
        if( sidedness_conflict && ( item_one_per_layer ||
                                    worn_item.has_flag( json_flag_ONE_PER_LAYER ) ) ) {
            // we can assume both isn't an option because it'll be caught in can_wear
            if( *sidedness_conflict == side::LEFT ) {
                ccb::domains::items::set_side( clothing,  side::RIGHT );
            } else {
                ccb::domains::items::set_side( clothing,  side::LEFT );
            }
        }
    }
}

void outfit::check_rigid_sidedness( item &clothing ) const
{
    if( !ccb::domains::items::is_sided( clothing ) ) {
        //nothing to do
        return;
    }
    bool ls = check_rigid_conflicts( clothing, side::LEFT ).success();
    bool rs = check_rigid_conflicts( clothing, side::RIGHT ).success();
    if( ls && rs ) {
        ccb::domains::items::set_side( clothing,  side::BOTH );
    } else if( ls ) {
        ccb::domains::items::set_side( clothing,  side::LEFT );
    } else {
        // this is a fallback option if it must be something
        ccb::domains::items::set_side( clothing,  side::RIGHT );
    }
}

int outfit::amount_worn( const itype_id &clothing ) const
{
    int amount = 0;
    for( const item &elem : worn ) {
        if( elem.typeId() == clothing ) {
            ++amount;
        }
    }
    return amount;
}

bool outfit::takeoff( item_location loc, std::list<item> *res, Character &guy )
{
    item &it = *loc;
    const auto ret = guy.can_takeoff( it, res );
    if( !ret.success() ) {
        ccb::sim::messages::push( guy.world(),  m_info, "%s", ret.c_str() );
        return false;
    }
    auto iter = std::find_if( worn.begin(), worn.end(), [&it]( const item & wit ) {
        return &it == &wit;
    } );

    ccb::domains::items::on_takeoff( it,  guy );
    cata::event e = cata::event::make<event_type::character_takeoff_item>( guy.getID(),
        it.typeId() );
    if( guy.world() != nullptr && guy.world()->events() != nullptr ) {
        guy.world()->events()->send_with_talker( &guy, &loc, e );
    }
    // Catching eoc of character_takeoff_item event may cause item to be invalid.
    // If so, skip worn.erase and guy.i_add or res->push_back.
    bool is_item_vaild = static_cast<bool>( loc );
    if( !is_item_vaild ) {
        return true;
    }
    item takeoff_copy( it );
    worn.erase( iter );
    if( res == nullptr ) {
        guy.i_add( takeoff_copy, true, &it, &it, true, !guy.has_weapon() );
    } else {
        res->push_back( takeoff_copy );
    }
    return true;
}

void outfit::damage_mitigate( const bodypart_id &bp, damage_unit &dam ) const
{
    for( const item &cloth : worn ) {
        if( ccb::domains::items::get_coverage( cloth,  bp ) == 100 && ccb::domains::items::covers( cloth,  bp ) ) {
            ccb::domains::items::mitigate_damage( cloth,  dam );
        }
    }
}

bool outfit::empty() const
{
    return worn.empty();
}
