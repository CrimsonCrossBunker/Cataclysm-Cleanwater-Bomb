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
#include "sim/behaviors/behavior_primitives.h"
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
#include "domains/worldgen/overmap.h"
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
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character *who )
{
    if( who == nullptr || who->world() == nullptr || who->world()->active_map_context() == nullptr ) {
        throw std::logic_error( "iuse multicooker call requires character with active world map" );
    }
    return who->world()->current_map();
}
} // namespace

static const crafting_category_id crafting_category_CC_FOOD( "CC_FOOD" );
static const efftype_id effect_contacts( "contacts" );
static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_run( "run" );
static const efftype_id effect_transition_contacts( "transition_contacts" );
static const efftype_id effect_visuals( "visuals" );
static const itype_id itype_hotplate( "hotplate" );
static const itype_id itype_multi_cooker( "multi_cooker" );
static const itype_id itype_multi_cooker_filled( "multi_cooker_filled" );
static const itype_id itype_pot( "pot" );
static const itype_id itype_soldering_iron( "soldering_iron" );
static const itype_id itype_tongs( "tongs" );
static const itype_id itype_toolset( "toolset" );
static const json_character_flag json_flag_HYPEROPIC( "HYPEROPIC" );
static const mtype_id mon_hallu_multicooker( "mon_hallu_multicooker" );
static const quality_id qual_SCREW_FINE( "SCREW_FINE" );
static const skill_id skill_cooking( "cooking" );
static const skill_id skill_electronics( "electronics" );
static const skill_id skill_fabrication( "fabrication" );
static const skill_id skill_survival( "survival" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );


static bool multicooker_hallu( Character &p )
{
    p.mod_moves( -to_moves<int>( 2_seconds ) );
    const int random_hallu = ccb::sim::random::range( p.world(),  1, 7 );
    switch( random_hallu ) {

        case 1:
            ccb::sim::messages::push( p.world(),  m_info,
                                      _( "And when you gaze long into a screen, the screen also gazes into you." ) );
            return true;

        case 2:
            ccb::sim::messages::push( p.world(),  m_bad, _( "The multi-cooker boiled your head!" ) );
            return true;

        case 3:
            ccb::sim::messages::push( p.world(),  m_info,
                                      _( "The characters on the screen display an obscene joke.  Strange humor." ) );
            return true;

        case 4:
            //~ Single-spaced & lowercase are intentional, conveying hurried speech-KA101
            ccb::sim::messages::push( p.world(),  m_warning,
                                      _( "Are you sure?!  the multi-cooker wants to poison your food!" ) );
            return true;

        case 5:
            ccb::sim::messages::push( p.world(),  m_info,
                     _( "The multi-cooker argues with you about the taste preferences.  You don't want to deal with it." ) );
            return true;

        case 6: {
            if( p.world() == nullptr ) {
                throw std::logic_error( "multicooker_hallu requires character with active world" );
            }
            if( !ccb::sim::random::chance( p.world(),  5 ) ) {
                ccb::sim::messages::push( p.world(),  m_warning, _( "The multi-cooker runs away!" ) );
                if( monster *const m = ccb::domains::game::place_critter_around( *p.world(), mon_hallu_multicooker,
                        p.pos_bub(), 1 ) ) {
                    m->hallucination = true;
                    m->add_effect( effect_run, 1_turns, true );
                }
            } else {
                p.add_msg_if_player( m_info, _( "You're surrounded by aggressive multi-cookers!" ) );

                for( const tripoint_bub_ms &pn : target_map( &p ).points_in_radius( p.pos_bub(), 1 ) ) {
                    if( monster *const m = ccb::domains::game::place_critter_at( *p.world(),
                            mon_hallu_multicooker, pn ) ) {
                        m->hallucination = true;
                    }
                }
            }
            return true;
        }

        default:
            return false;
    }

}

namespace
{

std::optional<int> multicooker_take_dish( Character *p, item *it, item *dish_it )
{
    item &dish = *dish_it;
    if( dish.has_flag( flag_FROZEN ) ) {
        ccb::domains::items::cold_up( dish );
    }
    const std::string dish_name = dish.tname( dish.charges, false );
    const bool is_delicious = dish.has_flag( flag_HOT ) && dish.has_flag( flag_EATEN_HOT );
    if( dish.made_of( phase_id::LIQUID ) ) {
        if( !ccb::domains::character::check_eligible_containers_for_crafting( *( p ),
                *recipe_id( it->get_var( "RECIPE" ) ), 1 ) ) {
            p->add_msg_if_player( m_info, _( "You don't have a suitable container to store your %s." ),
                                  dish_name );
            return 0;
        }
        liquid_handler::handle_all_liquid( dish, pickup_range, nullptr, p->world() );
    } else {
        p->i_add( dish );
    }

    it->remove_item( *dish_it );
    it->erase_var( "RECIPE" );
    if( is_delicious ) {
        p->add_msg_if_player( m_good,
                              _( "You got the dish from the multi-cooker.  The %s smells delicious." ),
                              dish_name );
    } else {
        p->add_msg_if_player( m_good, _( "You got the %s from the multi-cooker." ), dish_name );
    }
    return 0;
}

std::optional<int> multicooker_start_cooking( Character *p, item *it, map &here,
        const tripoint_bub_ms &pos, const int charges_to_start, const int charge_buffer )
{
    struct meal_opt {
        int retval;
        bool enabled;
        std::string label;
    };
    std::vector<meal_opt> meal_opts;
    std::vector<const recipe *> dishes;

    temp_crafting_inventory crafting_inv = p->crafting_inventory();
    crafting_inv.add_item_copy( item( itype_hotplate, calendar::turn_zero ) );
    crafting_inv.add_item_copy( item( itype_tongs, calendar::turn_zero ) );
    crafting_inv.add_item_copy( item( itype_toolset, calendar::turn_zero ) );
    crafting_inv.add_item_copy( item( itype_pot, calendar::turn_zero ) );

    ccb::sim::WorldRuntime *const world = here.world();
    if( world == nullptr ) {
        throw std::logic_error( "multicooker_start_cooking requires active world" );
    }
    int counter = 0;
    static const std::set<std::string> multicooked_subcats = { "CSC_FOOD_MEAT", "CSC_FOOD_VEGGI", "CSC_FOOD_PASTA" };

    for( const recipe * const &r : world->u().get_learned_recipes().in_category(
             crafting_category_CC_FOOD ) ) {
        if( multicooked_subcats.count( r->subcategory ) > 0 ) {
            std::vector<const recipe *> recipes_to_add;
            if( r->is_nested() ) {
                for( const recipe_id &rid : r->nested_category_data ) {
                    recipes_to_add.push_back( &rid.obj() );
                }
            } else {
                recipes_to_add.push_back( r );
            }
            for( const recipe *const &rec : recipes_to_add ) {
                dishes.push_back( rec );
                const bool can_make = rec->deduped_requirements().can_make_with_inventory(
                                          p, crafting_inv, rec->get_component_filter() );
                meal_opts.push_back( { counter++, can_make, rec->result_name( /*decorated=*/true, world ) } );
            }
        }
    }

    std::vector<ccb::protocol::ChoiceOption> meal_options;
    meal_options.reserve( meal_opts.size() );
    for( size_t i = 0; i < meal_opts.size(); ++i ) {
        meal_options.push_back( { dishes[i]->ident().str(), meal_opts[i].label, meal_opts[i].enabled } );
    }
    const ccb::protocol::ChoiceAnswer *const meal_ans = ccb::sim::ChoiceSession::query_active(
        world, ccb::protocol::ChoiceSpec::select_one(
            "iuse::multi_cooker_meal", _( "Choose desired meal:" ), std::move( meal_options ) ) );
    int meal_choice = ( meal_ans && !meal_ans->cancelled && meal_ans->selected_index )
                      ? *meal_ans->selected_index : -1;
    if( meal_choice >= 0 &&
        ( static_cast<size_t>( meal_choice ) >= dishes.size() || !meal_opts[meal_choice].enabled ) ) {
        meal_choice = -1;
    }
    if( meal_choice < 0 || static_cast<size_t>( meal_choice ) >= dishes.size() ) {
        return std::nullopt;
    }

    const recipe *meal = dishes[meal_choice];
    ccb::sim::behaviors::AppliancePowerInput pw_in;
    pw_in.available_charges = ccb::domains::items::ammo_remaining_linked( *( it ), here, p );
    pw_in.startup_charges = charges_to_start;
    pw_in.power_draw_watts = units::to_watt( it->type->tool->power_draw );
    pw_in.base_work_moves = meal->time_to_craft_moves( *p, {}, recipe_time_flag::ignore_proficiencies );
    pw_in.upgraded = it->get_var( "MULTI_COOK_UPGRADE" ) == "UPGRADE";
    const ccb::sim::behaviors::AppliancePowerPlan pw_plan =
        ccb::sim::behaviors::evaluate_appliance_power_plan( pw_in );
    if( !pw_plan.sufficient ) {
        p->add_msg_if_player( m_warning,
                              _( "The multi-cooker needs %d charges to cook this dish." ),
                              pw_plan.total_charges_needed );
        return std::nullopt;
    }

    const auto filter = is_crafting_component;
    const requirement_data *reqs =
        meal->deduped_requirements().select_alternative( *p, crafting_inv, filter );
    if( !reqs ) {
        return std::nullopt;
    }
    for( const auto &component : reqs->get_components() ) {
        p->consume_items( component, 1, filter );
    }

    it->set_var( "RECIPE", meal->ident().str() );
    it->set_var( "DISH", meal->result().str() );
    it->set_var( "COOKTIME", pw_plan.effective_moves );
    p->add_msg_if_player( m_good,
                          _( "The screen flashes blue symbols and scales as the multi-cooker begins to shake." ) );
    it->convert( itype_multi_cooker_filled, p ).active = true;
    ccb::domains::items::ammo_consume( *it, charges_to_start - charge_buffer, here, pos, p );
    p->practice( skill_cooking, meal->difficulty * 3 );
    return 0;
}

std::optional<int> multicooker_upgrade( Character *p, item *it )
{
    if( !p->has_morale_to_craft() ) {
        p->add_msg_if_player( m_info, _( "Your morale is too low to craft…" ) );
        return std::nullopt;
    }

    bool has_tools = true;
    const temp_crafting_inventory &cinv = p->crafting_inventory();
    if( !cinv.has_amount( itype_soldering_iron, 1 ) ) {
        p->add_msg_if_player( m_warning, _( "You need a %s." ), item::nname( itype_soldering_iron ) );
        has_tools = false;
    }
    if( !cinv.has_quality( qual_SCREW_FINE ) ) {
        p->add_msg_if_player( m_warning, _( "You need an item with %s of 1 or more to upgrade this." ),
                              qual_SCREW_FINE.obj().name );
        has_tools = false;
    }
    if( !has_tools ) {
        return std::nullopt;
    }

    p->practice( skill_electronics, ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),
                 5, 10 ) );
    p->practice( skill_fabrication, ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),
                 5, 10 ) );
    p->mod_moves( -to_moves<int>( 7_seconds ) );

    if( p->get_skill_level( skill_electronics ) + p->get_skill_level( skill_fabrication ) + p->get_int()
        > ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  20, 35 ) ) {
        p->practice( skill_electronics, ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),
                     5, 20 ) );
        p->practice( skill_fabrication, ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),
                     5, 20 ) );
        p->add_msg_if_player( m_good,
                              _( "You've successfully upgraded the multi-cooker, master tinkerer!  Now it cooks faster!" ) );
        it->set_var( "MULTI_COOK_UPGRADE", "UPGRADE" );
        return 0;
    }

    if( !ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  5 ) ) {
        p->add_msg_if_player( m_neutral,
                              _( "You sagely examine and analyze the multi-cooker, but don't manage to accomplish anything." ) );
    } else {
        p->add_msg_if_player( m_bad,
                              _( "Your tinkering nearly breaks the multi-cooker!  Fortunately, it still works, but best to stop messing with it." ) );
        it->set_var( "MULTI_COOK_UPGRADE", "DAMAGED" );
    }
    return 0;
}

} // namespace

std::optional<int> iuse::multicooker( Character *p, item *it, const tripoint_bub_ms &pos )
{
    map &here = target_map( p );

    static const int charges_to_start = 50;
    const int charge_buffer = 2;

    enum {
        mc_start, mc_stop, mc_take, mc_upgrade, mc_empty
    };

    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }
    if( p->has_trait( trait_ILLITERATE ) ) {
        p->add_msg_if_player( m_info,
                              _( "You can't read, and don't understand the screen or the buttons!" ) );
        return std::nullopt;
    }
    if( p->has_effect( effect_hallu ) || p->has_effect( effect_visuals ) ) {
        if( multicooker_hallu( *p ) ) {
            return 0;
        }
    }
    ccb::sim::behaviors::AppliancePreflightInput pf;
    pf.farsighted_uncorrected = p->has_flag( json_flag_HYPEROPIC ) &&
                                !p->worn_with_flag( flag_FIX_FARSIGHT ) &&
                                !p->has_effect( effect_contacts ) &&
                                !p->has_effect( effect_transition_contacts );
    if( ccb::sim::behaviors::evaluate_appliance_preflight( pf ) ==
        ccb::sim::behaviors::ApplianceRejectReason::vision_impaired ) {
        p->add_msg_if_player( m_info,
                              _( "You'll need to put on reading glasses before you can see the screen." ) );
        return std::nullopt;
    }

    struct cooker_opt {
        int retval;
        bool enabled;
        int hotkey;
        std::string label;
    };
    std::vector<cooker_opt> cooker_opts;

    item *dish_it = ccb::domains::items::get_item_with( *( it ),
    []( const item & cand ) {
        return !( ccb::domains::items::is_toolmod( cand ) || cand.is_magazine() );
    } );

    if( it->active ) {
        cooker_opts.push_back( { mc_stop, true, 's', _( "Stop cooking" ) } );
    } else if( dish_it == nullptr ) {
        if( ccb::domains::items::ammo_remaining_linked( *( it ), here, p ) < charges_to_start ) {
            p->add_msg_if_player( _( "Batteries are low." ) );
            return 0;
        }
        cooker_opts.push_back( { mc_start, true, 's', _( "Start cooking" ) } );
        if( p->get_skill_level( skill_electronics ) >= 4 && p->get_skill_level( skill_fabrication ) >= 4 ) {
            const std::string upgr = it->get_var( "MULTI_COOK_UPGRADE" );
            if( upgr.empty() ) {
                cooker_opts.push_back( { mc_upgrade, true, 'u', _( "Upgrade multi-cooker" ) } );
            } else if( upgr == "UPGRADE" ) {
                cooker_opts.push_back( { mc_upgrade, false, 'u', _( "Multi-cooker already upgraded" ) } );
            } else {
                cooker_opts.push_back( { mc_upgrade, false, 'u', _( "Multi-cooker unable to upgrade" ) } );
            }
        }
    } else if( dish_it->typeId().str() == it->get_var( "DISH" ) ) {
        cooker_opts.push_back( { mc_take, true, 't', _( "Take out dish" ) } );
    } else {
        cooker_opts.push_back( {
            mc_empty, true, 't',
            _( "Obstruction detected.  Please remove any items lodged in the multi-cooker." )
        } );
    }

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( cooker_opts.size() );
    for( const cooker_opt &opt : cooker_opts ) {
        options.push_back( { std::to_string( opt.retval ), opt.label, opt.enabled } );
    }
    const ccb::protocol::ChoiceAnswer *const mc_ans = ccb::sim::ChoiceSession::query_active(
        here.world(), ccb::protocol::ChoiceSpec::select_one(
            "iuse::multi_cooker", _( "Welcome to the RobotChef3000.  Choose option:" ),
            std::move( options ) ) );
    int choice = -1;
    if( mc_ans && !mc_ans->cancelled && mc_ans->selected_index && *mc_ans->selected_index >= 0 &&
        static_cast<std::size_t>( *mc_ans->selected_index ) < cooker_opts.size() &&
        cooker_opts[*mc_ans->selected_index].enabled ) {
        choice = cooker_opts[*mc_ans->selected_index].retval;
    }

    if( choice < 0 || choice == mc_empty ) {
        return std::nullopt;
    }
    if( mc_stop == choice ) {
        const ccb::protocol::ChoiceAnswer *const stop_ans = ccb::sim::ChoiceSession::query_active(
            here.world(), ccb::protocol::ChoiceSpec::confirm(
                "iuse::multi_cooker_stop", _( "Really stop cooking?" ) ) );
        if( stop_ans && !stop_ans->cancelled && stop_ans->confirmed ) {
            it->active = false;
            it->erase_var( "DISH" );
            it->erase_var( "COOKTIME" );
            it->erase_var( "RECIPE" );
            it->convert( itype_multi_cooker, p );
        }
        return 0;
    }
    if( mc_take == choice ) {
        return multicooker_take_dish( p, it, dish_it );
    }
    if( mc_start == choice ) {
        return multicooker_start_cooking( p, it, here, pos, charges_to_start, charge_buffer );
    }
    if( mc_upgrade == choice ) {
        return multicooker_upgrade( p, it );
    }
    return 0;
}

std::optional<int> iuse::multicooker_tick( Character *p, item *it, const tripoint_bub_ms &pos )
{
    ccb::sim::WorldRuntime *const world =
        ( p != nullptr && p->world() != nullptr )
        ? p->world()
        : ( it != nullptr ? const_cast<ccb::sim::WorldRuntime *>( it->runtime_state().world ) : nullptr );
    if( world == nullptr || world->active_map_context() == nullptr || world->weather() == nullptr ) {
        throw std::logic_error( "iuse::multicooker_tick requires active world map and weather" );
    }
    map &here = world->current_map();

    const int charge_buffer = 2;

    //stop action before power runs out and iuse deletes the cooker
    if( ccb::domains::items::ammo_remaining_linked( *(it),  here, p ) < charge_buffer ) {
        it->active = false;
        it->erase_var( "RECIPE" );
        it->convert( itype_multi_cooker, p );
        //drain the buffer amount given at activation
        ccb::domains::items::ammo_consume( *it, charge_buffer, here, pos, p );
        if( p != nullptr ) {
            p->add_msg_if_player( m_info,
                                  _( "Batteries low, entering standby mode.  With a low buzzing sound the multi-cooker shuts down." ) );
        } else {
            ccb::sim::messages::push( world, m_info,
                                      _( "Batteries low, entering standby mode.  With a low buzzing sound the multi-cooker shuts down." ) );
        }
        return 0;
    }

    int cooktime = it->get_var( "COOKTIME", 0 );
    cooktime -= 100;

    if( cooktime >= 300 && cooktime < 400 ) {
        //Smart or good cook or careful
        /** @EFFECT_INT increases chance of checking multi-cooker on time */

        /** @EFFECT_SURVIVAL increases chance of checking multi-cooker on time */
        Character &player = world->u();
        if( player.get_int() + player.get_skill_level( skill_cooking ) + player.get_skill_level(
                skill_survival ) > 16 ) {
            ccb::sim::messages::push( world, m_info,
                                      _( "The multi-cooker should be finishing shortly…" ) );
        }
    }

    if( cooktime <= 0 ) {
        //TODO: Allow variables to be cata_variant ids
        item meal( itype_id( it->get_var( "DISH" ) ), calendar::now( world ), 1 );
        if( ( *recipe_id( it->get_var( "RECIPE" ) ) ).hot_result() ) {
            ccb::domains::items::heat_up( meal );
        } else {
            ccb::domains::items::set_item_temperature( meal,  std::max( temperatures::cold,
                    world->weather()->get_temperature( pos ) ) );
        }

        it->active = false;
        it->erase_var( "COOKTIME" );
        it->convert( itype_multi_cooker, p );
        if( ccb::domains::items::can_contain( *(it),  meal ).success() ) {
            it->put_in( meal, pocket_type::CONTAINER );
        } else {
            ccb::sim::messages::push( world, m_info,
                     _( "Obstruction detected.  Please remove any items lodged in the multi-cooker." ) );
            return 0;
        }

        //~ sound of a multi-cooker finishing its cycle!
        sounds::sound( world, pos, 8, sounds::sound_t::alarm, _( "ding!" ), true, "misc", "ding" );

        return 0;
    } else {
        it->set_var( "COOKTIME", cooktime );
        return 0;
    }

    return 0;
}

