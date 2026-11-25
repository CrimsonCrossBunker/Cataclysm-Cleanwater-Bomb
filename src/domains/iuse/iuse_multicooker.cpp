#include "radio_car_control.h"
#include "talker.h"
#include "dialogue.h"
#include "iuse.h"
#include "vehicle_heating.h"

#include "item_activation.h"
#include "remote_vehicle_activity.h"
#include "tool_activity_target.h"

#include <clone_ptr.h>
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
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "chopping_activity.h"
#include "character_action_guard.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "city.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "crafting.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "damage.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "flexbuffer_json.h"
#include "game.h"
#include "hacksaw_activity.h"
#include "vehicle_tool_use.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "inventory.h"
#include "inventory_ui.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "line.h"
#include "lua_platform_runtime.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "memory_fast.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "npc.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "popup.h" // For play_game
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "speech.h"
#include "stomach.h"
#include "string_formatter.h"
#include "teleport.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "type_id.h"
#include "uilist.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_interact.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

#include "domains/iuse/iuse_internal.h"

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
    const int random_hallu = rng( 1, 7 );
    switch( random_hallu ) {

        case 1:
            add_msg( m_info, _( "And when you gaze long into a screen, the screen also gazes into you." ) );
            return true;

        case 2:
            add_msg( m_bad, _( "The multi-cooker boiled your head!" ) );
            return true;

        case 3:
            add_msg( m_info, _( "The characters on the screen display an obscene joke.  Strange humor." ) );
            return true;

        case 4:
            //~ Single-spaced & lowercase are intentional, conveying hurried speech-KA101
            add_msg( m_warning, _( "Are you sure?!  the multi-cooker wants to poison your food!" ) );
            return true;

        case 5:
            add_msg( m_info,
                     _( "The multi-cooker argues with you about the taste preferences.  You don't want to deal with it." ) );
            return true;

        case 6:
            if( !one_in( 5 ) ) {
                add_msg( m_warning, _( "The multi-cooker runs away!" ) );
                if( monster *const m = g->place_critter_around( mon_hallu_multicooker, p.pos_bub(), 1 ) ) {
                    m->hallucination = true;
                    m->add_effect( effect_run, 1_turns, true );
                }
            } else {
                p.add_msg_if_player( m_info, _( "You're surrounded by aggressive multi-cookers!" ) );

                for( const tripoint_bub_ms &pn : get_map().points_in_radius( p.pos_bub(), 1 ) ) {
                    if( monster *const m = g->place_critter_at( mon_hallu_multicooker, pn ) ) {
                        m->hallucination = true;
                    }
                }
            }
            return true;

        default:
            return false;
    }

}

std::optional<int> iuse::multicooker( Character *p, item *it, const tripoint_bub_ms &pos )
{
    map &here = get_map();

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

    if( p->has_flag( json_flag_HYPEROPIC ) && !p->worn_with_flag( flag_FIX_FARSIGHT ) &&
        !p->has_effect( effect_contacts ) && !p->has_effect( effect_transition_contacts ) ) {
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

    item *dish_it = it->get_item_with(
    []( const item & it ) {
        return !( it.is_toolmod() || it.is_magazine() );
    } );

    if( it->active ) {
        cooker_opts.push_back( { mc_stop, true, 's', _( "Stop cooking" ) } );
    } else {
        if( dish_it == nullptr ) {
            if( it->ammo_remaining_linked( here, p ) < charges_to_start ) {
                p->add_msg_if_player( _( "Batteries are low." ) );
                return 0;
            }
            cooker_opts.push_back( { mc_start, true, 's', _( "Start cooking" ) } );

            /** @EFFECT_ELECTRONICS >3 allows multicooker upgrade */

            /** @EFFECT_FABRICATION >3 allows multicooker upgrade */
            if( p->get_skill_level( skill_electronics ) >= 4 && p->get_skill_level( skill_fabrication ) >= 4 ) {
                const std::string upgr = it->get_var( "MULTI_COOK_UPGRADE" );
                if( upgr.empty() ) {
                    cooker_opts.push_back( { mc_upgrade, true, 'u', _( "Upgrade multi-cooker" ) } );
                } else {
                    if( upgr == "UPGRADE" ) {
                        cooker_opts.push_back( { mc_upgrade, false, 'u', _( "Multi-cooker already upgraded" ) } );
                    } else {
                        cooker_opts.push_back( { mc_upgrade, false, 'u', _( "Multi-cooker unable to upgrade" ) } );
                    }
                }
            }
        } else {
            // Something other than a recipe item might be stored in the pocket.
            if( dish_it->typeId().str() == it->get_var( "DISH" ) ) {
                cooker_opts.push_back( { mc_take, true, 't', _( "Take out dish" ) } );
            } else {
                cooker_opts.push_back( {
                    mc_empty, true, 't',
                    _( "Obstruction detected.  Please remove any items lodged in the multi-cooker." )
                } );
            }
        }
    }

    int choice = UILIST_CANCEL;
    const std::string menu_title = _( "Welcome to the RobotChef3000.  Choose option:" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( cooker_opts.size() );
        for( const cooker_opt &opt : cooker_opts ) {
            options.push_back( { opt.retval, std::to_string( opt.retval ), opt.label, opt.enabled } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iuse::multi_cooker", menu_title, options, true ) ) {
            for( const cooker_opt &opt : cooker_opts ) {
                if( opt.enabled && opt.retval == *chosen ) {
                    choice = *chosen;
                    break;
                }
            }
        }
    } else {
        uilist menu;
        menu.text = menu_title;
        for( const cooker_opt &opt : cooker_opts ) {
            menu.addentry( opt.retval, opt.enabled, opt.hotkey, opt.label );
        }
        menu.query();
        choice = menu.ret;
    }

    if( choice < 0 ) {
        return std::nullopt;
    }

    if( mc_stop == choice ) {
        const std::string stop_prompt = _( "Really stop cooking?" );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "iuse::multi_cooker_stop", stop_prompt );
        if( ans ? *ans : query_yn( stop_prompt ) ) {
            it->active = false;
            it->erase_var( "DISH" );
            it->erase_var( "COOKTIME" );
            it->erase_var( "RECIPE" );
            it->convert( itype_multi_cooker, p );
        }
        return 0;
    }

    if( mc_take == choice ) {
        item &dish = *dish_it;
        if( dish.has_flag( flag_FROZEN ) ) {
            dish.cold_up();  //don't know how to check if the dish is frozen liquid and prevent extraction of it into inventory...
        }
        const std::string dish_name = dish.tname( dish.charges, false );
        const bool is_delicious = dish.has_flag( flag_HOT ) && dish.has_flag( flag_EATEN_HOT );
        if( dish.made_of( phase_id::LIQUID ) ) {
            if( !p->check_eligible_containers_for_crafting( *recipe_id( it->get_var( "RECIPE" ) ), 1 ) ) {
                p->add_msg_if_player( m_info, _( "You don't have a suitable container to store your %s." ),
                                      dish_name );

                return 0;
            }
            liquid_handler::handle_all_liquid( dish, pickup_range );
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
            p->add_msg_if_player( m_good, _( "You got the %s from the multi-cooker." ),
                                  dish_name );
        }

        return 0;
    }

    // Do nothing if there's non-dish contained in the cooker
    if( mc_empty == choice ) {
        return std::nullopt;
    }

    if( mc_start == choice ) {
        struct meal_opt {
            int retval;
            bool enabled;
            std::string label;
        };
        std::vector<meal_opt> meal_opts;
        std::vector<const recipe *> dishes;

        temp_crafting_inventory crafting_inv = p->crafting_inventory();
        // add some tools and qualities. we can't add this qualities to
        // json, because multicook must be used only by activating, not as
        // component other crafts.
        crafting_inv.add_item_copy( item( itype_hotplate, calendar::turn_zero ) ); //hotplate inside
        // some recipes requires tongs
        crafting_inv.add_item_copy( item( itype_tongs, calendar::turn_zero ) );
        // toolset with CUT and other qualities inside
        crafting_inv.add_item_copy( item( itype_toolset, calendar::turn_zero ) );
        // good COOK, BOIL, CONTAIN qualities inside
        crafting_inv.add_item_copy( item( itype_pot, calendar::turn_zero ) );

        int counter = 0;
        static const std::set<std::string> multicooked_subcats = { "CSC_FOOD_MEAT", "CSC_FOOD_VEGGI", "CSC_FOOD_PASTA" };

        for( const recipe * const &r : get_avatar().get_learned_recipes().in_category(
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

                for( const recipe * const &rec : recipes_to_add ) {
                    dishes.push_back( rec );
                    const bool can_make = rec->deduped_requirements().can_make_with_inventory(
                                              p, crafting_inv, rec->get_component_filter() );
                    meal_opts.push_back( { counter++, can_make, rec->result_name( /*decorated=*/true ) } );
                }
            }
        }

        int meal_choice = UILIST_CANCEL;
        const std::string meal_title = _( "Choose desired meal:" );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( meal_opts.size() );
            for( size_t i = 0; i < meal_opts.size(); ++i ) {
                options.push_back( {
                    meal_opts[i].retval, dishes[i]->ident().str(), meal_opts[i].label, meal_opts[i].enabled
                } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "iuse::multi_cooker_meal", meal_title, options, true ) ) {
                if( *chosen >= 0 && static_cast<size_t>( *chosen ) < dishes.size() &&
                    meal_opts[*chosen].enabled ) {
                    meal_choice = *chosen;
                }
            }
        } else {
            uilist dmenu;
            dmenu.text = meal_title;
            for( const meal_opt &opt : meal_opts ) {
                dmenu.addentry( opt.retval, opt.enabled, -1, opt.label );
            }
            dmenu.query();
            meal_choice = dmenu.ret;
        }

        if( meal_choice < 0 || static_cast<size_t>( meal_choice ) >= dishes.size() ) {
            return std::nullopt;
        } else {
            const recipe *meal = dishes[meal_choice];
            int mealtime;
            if( it->get_var( "MULTI_COOK_UPGRADE" ) == "UPGRADE" ) {
                mealtime = meal->time_to_craft_moves( *p, {}, recipe_time_flag::ignore_proficiencies );
            } else {
                mealtime = meal->time_to_craft_moves( *p, {}, recipe_time_flag::ignore_proficiencies ) * 2;
            }

            const int all_charges = charges_to_start + mealtime * units::to_watt(
                                        it->type->tool->power_draw ) / 1000 / 1000;

            if( it->ammo_remaining_linked( here, p ) < all_charges ) {

                p->add_msg_if_player( m_warning,
                                      _( "The multi-cooker needs %d charges to cook this dish." ),
                                      all_charges );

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
            it->set_var( "COOKTIME", mealtime );

            p->add_msg_if_player( m_good,
                                  _( "The screen flashes blue symbols and scales as the multi-cooker begins to shake." ) );

            it->convert( itype_multi_cooker_filled, p ).active = true;
            it->ammo_consume( charges_to_start - charge_buffer, pos, p );

            p->practice( skill_cooking, meal->difficulty * 3 ); //little bonus

            return 0;
        }
    }

    if( mc_upgrade == choice ) {

        if( !p->has_morale_to_craft() ) {
            p->add_msg_if_player( m_info, _( "Your morale is too low to craft…" ) );
            return std::nullopt;
        }

        bool has_tools = true;

        const temp_crafting_inventory &cinv = p->crafting_inventory();

        if( !cinv.has_amount( itype_soldering_iron, 1 ) ) {
            p->add_msg_if_player( m_warning, _( "You need a %s." ),
                                  item::nname( itype_soldering_iron ) );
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

        p->practice( skill_electronics, rng( 5, 10 ) );
        p->practice( skill_fabrication, rng( 5, 10 ) );

        p->mod_moves( -to_moves<int>( 7_seconds ) );

        /** @EFFECT_INT increases chance to successfully upgrade multi-cooker */

        /** @EFFECT_ELECTRONICS increases chance to successfully upgrade multi-cooker */

        /** @EFFECT_FABRICATION increases chance to successfully upgrade multi-cooker */
        if( p->get_skill_level( skill_electronics ) + p->get_skill_level( skill_fabrication ) + p->get_int()
            > rng( 20, 35 ) ) {

            p->practice( skill_electronics, rng( 5, 20 ) );
            p->practice( skill_fabrication, rng( 5, 20 ) );

            p->add_msg_if_player( m_good,
                                  _( "You've successfully upgraded the multi-cooker, master tinkerer!  Now it cooks faster!" ) );

            it->set_var( "MULTI_COOK_UPGRADE", "UPGRADE" );

            return 0;

        } else {

            if( !one_in( 5 ) ) {
                p->add_msg_if_player( m_neutral,
                                      _( "You sagely examine and analyze the multi-cooker, but don't manage to accomplish anything." ) );
            } else {
                p->add_msg_if_player( m_bad,
                                      _( "Your tinkering nearly breaks the multi-cooker!  Fortunately, it still works, but best to stop messing with it." ) );
                it->set_var( "MULTI_COOK_UPGRADE", "DAMAGED" );
            }

            return 0;

        }

    }

    return 0;
}

std::optional<int> iuse::multicooker_tick( Character *p, item *it, const tripoint_bub_ms &pos )
{
    map &here = get_map();

    const int charge_buffer = 2;

    //stop action before power runs out and iuse deletes the cooker
    if( it->ammo_remaining_linked( here, p ) < charge_buffer ) {
        it->active = false;
        it->erase_var( "RECIPE" );
        it->convert( itype_multi_cooker, p );
        //drain the buffer amount given at activation
        it->ammo_consume( charge_buffer, pos, p );
        p->add_msg_if_player( m_info,
                              _( "Batteries low, entering standby mode.  With a low buzzing sound the multi-cooker shuts down." ) );
        return 0;
    }

    int cooktime = it->get_var( "COOKTIME", 0 );
    cooktime -= 100;

    if( cooktime >= 300 && cooktime < 400 ) {
        //Smart or good cook or careful
        /** @EFFECT_INT increases chance of checking multi-cooker on time */

        /** @EFFECT_SURVIVAL increases chance of checking multi-cooker on time */
        avatar &player = get_avatar();
        if( player.get_int() + player.get_skill_level( skill_cooking ) + player.get_skill_level(
                skill_survival ) > 16 ) {
            add_msg( m_info, _( "The multi-cooker should be finishing shortly…" ) );
        }
    }

    if( cooktime <= 0 ) {
        //TODO: Allow variables to be cata_variant ids
        item meal( itype_id( it->get_var( "DISH" ) ), time_point( calendar::turn ), 1 );
        if( ( *recipe_id( it->get_var( "RECIPE" ) ) ).hot_result() ) {
            meal.heat_up();
        } else {
            meal.set_item_temperature( std::max( temperatures::cold,
                                                 get_weather().get_temperature( pos ) ) );
        }

        it->active = false;
        it->erase_var( "COOKTIME" );
        it->convert( itype_multi_cooker, p );
        if( it->can_contain( meal ).success() ) {
            it->put_in( meal, pocket_type::CONTAINER );
        } else {
            add_msg( m_info,
                     _( "Obstruction detected.  Please remove any items lodged in the multi-cooker." ) );
            return 0;
        }

        //~ sound of a multi-cooker finishing its cycle!
        sounds::sound( pos, 8, sounds::sound_t::alarm, _( "ding!" ), true, "misc", "ding" );

        return 0;
    } else {
        it->set_var( "COOKTIME", cooktime );
        return 0;
    }

    return 0;
}

