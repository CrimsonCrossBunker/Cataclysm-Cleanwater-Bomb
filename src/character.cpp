#define MP_ENABLED
#include <activity_tracker.h>
#include <body_part_set.h>
#include <bodypart.h>
#include <character_id.h>
#include <compatibility.h>
#include <craft_command.h>
#include <creature.h>
#include <damage.h>
#include <flat_set.h>
#include <global_vars.h>
#include <grab.h>
#include <item.h>
#include <item_source.h>
#include <kill_statistics.h>
#include <lua_platform_state.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <player_activity.h>
#include <pocket_type.h>
#include <point.h>
#include <ranged.h>
#include <safe_reference.h>
#include <sleep.h>
#include <subbodypart.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <visitable.h>
#include <weighted_list.h>

#include "character.h"
#include "character_action_guard.h"
#include "item_activation.h"
#include "item_consumption.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "addiction.h"
#include "anatomy.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bonuses.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "city.h"
#include "clone_ptr.h"
#include "color.h"
#include "combat_training.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_reservation.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "dialogue.h"
#include "display.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_repair.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse_actor.h"
#include "lightmap.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "memorial_logger.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#ifdef MP_ENABLED
    #include "mp_client_conn.h"
    #include "mp_gamestate.h"
    #include "mp_inventory_activity.h"
#endif
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overlay_ordering.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "profession.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "scent_map.h"
#include "skill.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "submap.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "uilist.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"


static const anatomy_id anatomy_human_anatomy( "human_anatomy" );
static const damage_type_id damage_bash( "bash" );
static const move_mode_id move_mode_walk( "walk" );
static const quality_id qual_HAMMER( "HAMMER" );
static const start_location_id start_location_sloc_shelter_safe( "sloc_shelter_safe" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

int character_max_str = 20;
int character_max_dex = 20;
int character_max_per = 20;
int character_max_int = 20;




object_type Character::get_grab_type() const
{
    return grab_type;
}


// *INDENT-OFF*
Character::Character() :
    id( -1 ),
    next_climate_control_check( calendar::before_time_starts ),
    last_climate_control_ret( false )
{
    randomize_blood();
    cached_organic_size = 1.0f;
    str_max = 8;
    dex_max = 8;
    int_max = 8;
    per_max = 8;
    set_dodges_left(1);
    set_free_dodges_left(0);
    // NPC/proxy construction and old saves need a defined resting baseline.
    // Character creation can still randomize it without changing constructor RNG.
    avg_nat_bpm = 80;
    blocks_left = 1;
    str_bonus = 0;
    dex_bonus = 0;
    per_bonus = 0;
    int_bonus = 0;
    ppen_str = 0;
    ppen_dex = 0;
    ppen_int = 0;
    ppen_per = 0;
    ppen_spd = 0;
    lifestyle = 0;
    daily_health = 0;
    health_tally = 0;
    hunger = 0;
    thirst = 0;
    sleepiness = 0;
    sleep_deprivation = 0;
    daily_sleep = 0_turns;
    continuous_sleep = 0_turns;
    radiation = 0;
    slow_rad = 0;
    set_stim( 0 );
    arms_power_use = 0;
    legs_power_use = 0;
    arms_stam_mult = 1.0f;
    legs_stam_mult = 1.0f;
    set_stamina( 10000 ); //Temporary value for stamina. It will be reset later from external json option.
    cardio_acc = 1000; // Temporary cardio accumulator. It will be updated when reset_cardio_acc is called.
    set_anatomy( anatomy_human_anatomy );
    update_type_of_scent( true );
    pkill = 0;
    // 55 Mcal or 55k kcal
    healthy_calories = 55000000;
    base_cardio_acc = 1000;
    // this makes sure characters start with normal bmi
    stored_calories = healthy_calories - 1000000;
    initialize_stomach_contents();

    name.clear();
    custom_profession.clear();

    *path_settings = pathfinding_settings{ {}, 1000, 1000, 0, true, true, true, true, false, true, creature_size::medium };

    move_mode = move_mode_walk;
    next_expected_position = std::nullopt;
    invalidate_crafting_inventory();

    set_power_level( 0_kJ );
    cash = 0;
    scent = 500;
    male = true;
    prof = profession::has_initialized() ? profession::generic() :
           nullptr; //workaround for a potential structural limitation, see player::create
    start_location = start_location_sloc_shelter_safe;
    moves = 100;
    oxygen = 0;
    in_vehicle = false;
    controlling_vehicle = false;
    grab_point = tripoint_rel_ms::zero;
    hauling = false;
    set_focus( 100 );
    last_item = itype_id::NULL_ID();
    sight_max = 9999;
    last_batch = 0;
    death_drops = true;
    nv_cached = false;
    leak_level = 0.0f;
    leak_level_dirty = true;
    volume = 0;
    set_value( "THIEF_MODE", "THIEF_ASK" );
    for( const vitamin &v : vitamin::all() ) {
        vitamin_levels[v.id] = 0;
        daily_vitamins[v.id] = { 0,0 };
    }
    // Only call these if game is initialized
    if( !!g && json_flag::is_ready() ) {
        recalc_sight_limits();
        trait_flag_cache.clear();
        bio_flag_cache.clear();
        calc_encumbrance();
        worn.recalc_ablative_blocking(this);
    }
}
// *INDENT-ON*

Character::~Character() = default;
Character::Character( Character && ) noexcept( map_is_noexcept ) = default;
Character &Character::operator=( Character && ) noexcept( list_is_noexcept ) = default;

void Character::setID( character_id i, bool force )
{
    if( id.is_valid() && !force ) {
        debugmsg( "tried to set id of an npc/player, but has already a id: %d", id.get_value() );
    } else if( !i.is_valid() && !force ) {
        debugmsg( "tried to set invalid id of an npc/player: %d", i.get_value() );
    } else {
        id = i;
    }
}

character_id Character::getID() const
{
    return this->id;
}

void Character::swap_character( Character &other )
{
    npc tmp_npc;
    Character &tmp = tmp_npc;
    tmp = std::move( other );
    other = std::move( *this );
    *this = std::move( tmp );
}



void Character::mend_item( item_location &&obj, bool interactive )
{
    if( !obj ) {
        return;
    }
#ifdef MP_ENABLED
    const bool remote = is_avatar() && cata_mp::is_client_mode();
#endif
    if( has_trait( trait_DEBUG_HS ) ) {
        std::vector < std::pair < fault_id, bool>> opts;
        std::vector<std::string> labels;
        for( const auto &f : obj->faults_potential() ) {
            opts.emplace_back( f, obj->has_fault( f ) );
            labels.push_back( string_format(
                                  opts.back().second ? pgettext( "fault", "Mend: %s" ) : pgettext( "fault", "Set: %s" ),
                                  f.obj().name() ) );
        }
        if( opts.empty() ) {
            add_msg( m_info, _( "The %s doesn't have any faults to toggle." ), obj->tname() );
            return;
        }
        int chosen = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> prompt_opts;
            prompt_opts.reserve( opts.size() );
            for( size_t i = 0; i < opts.size(); ++i ) {
                prompt_opts.push_back( { static_cast<int>( i ), opts[i].first.str(), labels[i], true } );
            }
            if( const std::optional<int> ans = ccb::core::try_headless_choose(
                                                   "character::mend_item_debug", _( "Toggle which fault?" ), prompt_opts, true ) ) {
                chosen = *ans;
            }
        } else {
            uilist menu;
            menu.text = _( "Toggle which fault?" );
            for( const std::string &lbl : labels ) {
                menu.addentry( -1, true, -1, lbl );
            }
            menu.query();
            chosen = menu.ret;
        }
        if( chosen >= 0 && static_cast<size_t>( chosen ) < opts.size() && obj ) {
#ifdef MP_ENABLED
            if( remote ) {
                item_repair::mending_selection selection{ item_repair::capture_target( *this, obj ),
                        opts[chosen].first, fault_fix_id() };
                selection.debug_toggle = true;
                selection.expected_fault = opts[chosen].second;
                cata_mp::client_start_mending( obj, std::move( selection ) );
                return;
            }
#endif
            if( opts[chosen].second ) {
                obj->remove_fault( opts[chosen].first );
            } else {
                obj->set_fault( opts[chosen].first, true, nullptr, true );
            }
        }
        return;
    }

    const temp_crafting_inventory &inv = crafting_inventory();

    struct mending_option {
        fault_id fault;
        std::reference_wrapper < const fault_fix > fix;
        bool doable;
        time_duration time_to_fix = 1_hours;
    };

    std::vector < mending_option > mending_options;
    for( const fault_id &f : obj->faults ) {
        for( const fault_fix_id &fix_id : f->get_fixes() ) {
            const fault_fix &fix = *fix_id;
            mending_options.push_back( { f, fix, item_repair::can_mend_fault( *this, fix ) } );
        }
    }

    const std::vector < item_repair::tool_option > repair_options = item_repair::tools_for( *this,
        obj );
    if( mending_options.empty() && repair_options.empty() ) {
        if( interactive ) {
            add_msg( m_info, _( "No repair method is currently available for the %s." ), obj->tname() );
            if( obj->damage() > obj->degradation() ) {
                const std::set < itype_id > &rep = obj->repaired_with();
                if( rep.empty() ) {
                    add_msg( m_info, _( "It is damaged, but cannot be repaired." ) );
                } else {
                    const std::string repair_tools =
                    enumerate_as_string( rep.begin(), rep.end(), []( const itype_id & e ) {
                        return item::nname( e );
                    }, enumeration_conjunction::or_ );

                    add_msg( m_info, _( "It is damaged, and could be repaired with %s.  "
                                        "%s to use one of those items." ),
                             repair_tools, press_x( ACTION_USE ) );
                }
            }
        }
        return;
    }

    int sel = 0;
    if( interactive ) {
        const std::string title = string_format( _( "Repair: %s" ), obj->tname() );
        const size_t total_opts = mending_options.size() + repair_options.size();
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> prompt_opts;
            prompt_opts.reserve( total_opts );
            int idx = 0;
            for( mending_option &opt : mending_options ) {
                const fault_fix &fix = opt.fix;
                opt.time_to_fix = item_repair::fault_repair_time( *this, *obj, fix );
                prompt_opts.push_back( { idx++, fix.id.str(), fix.name.translated(), true } );
            }
            for( const item_repair::tool_option &opt : repair_options ) {
                prompt_opts.push_back( {
                    idx++,
                    opt.tool ? opt.tool->typeId().str() : std::string( "repair" ),
                    string_format( _( "Repair damage using %s" ), opt.tool->tname() ),
                    true
                } );
            }
            const std::optional<int> chosen = ccb::core::try_headless_choose(
                                                  "character::mend_item", title, prompt_opts, true );
            if( !chosen.has_value() || *chosen < 0 || static_cast<size_t>( *chosen ) >= total_opts ) {
                add_msg( _( "Never mind." ) );
                return;
            }
            sel = *chosen;
        } else {
            uilist menu;
            menu.title = title;
            menu.desc_enabled = true;

            constexpr int fold_width = 80;

            for( mending_option &opt : mending_options ) {
                const fault_fix &fix = opt.fix;
                const nc_color col = opt.doable ? c_white : c_light_gray;

                const requirement_data &reqs = fix.get_requirements();
                auto tools = reqs.get_folded_tools_list( this, fold_width, col, inv );
                auto comps = reqs.get_folded_components_list( this, fold_width, col, inv,
                    is_crafting_component );

                std::string descr = word_rewrap( obj.get_item()->get_fault_description( opt.fault ), 80 ) + "\n\n";
                for( const fault_id &fid : fix.faults_removed ) {
                    if( obj->has_fault( fid ) ) {
                        descr += string_format( _( "Removes fault: <color_green>%s</color>\n" ), fid->name() );
                    } else {
                        descr += string_format( _( "Removes fault: <color_light_gray>%s</color>\n" ), fid->name() );
                    }
                }
                for( const fault_id &fid : fix.faults_added ) {
                    descr += string_format( _( "Adds fault: <color_yellow>%s</color>\n" ), fid->name() );
                }
                if( fix.mod_damage < 0 ) {
                    descr += string_format( _( "<color_green>Repairs</color> %d damage.\n" ),
                                            -fix.mod_damage / itype::damage_scale );
                } else if( fix.mod_damage > 0 ) {
                    descr += string_format( _( "<color_red>Applies</color> %d damage.\n" ),
                                            fix.mod_damage / itype::damage_scale );
                }

                opt.time_to_fix = item_repair::fault_repair_time( *this, *obj, fix );
                descr += string_format( _( "Time required: <color_cyan>%s</color>\n" ),
                                        to_string_approx( opt.time_to_fix ) );
                if( fix.skills.empty() ) {
                    descr += string_format( _( "Skills: <color_cyan>none</color>\n" ) );
                } else {
                    descr += string_format( _( "Skills: %s\n" ), enumerate_as_string(
                    fix.skills.begin(), fix.skills.end(), [this]( const std::pair < skill_id, int > &sk ) {
                        if( get_greater_skill_or_knowledge_level( sk.first ) >= sk.second ) {
                            return string_format( pgettext( "skill requirement",
                                                            //~ %1$s: skill name, %2$s: current skill level, %3$s: required skill level
                                                            "<color_cyan>%1$s</color> <color_green>(%2$d/%3$d)</color>" ),
                                                  sk.first->name(), static_cast < int >( get_greater_skill_or_knowledge_level( sk.first ) ),
                                                  sk.second );
                        } else {
                            return string_format( pgettext( "skill requirement",
                                                            //~ %1$s: skill name, %2$s: current skill level, %3$s: required skill level
                                                            "<color_cyan>%1$s</color> <color_red>(%2$d/%3$d)</color>" ),
                                                  sk.first->name(), static_cast < int >( get_greater_skill_or_knowledge_level( sk.first ) ),
                                                  sk.second );
                        }
                    } ) );
                }

                for( const std::string &line : tools ) {
                    descr += line + "\n";
                }
                for( const std::string &line : comps ) {
                    descr += line + "\n";
                }

                menu.addentry_desc( -1, true, -1, fix.name.translated(), colorize( descr, col ) );
            }
            for( const item_repair::tool_option &opt : repair_options ) {
                const auto [success, damage] = opt.actor->repair_chance( *this, *obj,
                    repair_item_actor::RT_REPAIR );
                std::string descr = string_format( _( "Repair ordinary damage; no fault is required.\n"
                                                      "Skill: %s\nTime per attempt: %s\n"
                                                      "Success chance: %.1f%%\nDamage chance: %.1f%%\n" ),
                                                   opt.actor->used_skill->name(),
                                                   to_string_approx( time_duration::from_moves( opt.actor->move_cost ) ),
                                                   success * 100, damage * 100 );
                descr += string_format( _( "Repair materials: %s\n" ), enumerate_as_string(
                opt.actor->get_valid_repair_materials( *obj ), []( const itype_id & id ) {
                    return item::nname( id );
                }, enumeration_conjunction::or_ ) );
                if( !opt.available ) {
                    descr += _( "The tool or required materials are currently unavailable.\n" );
                }
                menu.addentry_desc( -1, true, -1,
                                    string_format( _( "Repair damage using %s" ), opt.tool->tname() ),
                                    colorize( descr, opt.available ? c_white : c_light_gray ) );
            }
            menu.query();
            if( menu.ret < 0 ) {
                add_msg( _( "Never mind." ) );
                return;
            }
            sel = menu.ret;
        }
    } else if( mending_options.empty() ) {
        const auto available = std::find_if( repair_options.begin(), repair_options.end(),
        []( const item_repair::tool_option & opt ) {
            return opt.available;
        } );
        if( available == repair_options.end() ) {
            return;
        }
        sel = static_cast < int >( std::distance( repair_options.begin(), available ) );
    }

    if( !obj ) {
        return;
    }
    if( sel >= static_cast < int >( mending_options.size() ) ) {
        item_repair::start( *this, obj, repair_options[sel - mending_options.size()] );
        return;
    }

    if( sel >= 0 ) {
        const mending_option &opt = mending_options[sel];
        if( !opt.doable ) {
            if( interactive ) {
                add_msg( m_info, _( "You are currently unable to mend the %s this way." ), obj->tname() );
            }
            return;
        }

        const fault_fix &fix = opt.fix;
#ifdef MP_ENABLED
        if( remote ) {
            cata_mp::client_start_mending( obj, { item_repair::capture_target( *this, obj ),
                                                  opt.fault, fix.id
                                                } );
            return;
        }
#endif
        assign_activity( mend_item_activity_actor( opt.time_to_fix, obj, opt.fault, fix.id ) );
    }
}


std::list < item > Character::use_amount( const itype_id &it, int quantity,
        const std::function < bool( const item & ) > &filter, bool select_ind )
{
    std::list < item > ret;
    if( select_ind && !it->count_by_charges() ) {
        std::vector < item * > tmp = items_with( [&it, &filter]( const item & itm ) -> bool {
            return filter( itm ) && itm.typeId() == it;
        } );
        while( quantity != static_cast < int >( tmp.size() ) && quantity > 0 && !tmp.empty() ) {
            //~ Select components from inventory to consume. %d = number of components left to consume.
            const std::string title = string_format( _( "Select which component to use (%d left)" ), quantity );
            int choice = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                std::vector<ccb::core::ui_prompt_option> options;
                options.reserve( tmp.size() );
                for( size_t i = 0; i < tmp.size(); ++i ) {
                    options.push_back( {
                        static_cast<int>( i ),
                        std::to_string( i ),
                        tmp[i]->display_name(),
                        true
                    } );
                }
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "character::use_amount", title, options, true ) ) {
                    choice = *chosen;
                }
            } else {
                uilist imenu;
                imenu.title = title;
                for( const item *itm : tmp ) {
                    imenu.addentry( itm->display_name() );
                }
                imenu.query();
                choice = imenu.ret;
            }
            if( choice < 0 || static_cast < size_t>( choice ) >= tmp.size() ) {
                break;
            }
            if( tmp[choice]->use_amount( it, quantity, ret, filter ) ) {
                remove_item( *tmp[choice] );
            }
            tmp.erase( tmp.begin() + choice );
        }
    }
    if( quantity > 0 && !craft_reservation::contains_reserved( weapon ) &&
        weapon.use_amount( it, quantity, ret, filter ) ) {
        remove_weapon();
    }
    ret = worn.use_amount( it, quantity, ret, filter, *this );

    if( quantity <= 0 ) {
        return ret;
    }
    std::list < item > tmp = inv->use_amount( it, quantity, filter );
    ret.splice( ret.end(), tmp );
    return ret;
}

bool Character::use_charges_if_avail( const itype_id &it, int quantity )
{
    if( has_charges( it, quantity ) ) {
        use_charges( it, quantity );
        return true;
    }
    return false;
}



bool query_crush_frozen_liquid( Character &who, item_location loc )
{
    if( !loc ) {
        return false;
    }
    const auto tool = who.can_crush_frozen_liquid( loc );
    if( !tool.success() ) {
        std::string need = _( "somethings" );
        if( tool.value() == CRUSH_HAMMER ) {
            need = _( "a hammering tool" );
        } else if( tool.value() == CRUSH_DRILL_OR_HAMMER_AND_SCREW ) {
            need = _( "a drill or both hammering tool and screwdriver" );
        }
        who.add_msg_if_player( string_format(
                                   _( "You need %s to crush up frozen liquids in rigid container!" ), need ) );
        return false;
    }
    if( tool.value() != CRUSH_HAMMER ) {
        return true;
    }
    const std::string msg = string_format(
                                _( "Do you want to crush up %1$s with your %2$s?\n"
                                   "<color_red>Be wary of fragile items nearby!</color>" ),
                                loc->display_name(), who.best_item_with_quality( qual_HAMMER ).tname() );
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "character::crush_frozen_liquid", msg ) ) {
        return *ans;
    }
    return query_yn( msg );
}

bool execute_crush_frozen_liquid( Character &who, item_location loc, bool allow_hammer )
{
    if( !loc ) {
        return false;
    }
    const auto tool = who.can_crush_frozen_liquid( loc );
    if( !tool.success() || ( tool.value() == CRUSH_HAMMER && !allow_hammer ) ) {
        return false;
    }
    const std::string name = loc->display_name();
    if( tool.value() == CRUSH_HAMMER && one_in( 1 + who.get_dex() / 4 ) ) {
        const item &hammer = who.best_item_with_quality( qual_HAMMER );
        who.add_msg_if_player( colorize( _( "You swing your %s wildly!" ), c_red ), hammer.tname() );
        const int smashskill = who.get_arm_str() + hammer.damage_melee( damage_bash );
        get_map().bash( loc.pos_bub( get_map() ), smashskill );
    }
    // Bashing may destroy the source or its container.
    if( !loc ) {
        return false;
    }
    who.add_msg_if_player( _( "You crush up %s." ), name );
    return true;
}

bool Character::crush_frozen_liquid( item_location loc )
{
    return query_crush_frozen_liquid( *this, loc ) &&
           execute_crush_frozen_liquid( *this, std::move( loc ), true );
}
