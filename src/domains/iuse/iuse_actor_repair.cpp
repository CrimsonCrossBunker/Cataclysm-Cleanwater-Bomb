#include "domains/iuse/iuse_actor.h"

#include <cstdint>

#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <stdexcept>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/character/character_id.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/north_america.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_incorporeal( "incorporeal" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );

using namespace ccb::internal::iuse_split;

void repair_item_actor::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "materials", materials );

    optional( obj, false, "skill", used_skill );

    mandatory( obj, false, "cost_scaling", cost_scaling );

    optional( obj, false, "tool_quality", tool_quality, 0 );
    optional( obj, false, "move_cost", move_cost, 500 );
    optional( obj, false, "trains_skill_to", trains_skill_to, 5 );
    // gross
    trains_skill_to -= 1;
}

void repair_item_actor::finalize( const itype_id &my_item_type )
{
    if( !used_skill.is_empty() && !used_skill.is_valid() ) {
        debugmsg( "Item %s repair_item actor has invalid skill '%s'", my_item_type.c_str(),
                  used_skill.c_str() );
    }
}

bool repair_item_actor::can_use_tool( const Character &p, const item &tool, bool print_msg ) const
{
    if( p.has_effect( effect_incorporeal ) ) {
        if( print_msg ) {
            p.add_msg_player_or_npc( m_bad, _( "You can't do that while incorporeal." ),
                                     _( "<npcname> can't do that while incorporeal." ) );
        }
        return false;
    }
    if( p.cant_do_underwater( print_msg ) ) {
        return false;
    }
    if( p.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) ) {
        if( print_msg ) {
            p.add_msg_player_or_npc( m_bad, _( "You don't have proper hands to do that." ),
                                     _( "<npcname> doesn't have proper hands to do that." ) );
        }
        return false;

    }

    if( ccb::domains::character::cant_do_mounted( p,  print_msg ) ) {
        return false;
    }
    if( p.fine_detail_vision_mod() > 4 ) {
        if( print_msg ) {
            p.add_msg_if_player( m_info, _( "You can't see to do that!" ) );
        }
        return false;
    }
    if( !ccb::domains::items::ammo_sufficient( tool,  &p ) ) {
        if( print_msg ) {
            p.add_msg_if_player( m_info, _( "Your tool does not have enough charges to do that." ) );
        }
        return false;
    }

    return true;
}

std::optional<int> repair_item_actor::use( Character *p, item &it,
        map *here, const tripoint_bub_ms &pos ) const
{
    if( !can_use_tool( *p, it, true ) ) {
        return std::nullopt;
    }

    if( it.has_flag( flag_PSEUDO ) ) {
        return query_mounted_repair( *p, it, pos, type ) ? std::optional<int>( 0 ) : std::nullopt;
    }
    return start_owned_repair( *p, form_loc( *p, here, pos, it ), type ) ?
           std::optional<int>( 0 ) : std::nullopt;
}

std::unique_ptr<iuse_actor> repair_item_actor::clone() const
{
    return std::make_unique<repair_item_actor>( *this );
}

std::set<itype_id> repair_item_actor::get_valid_repair_materials( const item &fix ) const
{
    std::set<itype_id> valid_entries;
    for( const auto &mat : materials ) {
        if( ccb::domains::items::can_repair_with( fix,  mat ) ) {
            const std::set<itype_id> &components = mat.obj().repaired_with();
            // Certain (different!) materials are repaired with the same components (steel, iron, hard steel use scrap metal).
            // The set deduplicates the components so a repeated id is added only once.
            valid_entries.insert( components.begin(), components.end() );
        }
    }
    return valid_entries;
}

bool repair_item_actor::handle_components( Character &pl, const item &fix,
        bool print_msg, bool just_check, bool check_consumed_available,
        const comp_selection<item_comp> *material ) const
{
    // Entries valid for repaired items
    std::set<itype_id> valid_entries = get_valid_repair_materials( fix );

    if( valid_entries.empty() ) {
        if( print_msg ) {
            pl.add_msg_if_player( m_info, _( "Your %s is not made of any of:" ),
                                  fix.tname() );
            for( const auto &mat_name : materials ) {
                const material_type &mat = mat_name.obj();
                pl.add_msg_if_player( m_info, _( "%s (repaired using %s)" ), mat.name(),
                                      mat.repair_display_name() );
            }
        }

        return false;
    }

    // A target-only check never needs component counts or a crafting inventory.
    if( just_check && !check_consumed_available ) {
        return true;
    }

    const temp_crafting_inventory &crafting_inv = pl.crafting_inventory();

    // Repairing or modifying items requires at least 1 repair item,
    //  otherwise number is related to size of item
    // Round up if checking, but roll if actually consuming
    // TODO: should 250_ml be part of the cost_scaling?
    const int items_needed = std::max<int>( 1, just_check ?
                                            std::ceil( ccb::domains::items::base_volume( fix ) * cost_scaling / 250_ml ) :
                                            roll_remainder( pl.world(),  ccb::domains::items::base_volume( fix ) * cost_scaling / 250_ml ) );

    std::function<bool( const item & )> filter;
    if( fix.is_filthy() ) {
        filter = []( const item & component ) {
            return ccb::domains::items::allow_crafting_component( component );
        };
    } else {
        filter = is_crafting_component;
    }

    // Go through all discovered repair items and see if we have any of them available
    std::vector<item_comp> comps;
    for( const itype_id &component_id : valid_entries ) {
        if( item::count_by_charges( component_id ) ) {
            if( crafting_inv.has_charges( component_id, items_needed ) ) {
                comps.emplace_back( component_id, items_needed );
            }
        } else if( crafting_inv.has_amount( component_id, items_needed, false, filter ) ) {
            comps.emplace_back( component_id, items_needed );
        }
    }

    if( check_consumed_available && comps.empty() ) {
        if( print_msg ) {
            for( const itype_id &mat_comp : valid_entries ) {
                pl.add_msg_if_player( m_info,
                                      //~Note the quotation marks around the item name here. In English, a lot of people were confused that "Clean foo" might be a different item than "foo". It is recommended your translation also uses quotation marks or other punctuation to specify.
                                      _( "You don't have enough clean \"%1$s\" to do that.  Have: %2$d, need: %3$d" ),
                                      item::nname( mat_comp, 2 ),
                                      item::find_type( mat_comp )->count_by_charges() ?
                                      crafting_inv.charges_of( mat_comp, items_needed ) :
                                      crafting_inv.amount_of( mat_comp, false ),
                                      items_needed );
            }
        }

        return false;
    }

    if( material ) {
        if( ( material->use_from != usage_from::map && material->use_from != usage_from::player &&
              material->use_from != usage_from::both ) ||
        std::none_of( comps.begin(), comps.end(), [&]( const item_comp & candidate ) {
        return candidate.type == material->comp.type;
    } ) ) {
            return false;
        }
        comp_selection<item_comp> selected = *material;
        // The player chooses material and source, never the quantity consumed.
        selected.comp.count = items_needed;
        if( !ccb::domains::character::preview_crafting_components( pl,  { selected }, 1, filter ) ) {
            return false;
        }
        if( !just_check ) {
            pl.consume_items( selected, 1, filter );
        }
        return true;
    }

    if( !just_check ) {
        if( comps.empty() ) {
            // This shouldn't happen - the check in can_repair_target should prevent it
            // But report it, just in case
            debugmsg( "Attempted repair with no components" );
        }

        pl.consume_items( comps, 1, filter );
    }

    return true;
}

// Find the difficulty of the recipe for the item type.
// Base difficulty is the repair difficulty of the hardest thing to repair it is made of.
// if the training variable is true, then we're just repairing the easiest part of the thing.
// so instead take the easiest thing to repair it is made of.
static std::pair<int, bool> find_repair_difficulty( const itype &it )
{
    int difficulty = -1;
    bool difficulty_defined = false;

    if( !it.materials.empty() ) {
        for( const auto &mats : it.materials ) {
            if( difficulty < mats.first->repair_difficulty() ) {
                difficulty = mats.first->repair_difficulty();
                difficulty_defined = true;
            }
        }
    }

    return { difficulty, difficulty_defined };
}

// Returns the level of the most difficult material to repair in the item
// Or if it has a repairs_like, the lowest level recipe that results in that.
// If none exist the difficulty is 10
int repair_item_actor::repair_recipe_difficulty( const item &fix ) const
{
    std::pair<int, bool> ret;
    ret = find_repair_difficulty( *fix.type );
    int diff = ret.first;
    bool defined = ret.second;

    // See if there's a repairs_like that has a defined difficulty
    if( !defined && !fix.type->repairs_like.is_empty() ) {
        ret = find_repair_difficulty( fix.type->repairs_like.obj() );
        if( ret.second ) {
            diff = ret.first;
            defined = true;
        }
    }

    // If we still don't find a difficulty, difficulty is 10
    if( !defined ) {
        diff = 10;
    }

    return diff;
}

bool repair_item_actor::can_repair_target( Character &pl, const item &fix, bool print_msg,
        bool check_consumed_available ) const
{
    // In some rare cases (indices getting scrambled after inventory overflow)
    //  our `fix` can be a different item.
    if( fix.is_null() ) {
        if( print_msg ) {
            pl.add_msg_if_player( m_info, _( "You don't have that item!" ) );
        }
        return false;
    }
    if( ccb::domains::items::is_firearm( fix ) ) {
        if( print_msg ) {
            pl.add_msg_if_player( m_info, _( "That requires gunsmithing tools." ) );
        }
        return false;
    }
    if( fix.count_by_charges() || fix.has_flag( flag_NO_REPAIR ) ) {
        if( print_msg ) {
            pl.add_msg_if_player( m_info, _( "You cannot repair this type of item." ) );
        }
        return false;
    }

    if( any_of( materials.begin(), materials.end(), [&fix]( const material_id & mat ) {
    return mat.obj().repaired_with().count( fix.typeId() ) > 0;
    } ) ) {
        if( print_msg ) {
            pl.add_msg_if_player( m_info, _( "This can be used to repair other items, not itself." ) );
        }
        return false;
    }

    if( !handle_components( pl, fix, print_msg, true, check_consumed_available ) ) {
        return false;
    }

    const bool can_be_refitted = fix.has_flag( flag_VARSIZE );
    if( can_be_refitted && !fix.has_flag( flag_FIT ) ) {
        return true;
    }

    const bool resizing_matters = ccb::domains::items::get_sizing( fix,  pl ) != item::sizing::ignore;
    const bool small = pl.get_size() == creature_size::tiny;
    const bool can_resize = small != fix.has_flag( flag_UNDERSIZE );
    if( can_be_refitted && resizing_matters && can_resize ) {
        return true;
    }

    if( fix.damage() > fix.degradation() ) {
        return true;
    }

    if( print_msg ) {
        pl.add_msg_if_player( m_info, _( "You can't improve your %s any more this way." ), fix.tname() );
    }
    return false;
}

std::pair<float, float> repair_item_actor::repair_chance(
    const Character &pl, const item &fix, repair_item_actor::repair_type action_type ) const
{
    /** @EFFECT_TAILOR randomly improves clothing repair efforts */
    /** @EFFECT_MECHANICS randomly improves metal repair efforts */
    const float skill = pl.get_skill_level( used_skill );
    const int material_difficulty = repair_recipe_difficulty( fix );
    int action_difficulty = 0;
    switch( action_type ) {
        case RT_NOTHING: /* fallthrough */
        case RT_DOWNSIZING: /* fallthrough */
        case RT_UPSIZING:
            break;
        case RT_REPAIR:
            action_difficulty = fix.damage_level();
            break;
        case RT_REFIT:
            // Let's make refitting as hard as recovering an almost-wrecked item
            action_difficulty = fix.max_damage() / itype::damage_scale;
            break;
        case RT_PRACTICE:
            // Skill gain scales with recipe difficulty, so practice difficulty should too
            action_difficulty = material_difficulty;
            break;
        default:
            // 5 is obsoleted reinforcing, remove after 0.H
            action_difficulty = 1000000; // ensure failure
            break;
    }

    const int difficulty = material_difficulty + action_difficulty;
    // Sample numbers - cotton and wool have diff 1, plastic diff 3 and kevlar diff 4:
    // This assumes that training is false, and under almost all circumstances that should be the case
    // Item     | Damage | Skill | Dex | Success | Failure
    // Hoodie   |   1    |   0   |  8  |  4.0%   |  1.4%
    // Hoodie   | Refit  |   0   |  8  |  2.0%   |  2.4%
    // Hoodie   | Refit  |   2   |  8  |  6.0%   |  0.4%
    // Hoodie   | Refit  |   2   |  12 |  6.0%   |  0.0%
    // Hoodie   | Refit  |   4   |  8  |  10.0%  |  0.0%
    // Socks    |   3    |   0   |  8  |  2.0%   |  2.4%
    // Boots    |   1    |   0   |  8  |  0.0%   |  3.4%
    // Raincoat | Refit  |   2   |  8  |  2.0%   |  2.4%
    // Raincoat | Refit  |   2   |  12 |  2.0%   |  1.6%
    // Ski mask | Refit  |   2   |  8  |  4.0%   |  1.4%
    // Raincoat | Refit  |   2   |  8  |  4.0%   |  1.4%
    // Turnout  | Refit  |   2   |  8  |  0.0%   |  4.4%
    // Turnout  | Refit  |   4   |  8  |  2.0%   |  2.4%

    float success_chance = ( 10 + 2 * skill - 2 * difficulty + tool_quality / 5.0f ) / 100.0f;
    /** @EFFECT_DEX reduces the chances of damaging an item when repairing */
    float damage_chance = ( difficulty - skill - ( tool_quality + pl.get_dex() ) / 5.0f ) / 100.0f;

    damage_chance = std::max( 0.0f, std::min( 1.0f, damage_chance ) );
    success_chance = std::max( 0.0f, std::min( 1.0f - damage_chance, success_chance ) );

    return std::make_pair( success_chance, damage_chance );
}

repair_item_actor::repair_type repair_item_actor::default_action( const Character &who,
        const item &fix,
        int current_skill_level ) const
{
    if( fix.damage() > fix.degradation() ) {
        return RT_REPAIR;
    }

    const bool can_be_refitted = fix.has_flag( flag_VARSIZE );
    const bool doesnt_fit = !fix.has_flag( flag_FIT );
    if( doesnt_fit && can_be_refitted ) {
        return RT_REFIT;
    }

    const bool smol = who.get_size() == creature_size::tiny;

    const bool is_undersized = fix.has_flag( flag_UNDERSIZE );
    const bool is_oversized = fix.has_flag( flag_OVERSIZE );
    const bool resizing_matters = ccb::domains::items::get_sizing( fix,  who ) != item::sizing::ignore;

    const bool too_big_while_smol = smol && !is_undersized && !is_oversized;
    if( too_big_while_smol && can_be_refitted && resizing_matters ) {
        return RT_DOWNSIZING;
    }

    const bool too_small_while_big = !smol && is_undersized && !is_oversized;
    if( too_small_while_big && can_be_refitted && resizing_matters ) {
        return RT_UPSIZING;
    }

    if( current_skill_level <= trains_skill_to ) {
        return RT_PRACTICE;
    }

    return RT_NOTHING;
}

static bool damage_item( Character &pl, item_location &fix )
{
    if( pl.world() == nullptr || pl.world()->active_map_context() == nullptr ) {
        throw std::logic_error( "repair_item_actor::attempt_repair requires WorldRuntime map context" );
    }
    map &here = pl.world()->current_map();

    const std::string startdurability = ccb::domains::items::durability_indicator( *(fix),  true );
    const bool destroyed = ccb::domains::items::inc_damage( *(fix) );
    const std::string resultdurability = ccb::domains::items::durability_indicator( *(fix),  true );
    pl.add_msg_if_player( m_bad, _( "You damage your %s!  ( %s-> %s)" ), fix->tname( 1, false ),
                          startdurability, resultdurability );
    if( destroyed ) {
        pl.add_msg_if_player( m_bad, _( "You destroy it!" ) );
        if( fix.where() == item_location::type::character ) {
            ccb::domains::character::i_rem_keep_contents( pl,  fix.get_item() );
        } else {
            for( const item *it : fix->all_items_top() ) {
                if( it->has_flag( flag_NO_DROP ) ) {
                    continue;
                }
                put_into_vehicle_or_drop( pl, item_drop_reason::tumbling, { *it }, &here, fix.pos_bub( here ) );
            }
            fix.remove_item();
        }

        pl.calc_encumbrance();
        ccb::domains::character::calc_discomfort( pl );

        return true;
    }

    return false;
}

repair_item_actor::attempt_hint repair_item_actor::repair( Character &pl, item &tool,
        item_location &fix, bool refit_only, const comp_selection<item_comp> *material ) const
{
    if( !can_use_tool( pl, tool, true ) ) {
        return AS_CANT_USE_TOOL;
    }
    if( !fix || !can_repair_target( pl, *fix, true, true ) ||
        ( material && !handle_components( pl, *fix, false, true, true, material ) ) ) {
        return AS_CANT;
    }

    const int current_skill_level = pl.get_skill_level( used_skill );
    repair_item_actor::repair_type action;
    if( refit_only ) {
        if( fix->has_flag( flag_FIT ) ) {
            pl.add_msg_if_player( m_warning, _( "The %s already fits!" ), fix->tname() );
            return AS_CANT;
        } else if( !fix->has_flag( flag_VARSIZE ) ) {
            pl.add_msg_if_player( m_bad, _( "This %s cannot be refitted!" ), fix->tname() );
            return AS_CANT;
        } else {
            action = RT_REFIT;
        }
    } else {
        action = default_action( pl, *fix, current_skill_level );
    }
    const auto chance = repair_chance( pl, *fix, action );
    int practice_amount = repair_recipe_difficulty( *fix ) / 2 + 1;
    float roll_value = rng_float( pl.world(),  0.0, 1.0 );
    enum roll_result {
        SUCCESS,
        FAILURE,
        NEUTRAL
    } roll;

    if( roll_value > 1.0f - chance.second ) {
        roll = FAILURE;
    } else if( roll_value < chance.first ) {
        roll = SUCCESS;
    } else {
        roll = NEUTRAL;
    }

    if( action == RT_NOTHING ) {
        pl.add_msg_if_player( m_bad, _( "You won't learn anything more by doing that." ) );
        return AS_CANT;
    }

    // If not for this if, it would spam a lot
    if( current_skill_level > trains_skill_to ) {
        practice_amount = 0;
    }
    const character_action_guard lifetime( pl );
    pl.practice( used_skill, practice_amount, trains_skill_to );
    if( !lifetime || !fix ) {
        return AS_CANT;
    }

    if( roll == FAILURE ) {
        if( chance.first <= 0.0f ) {
            pl.add_msg_if_player( m_bad,
                                  _( "It seems working on your %s is just beyond your current level of expertise." ),
                                  fix->tname() );
        }
        return damage_item( pl, fix ) ? AS_DESTROYED : AS_FAILURE;
    }

    if( action == RT_PRACTICE ) {
        return AS_RETRY;
    }

    if( roll == SUCCESS && ( action == RT_REPAIR || action == RT_REFIT ||
                             action == RT_DOWNSIZING || action == RT_UPSIZING ) ) {
        if( !handle_components( pl, *fix, false, false, true, material ) || !lifetime || !fix ) {
            return AS_CANT;
        }
    }

    if( action == RT_REPAIR ) {
        if( roll == SUCCESS ) {
            const std::string startdurability = ccb::domains::items::durability_indicator( *(fix),  true );

            ccb::domains::items::mod_damage( *(fix),  -itype::damage_scale );

            const std::string resultdurability = ccb::domains::items::durability_indicator( *(fix),  true );
            if( ccb::domains::items::repairable_levels( *(fix) ) ) {
                pl.add_msg_if_player( m_good, _( "You repair your %s!  ( %s-> %s)" ),
                                      fix->tname( 1, false ), startdurability, resultdurability );
            } else {
                pl.add_msg_if_player( m_good, _( "You repair your %s completely!  ( %s-> %s)" ),
                                      fix->tname( 1, false ), startdurability, resultdurability );
            }
            return AS_SUCCESS;
        }

        return AS_RETRY;
    }

    if( action == RT_REFIT ) {
        if( roll == SUCCESS ) {
            if( !fix->has_flag( flag_FIT ) ) {
                pl.add_msg_if_player( m_good, _( "You take your %s in, improving the fit." ),
                                      fix->tname() );
                fix->set_flag( flag_FIT );

                pl.calc_encumbrance();
            }
            return AS_SUCCESS;
        }

        return AS_RETRY;
    }

    if( action == RT_DOWNSIZING ) {
        //We don't need to check for smallness or undersize because DOWNSIZING already guarantees that
        if( roll == SUCCESS ) {
            pl.add_msg_if_player( m_good, _( "You resize the %s to accommodate your tiny build." ),
                                  fix->tname().c_str() );
            fix->set_flag( flag_UNDERSIZE );
            pl.calc_encumbrance();
            return AS_SUCCESS;
        }
        return AS_RETRY;
    }

    if( action == RT_UPSIZING ) {
        //We don't need to check for smallness or undersize because UPSIZING already guarantees that
        if( roll == SUCCESS ) {
            pl.add_msg_if_player( m_good, _( "You adjust the %s back to its normal size." ),
                                  fix->tname().c_str() );
            fix->unset_flag( flag_UNDERSIZE );
            pl.calc_encumbrance();
            return AS_SUCCESS;
        }
        return AS_RETRY;
    }

    pl.add_msg_if_player( m_info, _( "You can't improve your %s any more this way." ), fix->tname() );
    return AS_CANT;
}

std::string repair_item_actor::action_description( repair_item_actor::repair_type rt )
{
    static const std::array<std::string, NUM_REPAIR_TYPES> arr = {{
            translate_marker( "Nothing" ),
            translate_marker( "Repairing" ),
            translate_marker( "Refitting" ),
            translate_marker( "Downsizing" ),
            translate_marker( "Upsizing" ),
            "Obsolete",
            translate_marker( "Practicing" )
        }
    };

    return _( arr[rt] );
}

std::string repair_item_actor::get_name() const
{
    return _( "Repair" );
}

std::string repair_item_actor::get_description() const
{
    const std::string mats = enumerate_as_string( materials.begin(), materials.end(),
    []( const material_id & mid ) {
        return mid->name();
    } );
    return string_format( _( "Repair %s" ), mats );
}

