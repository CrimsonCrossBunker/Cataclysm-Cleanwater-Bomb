#include "domains/vehicles/radio_car_control.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_heating.h"

#include "domains/items/item_activation.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/tool_activity_target.h"

#include "domains/systems/clone_ptr.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "activities/hacksaw_activity.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/combat/teleport.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/character/player_control.h"

namespace
{
map &target_map( const Character *who )
{
    if( who != nullptr && who->world() != nullptr && who->world()->active_map_context() != nullptr ) {
        return who->world()->current_map();
    }
    throw std::logic_error( "iuse character has no bound WorldRuntime map context" );
}
} // namespace

static const efftype_id effect_datura( "datura" );
static const efftype_id effect_dermatik( "dermatik" );
static const efftype_id effect_formication( "formication" );
static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_high( "high" );
static const efftype_id effect_meth( "meth" );
static const efftype_id effect_nausea( "nausea" );
static const efftype_id effect_poison( "poison" );
static const efftype_id effect_took_prozac( "took_prozac" );
static const efftype_id effect_took_prozac_bad( "took_prozac_bad" );
static const efftype_id effect_took_prozac_visible( "took_prozac_visible" );
static const efftype_id effect_took_thorazine( "took_thorazine" );
static const efftype_id effect_took_thorazine_bad( "took_thorazine_bad" );
static const efftype_id effect_took_thorazine_visible( "took_thorazine_visible" );
static const efftype_id effect_took_xanax( "took_xanax" );
static const efftype_id effect_took_xanax_visible( "took_xanax_visible" );
static const efftype_id effect_visuals( "visuals" );
static const efftype_id effect_weed_high( "weed_high" );
static const itype_id itype_advanced_ecig( "advanced_ecig" );
static const itype_id itype_apparatus( "apparatus" );
static const itype_id itype_cig( "cig" );
static const itype_id itype_cig_lit( "cig_lit" );
static const itype_id itype_cigar( "cigar" );
static const itype_id itype_cigar_lit( "cigar_lit" );
static const itype_id itype_ecig( "ecig" );
static const itype_id itype_fire( "fire" );
static const itype_id itype_handrolled_cig( "handrolled_cig" );
static const itype_id itype_joint( "joint" );
static const itype_id itype_joint_lit( "joint_lit" );
static const itype_id itype_nicotine_liquid( "nicotine_liquid" );
static const itype_id itype_syringe( "syringe" );
static const itype_id itype_wax( "wax" );
static const morale_type morale_food_bad( "morale_food_bad" );
static const morale_type morale_food_good( "morale_food_good" );
static const trait_id trait_ACIDBLOOD( "ACIDBLOOD" );
static const trait_id trait_ACIDPROOF( "ACIDPROOF" );
static const trait_id trait_CHLOROMORPH( "CHLOROMORPH" );
static const trait_id trait_LIGHTWEIGHT( "LIGHTWEIGHT" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );
static const trait_id trait_THRESH_PLANT( "THRESH_PLANT" );
static const trait_id trait_TOLERANCE( "TOLERANCE" );
static const vitamin_id vitamin_cannabis( "cannabis" );
static const vitamin_id vitamin_nicotine( "nicotine" );


// Checks that the player can smoke
std::optional<std::string> iuse::can_smoke( const Character &you )
{
    auto cigs = ccb::domains::character::cache_get_items_with( you,  flag_LITCIG, []( const item_location & it ) {
        return it->active;
    } );

    if( !cigs.empty() ) {
        return string_format( _( "You're already smoking a %s!" ), cigs[0]->tname() );
    }

    if( !you.has_charges( itype_fire, 1 ) ) {
        return _( "You don't have anything to light it with!" );
    }
    return std::nullopt;
}

static std::optional<int> activate_legacy_marloss( Character *person, item *food,
        const std::string_view handler )
{
    if( person == nullptr || food == nullptr ) {
        return std::nullopt;
    }
    const int charges = food->type->charges_to_use();
    ccb::sim::scripting::domain_script_port( person->world() ).invoke_item_consumption_handler(
        food->typeId().str(), "ccb", handler, *person, *food );
    return charges;
}

std::optional<int> iuse::marloss( Character *person, item *food, const tripoint_bub_ms & )
{
    const std::string_view handler = food != nullptr && food->typeId() == itype_id( "wine_marloss" ) ?
                                     "use_wine_marloss" : "use_marloss_berry";
    return activate_legacy_marloss( person, food, handler );
}

std::optional<int> iuse::marloss_seed( Character *person, item *food, const tripoint_bub_ms & )
{
    return activate_legacy_marloss( person, food, "use_marloss_seed" );
}

std::optional<int> iuse::marloss_gel( Character *person, item *food, const tripoint_bub_ms & )
{
    return activate_legacy_marloss( person, food, "use_marloss_gel" );
}

std::optional<int> iuse::mycus( Character *person, item *food, const tripoint_bub_ms & )
{
    return activate_legacy_marloss( person, food, "eat_mycus" );
}

std::optional<int> iuse::sewage( Character *p, item *, const tripoint_bub_ms & )
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    ccb::sim::WorldRuntime *const world = p->world();
    const std::string prompt_msg = _( "Are you sure you want to drink… this?" );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
        world,
        ccb::protocol::ChoiceSpec::confirm( "iuse::sewage", prompt_msg ) );
    if( !ans || ans->cancelled || !ans->confirmed ) {
        return std::nullopt;
    }
    if( world == nullptr || world->events() == nullptr ) {
        throw std::logic_error( "iuse::sewage requires bound WorldRuntime events" );
    }

    world->events()->send<event_type::eats_sewage>();
    p->vomit();
    return 1;
}

std::optional<int> iuse::honeycomb( Character *p, item *, const tripoint_bub_ms & )
{
    target_map( p ).spawn_item( p->pos_bub(), itype_wax, 2 );
    return 1;
}

std::optional<int> iuse::xanax( Character *p, item *it, const tripoint_bub_ms & )
{
    p->add_msg_if_player( _( "You take some %s." ), it->tname() );
    p->add_effect( effect_took_xanax, 90_minutes );
    p->add_effect( effect_took_xanax_visible,
                   ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  70_minutes, 110_minutes ) );
    return 1;
}

/**
 * Entry point for intentional bodily intake of smoke via paper wrapped one
 * time use items: cigars, cigarettes, etc.
 *
 * @param p Player doing the smoking
 * @param it the item to be smoked.
 * @return Charges used in item smoked
 */
std::optional<int> iuse::smoking( Character *p, item *it, const tripoint_bub_ms & )
{
    std::optional<std::string> litcig = can_smoke( *p );
    if( litcig.has_value() ) {
        p->add_msg_if_player( m_info, _( litcig.value_or( "" ) ) );
        return std::nullopt;
    }

    item cig;
    const time_point now = calendar::now( p->world() );
    if( it->typeId() == itype_cig || it->typeId() == itype_handrolled_cig ) {
        cig = item( itype_cig_lit, now );
        cig.item_counter = to_turns<int>( 4_minutes );
    } else if( it->typeId() == itype_cigar ) {
        cig = item( itype_cigar_lit, now );
        cig.item_counter = to_turns<int>( 12_minutes );
    } else if( it->typeId() == itype_joint ) {
        cig = item( itype_joint_lit, now );
        cig.item_counter = to_turns<int>( 4_minutes );
        p->add_effect( effect_weed_high, 5_minutes );
        p->vitamin_mod( vitamin_cannabis, 2 );
    } else {
        p->add_msg_if_player( m_bad,
                              _( "Please let the devs know you should be able to smoke a %s, but the smoking code does not know how." ),
                              it->tname() );
        return std::nullopt;
    }
    // If we're here, we better have a cig to light.
    ccb::domains::character::use_charges_if_avail( *(p),  itype_fire, 1 );
    cig.active = true;
    p->wear_item( cig, false );
    p->add_msg_if_player( m_neutral, _( "You light a %s." ), it->tname() );

    // Parting messages
    if( it->typeId() == itype_joint ) {
        // Would group with the joint, but awkward to mutter before lighting up.
        if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  5 ) ) {
            weed_msg( *p );
        }
    }
    return 1;
}

std::optional<int> iuse::ecig( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "You try to inhale from your %s, but something blocks the flow." ),
                              it->tname() );
        return std::nullopt;
    }

    if( it->typeId() == itype_ecig ) {
        p->add_msg_if_player( m_neutral, _( "You take a puff from your electronic cigarette." ) );
    } else if( it->typeId() == itype_advanced_ecig ) {
        if( p->has_charges( itype_nicotine_liquid, 1 ) ) {
            p->add_msg_if_player( m_neutral,
                                  _( "You inhale some vapor from your advanced electronic cigarette." ) );
            p->use_charges( itype_nicotine_liquid, 1 );
            item dummy_ecig = item( itype_ecig, calendar::now( p->world() ) );
            ccb::domains::character::consume_effects( *(p),  dummy_ecig );
        } else {
            p->add_msg_if_player( m_info, _( "You don't have any nicotine liquid!" ) );
            return std::nullopt;
        }
    }

    p->vitamin_mod( vitamin_nicotine, 2 );
    return 1;
}

std::optional<int> iuse::coke( Character *p, item *, const tripoint_bub_ms & )
{
    p->add_msg_if_player( _( "You snort a bump of coke." ) );
    /** @EFFECT_STR reduces duration of coke */
    time_duration duration = 20_minutes - 1_seconds * p->get_str() + ccb::sim::random::range( (
                                 p != nullptr ? p->world() : nullptr ),  0_minutes, 1_minutes );
    if( p->has_trait( trait_TOLERANCE ) ) {
        duration -= 1_minutes; // Symmetry would cause problems :-/
    }
    if( p->has_trait( trait_LIGHTWEIGHT ) ) {
        duration += 2_minutes;
    }
    p->mod_hunger( -8 );
    p->add_effect( effect_high, duration );
    return 1;
}

std::optional<int> iuse::meth( Character *p, item *, const tripoint_bub_ms & )
{
    /** @EFFECT_STR reduces duration of meth */
    time_duration duration = 1_minutes * ( 60 - p->get_str() );
    if( p->has_amount( itype_apparatus, 1 ) && ccb::domains::character::use_charges_if_avail( *(p),  itype_fire, 1 ) ) {
        p->add_msg_if_player( m_neutral, _( "You smoke your meth." ) );
        p->add_msg_if_player( m_good, _( "The world seems to sharpen." ) );
        p->mod_sleepiness( -375 );
        if( p->has_trait( trait_TOLERANCE ) ) {
            duration *= 1.2;
        } else {
            duration *= ( p->has_trait( trait_LIGHTWEIGHT ) ? 1.8 : 1.5 );
        }
        map &here = target_map( p );
        // breathe out some smoke
        for( int i = 0; i < 3; i++ ) {
            point_rel_ms offset( ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  -2, 2 ),
                                 ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  -2, 2 ) );
            here.add_field( p->pos_bub() + offset, field_type_id( "fd_methsmoke" ), 2 );
        }
    } else {
        p->add_msg_if_player( _( "You snort some crystal meth." ) );
        p->mod_sleepiness( -300 );
    }
    if( !p->has_effect( effect_meth ) ) {
        duration += 1_hours;
    }
    if( duration > 0_turns ) {
        // meth actually inhibits hunger, weaker characters benefit more
        /** @EFFECT_STR_MAX >4 experiences less hunger benefit from meth */
        int hungerpen = p->get_str_base() < 5 ? 35 : 40 - ( 2 * p->get_str_base() );
        if( hungerpen > 0 ) {
            p->mod_hunger( -hungerpen );
        }
        p->add_effect( effect_meth, duration );
    }
    return 1;
}

std::optional<int> iuse::meditate( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p ) {
        debugmsg( "%s called action meditate that requires character but no character is present",
                  it->typeId().str() );
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( p->has_trait( trait_SPIRITUAL ) ) {
        p->assign_activity( meditate_activity_actor() );
    } else {
        p->add_msg_if_player( _( "This %s probably meant a lot to someone at one time." ),
                              it->tname() );
    }
    return 1;
}

std::optional<int> iuse::thorazine( Character *p, item *, const tripoint_bub_ms & )
{
    if( p->has_effect( effect_took_thorazine ) ) {
        p->remove_effect( effect_took_thorazine );
        p->mod_sleepiness( 15 );
    }
    p->add_effect( effect_took_thorazine, 12_hours );
    p->mod_sleepiness( 5 );
    p->remove_effect( effect_hallu );
    p->remove_effect( effect_visuals );
    p->remove_effect( effect_high );
    if( !p->has_effect( effect_dermatik ) ) {
        p->remove_effect( effect_formication );
    }
    if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  50 ) ) { // adverse reaction
        p->add_msg_if_player( m_bad, _( "You feel completely exhausted." ) );
        p->mod_sleepiness( 15 );
        p->add_effect( effect_took_thorazine_bad, p->get_effect_dur( effect_took_thorazine ) );
    } else {
        p->add_msg_if_player( m_warning, _( "You feel a bit wobbly." ) );
    }
    p->add_effect( effect_took_thorazine_visible,
                   ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  9_hours, 15_hours ) );
    return 1;
}

std::optional<int> iuse::prozac( Character *p, item *, const tripoint_bub_ms & )
{
    if( !p->has_effect( effect_took_prozac ) ) {
        p->add_effect( effect_took_prozac, 12_hours );
    } else {
        p->mod_stim( 3 );
    }
    if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),
                                  50 ) ) { // adverse reaction, same duration as prozac effect.
        p->add_msg_if_player( m_warning, _( "You suddenly feel hollow inside." ) );
        p->add_effect( effect_took_prozac_bad, p->get_effect_dur( effect_took_prozac ) );
    }
    p->add_effect( effect_took_prozac_visible,
                   ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  9_hours, 15_hours ) );
    return 1;
}

std::optional<int> iuse::datura( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !( p->world() != nullptr &&
           p->world()->controls() != nullptr ? p->world()->controls()->controlled(
               *p ) : p->has_native_player_control() ) ) {
        return std::nullopt;
    }

    p->add_effect( effect_datura, ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),
                   3_hours, 13_hours ) );
    p->add_msg_if_player( _( "You eat the datura seed." ) );
    if( p->has_trait( trait_SPIRITUAL ) ) {
        p->add_morale( morale_food_good, 36, 72, 2_hours, 1_hours, false, it->type );
    }
    return 1;
}

std::optional<int> iuse::blech( Character *p, item *it, const tripoint_bub_ms & )
{
    // TODO: Add more effects?
    ccb::sim::WorldRuntime *const world = p != nullptr ? p->world() : nullptr;
    if( it->made_of( phase_id::LIQUID ) ) {
        const std::string prompt_msg = _( "This looks unhealthy, sure you want to drink it?" );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::confirm( "iuse::blech_drink", prompt_msg ) );
        if( !ans || ans->cancelled || !ans->confirmed ) {
            return std::nullopt;
        }
    } else { //Assume that if a blech consumable isn't a drink, it will be eaten.
        const std::string prompt_msg = _( "This looks unhealthy, sure you want to eat it?" );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::confirm( "iuse::blech_eat", prompt_msg ) );
        if( !ans || ans->cancelled || !ans->confirmed ) {
            return std::nullopt;
        }
    }

    if( it->has_flag( flag_ACID ) && ( p->has_trait( trait_ACIDPROOF ) ||
                                       p->has_trait( trait_ACIDBLOOD ) ) ) {
        p->add_msg_if_player( m_bad, _( "Blech, that tastes gross!" ) );
        //reverse the harmful values of drinking this acid.
        double multiplier = -1;
        p->metabolism().stomach.mod_nutr( -ccb::domains::character::nutrition_for( *(p),  *it ) * multiplier );
        p->mod_thirst( -it->get_comestible()->quench * multiplier );
        p->metabolism().stomach.mod_quench( 20 ); //acidproof people can drink acids like diluted water.
        p->mod_daily_health( it->get_comestible()->healthy * multiplier,
                             it->get_comestible()->healthy * multiplier );
        p->add_morale( morale_food_bad, ccb::domains::items::get_comestible_fun( *(it) ) * multiplier, 60, 1_hours, 30_minutes,
                       false, it->type );
    } else if( it->has_flag( flag_ACID ) || it->has_flag( flag_CORROSIVE ) ) {
        p->add_msg_if_player( m_bad, _( "Blech, that burns your throat!" ) );
        p->mod_pain( ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  32, 64 ) );
        p->add_effect( effect_poison, 1_hours );
        p->apply_damage( nullptr, bodypart_id( "torso" ),
                         ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  4, 12 ) );
        p->vomit();
    } else {
        p->add_msg_if_player( m_bad, _( "Blech, you don't feel you can stomach much of that." ) );
        p->add_effect( effect_nausea, 3_minutes );
    }
    return 1;
}

std::optional<int> iuse::blech_because_unclean( Character *p, item *it, const tripoint_bub_ms & )
{
    ccb::sim::WorldRuntime *const world = p != nullptr ? p->world() : nullptr;
    if( p != nullptr && world != nullptr && p == &world->player() ) {
        if( test_mode ) {
            p->add_msg_if_player( m_info,
                                  _( "Automatically eating the gross food because a test told us to." ) );
            return 1;
        }
        if( it->made_of( phase_id::LIQUID ) ) {
            const std::string prompt_msg = _( "This looks unclean; are you sure you want to drink it?" );
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::confirm( "iuse::blech_unclean_drink", prompt_msg ) );
            if( !ans || ans->cancelled || !ans->confirmed ) {
                return std::nullopt;
            }
        } else { //Assume that if a blech consumable isn't a drink, it will be eaten.
            const std::string prompt_msg = _( "This looks unclean; are you sure you want to eat it?" );
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::confirm( "iuse::blech_unclean_eat", prompt_msg ) );
            if( !ans || ans->cancelled || !ans->confirmed ) {
                return std::nullopt;
            }
        }
    }
    return 1;
}

std::optional<int> iuse::plantblech( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( p->has_trait( trait_THRESH_PLANT ) ) {
        double multiplier = -1;
        if( p->has_trait( trait_CHLOROMORPH ) ) {
            multiplier = -3;
            p->add_msg_if_player( m_good, _( "The meal is revitalizing." ) );
        } else {
            p->add_msg_if_player( m_good, _( "Oddly enough, this doesn't taste so bad." ) );
        }

        //reverses the harmful values of drinking fertilizer
        p->metabolism().stomach.mod_nutr( ccb::domains::character::nutrition_for( *(p),  *it ) * multiplier );
        p->mod_thirst( -it->get_comestible()->quench * multiplier );
        p->mod_daily_health( it->get_comestible()->healthy * multiplier,
                             it->get_comestible()->healthy * multiplier );
        p->add_morale( morale_food_good, -10 * multiplier, 60, 1_hours, 30_minutes, false, it->type );
        return 1;
    } else {
        return blech( p, it, pos );
    }
}

std::optional<int> iuse::chew( Character *p, item *it, const tripoint_bub_ms & )
{
    // TODO: Add more effects?
    p->add_msg_if_player( _( "You chew your %s." ), it->tname() );
    return 1;
}

std::optional<int> iuse::purify_smart( Character *p, item *it, const tripoint_bub_ms & )
{
    std::vector<trait_id> valid; // Which flags the player has
    std::vector<std::string> valid_names; // Which flags the player has
    for( const mutation_branch &traits_iter : mutation_branch::get_all() ) {
        if( p->has_trait( traits_iter.id ) &&
            !p->has_base_trait( traits_iter.id ) &&
            p->purifiable( traits_iter.id ) ) {
            //Looks for active mutation
            valid.push_back( traits_iter.id );
            valid_names.push_back( p->mutation_name( traits_iter.id ) );
        }
    }
    if( valid.empty() ) {
        p->add_msg_if_player( _( "You don't have any mutations to purify." ) );
        return std::nullopt;
    }

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( valid_names.size() );
    for( size_t i = 0; i < valid_names.size(); ++i ) {
        options.push_back( { valid[i].str(), valid_names[i], true } );
    }
    ccb::sim::WorldRuntime *const world = p != nullptr ? p->world() : nullptr;
    const ccb::protocol::ChoiceAnswer *const mut_ans = ccb::sim::ChoiceSession::query_active(
        world,
        ccb::protocol::ChoiceSpec::select_one(
            "iuse::purify_smart", _( "Choose a mutation to purify: " ), std::move( options ) ) );
    const int mutation_index = ( mut_ans && !mut_ans->cancelled && mut_ans->selected_index )
                               ? *mut_ans->selected_index : -1;
    // Because valid_names doesn't start with a space,
    // include one here to prettify the output
    if( mutation_index < 0 || static_cast<size_t>( mutation_index ) >= valid.size() ) {
        return std::nullopt;
    }

    p->add_msg_if_player(
        _( "You inject the purifier.  The liquid thrashes inside the tube and goes down reluctantly." ) );

    ccb::domains::character::remove_mutation( *(p),  valid[mutation_index] );
    valid.erase( valid.begin() + mutation_index );

    // and one or two more untargeted purifications.
    if( !valid.empty() ) {
        ccb::domains::character::remove_mutation( *( p ),
                random_entry_removed( world, valid ) );
    }
    if( !valid.empty() && ccb::sim::random::chance( world, 2 ) ) {
        ccb::domains::character::remove_mutation( *( p ),
                random_entry_removed( world, valid ) );
    }

    p->mod_pain( 3 );

    item syringe( itype_syringe, ccb::domains::items::birthday( *(it) ) );
    p->i_add( syringe );
    ccb::domains::character::vitamins_mod( *( p ),
                                           default_character_compute_effective_nutrients( *it ).vitamins() );
    if( world == nullptr || world->events() == nullptr ) {
        throw std::logic_error( "iuse::purify_smart requires bound WorldRuntime events" );
    }
    world->events()->send<event_type::administers_mutagen>( p->getID(),
            mutagen_technique::injected_smart_purifier );
    return 1;
}

