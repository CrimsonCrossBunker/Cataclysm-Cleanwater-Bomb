#include <cata_scope_helpers.h>
#include <item_uid.h>
#include <ret_val.h>
#include <safe_reference.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "ammo.h"
#include "arc_furnace.h"
#include "autoclave.h"
#include "avatar.h"
#include "basecamp.h"
#include "bionic_activation.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "charcoal_kiln.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "deployed_furniture.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "farming.h"
#include "fermentation_vessel.h"
#include "field_type.h"
#include "finite_water.h"
#include "fireplace.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "fungal_effects.h"
#include "furniture_reload.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_consumption.h"
#include "item_location.h"
#include "item_source.h"
#include "item_unload.h"
#include "itype.h"
#include "tool_activity_target.h"
#include "terrain_examine.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "keg.h"
#include "liquid_transfer.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic_teleporter_list.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "mill.h"
#include "mission_companion.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "rng.h"
#include "safecracking.h"
#include "smoking_rack.h"
#include "sounds.h"
#include "stook.h"
#include "string_formatter.h"
#include "talker.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vertical_movement.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"

#include "domains/iexamine/iexamine_internal.h"

static const itype_id itype_iso_material_disc_ammo( "iso_material_disc_ammo" );
static const itype_id itype_iso_material_disc_basic( "iso_material_disc_basic" );
static const itype_id itype_iso_material_disc_quality( "iso_material_disc_quality" );
static const material_id material_ch_steel( "ch_steel" );
static const material_id material_hc_steel( "hc_steel" );
static const material_id material_iron( "iron" );
static const material_id material_lc_steel( "lc_steel" );
static const material_id material_mc_steel( "mc_steel" );
static const material_id material_qt_steel( "qt_steel" );
static const material_id material_steel( "steel" );
static const mutation_category_id mutation_category_CHIMERA( "CHIMERA" );
static const requirement_id requirement_data_cvd_diamond( "cvd_diamond" );
static const trait_id trait_CANNOT_GAIN_PSIONICS( "CANNOT_GAIN_PSIONICS" );
static const trait_id trait_ESPER_ADVANCEMENT_OKAY( "ESPER_ADVANCEMENT_OKAY" );
static const trait_id trait_ESPER_STARTER_ADVANCEMENT_OKAY( "ESPER_STARTER_ADVANCEMENT_OKAY" );

/**
 * Pick an appropriate item and apply diamond coating if possible.
 */
void iexamine::cvdmachine( Character &you, const tripoint_bub_ms & )
{
    // Select an item to which it is possible to apply a diamond coating
    item_location loc = g->inv_map_splice( []( const item & e ) {
        return e.has_edged_damage() &&
               !e.has_flag( flag_DIAMOND ) && !e.has_flag( flag_NO_CVD ) &&
               ( e.made_of( material_steel ) || e.made_of( material_ch_steel ) ||
                 e.made_of( material_hc_steel ) || e.made_of( material_lc_steel ) ||
                 e.made_of( material_mc_steel ) || e.made_of( material_qt_steel ) ||
                 e.made_of( material_iron ) );
    }, _( "Apply diamond coating" ), 1, _( "You don't have a suitable item to coat with diamond" ) );

    if( !loc ) {
        return;
    }

    // Require materials proportional to selected item volume
    auto qty = loc->volume() / 250_ml;
    qty = std::max( 1, qty );
    requirement_data reqs = *requirement_data_cvd_diamond * qty;

    if( !reqs.can_make_with_inventory( &you, you.crafting_inventory(), is_crafting_component ) ) {
        const std::string missing = reqs.list_missing();
        if( !ccb::core::try_headless_notify_popup( "iexamine::cvdmachine_missing", missing ) ) {
            popup( "%s", missing );
        } else {
            add_msg( m_info, "%s", missing );
        }
        return;
    }

    // Consume materials
    for( const auto &e : reqs.get_components() ) {
        you.consume_items( e, 1, is_crafting_component );
    }
    for( const auto &e : reqs.get_tools() ) {
        you.consume_tools( e );
    }
    you.invalidate_crafting_inventory();

    // Apply flag to item
    loc->set_flag( flag_DIAMOND );
    add_msg( m_good, _( "You apply a diamond coating to your %s" ), loc->type_name() );
    you.mod_moves( -to_moves<int>( 10_seconds ) );
}

/**
 * Change player eye and skin color
 */
void iexamine::change_appearance( Character &you, const tripoint_bub_ms & )
{
    const std::string title = _( "Change what?" );
    const std::string opt0 = _( "Change eye color" );
    const std::string opt1 = _( "Change skin color" );
    int ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "eyes", opt0, true },
            { 1, "skin", opt1, true },
        };
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::change_appearance", title, options, true ) ) {
            if( *chosen == 0 || *chosen == 1 ) {
                ret = *chosen;
            }
        }
    } else {
        uilist amenu;
        amenu.title = title;
        amenu.addentry( 0, true, MENU_AUTOASSIGN, opt0 );
        amenu.addentry( 1, true, MENU_AUTOASSIGN, opt1 );

        amenu.query();
        ret = amenu.ret;
    }
    if( ret == 0 ) {
        you.customize_appearance( customize_appearance_choice::EYES );
    } else if( ret == 1 ) {
        you.customize_appearance( customize_appearance_choice::SKIN );
    }
}

void iexamine::iso_recycler( Character &, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    map_cursor cur = map_cursor( examp );
    std::vector<item_location> recyclables;
    units::mass ammo_mass = 0_gram;
    int basic_count = 0;
    int premium_count = 0;
    bool chastize = false;

    cur.visit_items( [&basic_count, &ammo_mass, &premium_count, &chastize, &recyclables,
    &cur ]( item * it, item * ) {

        if( it->is_ammo() ) {
            const damage_instance &dam = it->ammo_data()->ammo->damage;
            dam.total_damage() > 12 ? ammo_mass += it->weight() * 0.6 : ammo_mass += it->weight() * 0.05;
            recyclables.emplace_back( cur, it );
        } else if( it->is_gun() || it->is_magazine() ) {
            //Recycling contained ammo
            if( it->has_ammo() ) {
                const item &ammo = it->first_ammo();
                const damage_instance &dam = ammo.ammo_data()->ammo->damage;
                dam.total_damage() > 12 ? ammo_mass += ammo.weight() * 0.6 : ammo_mass += ammo.weight() * 0.05;

            }
            //Recycling the gun
            if( !it->ammo_default().is_null() ) {
                const damage_instance &damd = it->ammo_default()->ammo->damage;
                if( damd.total_damage() > 30 ) {
                    premium_count++;
                    recyclables.emplace_back( cur, it );

                } else if( damd.total_damage() > 5 ) {
                    basic_count++;
                    recyclables.emplace_back( cur, it );

                }
            } else {
                chastize = true;
            }
        } else {
            chastize = true;

        }
        return VisitResponse::NEXT;
    } );

    if( chastize ) {
        add_msg( _( "Non recyclables detected.  Please clasify residues properly." ) );
    }

    for( item_location it : recyclables ) {
        it.remove_item();
    }

    if( premium_count > 0 ) {
        here.spawn_item( examp, itype_iso_material_disc_quality, premium_count, 0, calendar::turn );
    }
    if( basic_count > 0 ) {
        here.spawn_item( examp, itype_iso_material_disc_basic, basic_count, 0, calendar::turn );
    }
    if( ammo_mass / itype_iso_material_disc_ammo->weight > 1 ) {
        here.spawn_item( examp, itype_iso_material_disc_ammo,
                         ammo_mass / itype_iso_material_disc_ammo->weight, 0, calendar::turn );
    }

}


/**
* Remove the current threshold and devolve all post thresh mutations to their pre threshold level, unless the new threshold is compatible.
*/
static void genemill_remove_thresh( Character &you, mutation_category_id highest_id )
{
    int rc = 0;
    for( const trait_id &mut : you.get_mutations( false, true ) ) {
        if( !mut->threshreq.empty() || mut->threshold ) {
            trait_id lastrevert = mut;
            you.remove_mutation( mut );
            do {
                for( const trait_id &c : you.get_mutations( false, true ) ) {
                    if( std::find( c->replacements.begin(), c->replacements.end(),
                                   lastrevert ) != c->replacements.end() && ( !c->threshreq.empty() ||
                                           std::find( c->category.begin(), c->category.end(), highest_id ) != c->category.end() ) ) {
                        lastrevert = c;
                        you.remove_mutation( c );
                    } else {
                        break;
                    }
                }
                rc++;
            } while( rc < 10 );
        }
    }
}

/**
 * GENEMILL: Like a Nanofab, but for your genes.
 * Used in aftershock, and maybe in other mods.
 */
void iexamine::genemill( Character &you, const tripoint_bub_ms & )
{
    std::vector<trait_id> available_traits;
    std::vector<item_location> genetech;

    for( item_location &loc : you.all_items_loc() ) {
        if( loc->has_flag( flag_GENE_TECH ) ) {
            genetech.push_back( loc );
        }
    }

    if( genetech.empty() ) {
        const std::string msg = _( "You aren't carrying any genetic treatments." );
        if( !ccb::core::try_headless_notify_popup( "iexamine::genemill_empty", msg ) ) {
            popup( msg );
        } else {
            add_msg( m_info, msg );
        }
        return;
    }

    struct genemill_entry {
        int retval = 0;
        bool enabled = true;
        std::string name;
        std::string context;
    };
    std::vector<genemill_entry> entries;
    std::map<int, item_location> item_map;
    int i = 0;
    for( const item_location &it : genetech ) {
        for( trait_id trait : it->template_traits ) {
            item_map[i] = it;
            available_traits.push_back( trait );
            bool can_select = true;
            std::string context_string;

            //if you have the trait we can abort this early since the only thing we can do is remove it
            if( you.has_permanent_trait( trait ) ) {
                context_string = _( "Trait will be reverted to base human morphology." );
                context_string = string_format( "    <color_green>%s</color>", context_string );
                entries.push_back( { i, can_select, trait->name(), context_string } );
                i++;
                continue;
            }

            const mutation_branch &mut = trait.obj();
            std::vector<trait_id> cancel = mut.cancels;
            std::vector<trait_id> threshreq = mut.threshreq;
            bool c_has_threshreq = threshreq.empty() ? true : false;

            //Bionic Incompatibility
            std::vector<std::string> bionics;
            for( const bionic_id &bid : you.get_bionics() ) {
                if( bid->mutation_conflicts.count( trait ) != 0 ) {
                    bionics.push_back( bid->name.translated() );
                }
            }
            if( !bionics.empty() ) {
                context_string = string_format( "    <color_red>%s %s</color>", _( "Conflicts with installed:" ),
                                                string_join( bionics, ", " ) );
                can_select = false;
                entries.push_back( { i, can_select, mut.name(), context_string } );
                i++;
                continue;
            }

            //Threshold requirement
            for( const trait_id &c : threshreq ) {
                if( you.has_permanent_trait( c ) ) {
                    c_has_threshreq = true;
                    break;
                }
            }
            if( !c_has_threshreq ) {
                context_string = string_format( "    <color_red>%s ",
                                                _( "Requires any of the following traits:" ) );
                for( size_t idx = 0; idx < threshreq.size() - 1; idx++ ) {
                    context_string += threshreq[idx]->name();
                    context_string += ", ";
                }
                context_string += threshreq[threshreq.size() - 1]->name();
                context_string += "</color>";
                can_select = false;
            }

            entries.push_back( { i, can_select, mut.name(), context_string } );
            i++;
        }
    }

    int chosen_ret = UILIST_CANCEL;
    const std::string title = _( "Select Genetic Treatment" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( entries.size() );
        for( const genemill_entry &entry : entries ) {
            const std::string label = entry.context.empty() ? entry.name :
                                      entry.name + " " + entry.context;
            options.push_back( {
                entry.retval,
                available_traits[entry.retval].str(),
                label,
                entry.enabled
            } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::genemill", title, options, true ) ) {
            if( *chosen >= 0 && static_cast<size_t>( *chosen ) < entries.size() &&
                entries[*chosen].enabled ) {
                chosen_ret = *chosen;
            }
        }
    } else {
        uilist genemenu;
        genemenu.title = title;
        for( const genemill_entry &entry : entries ) {
            genemenu.addentry_col( entry.retval, entry.enabled, input_event(),
                                   entry.name, entry.context );
        }
        genemenu.query();
        chosen_ret = genemenu.ret;
    }

    if( chosen_ret < 0 || static_cast<size_t>( chosen_ret ) >= available_traits.size() ) {
        return;
    }

    //Grant the selected mutation.
    trait_id treatment = available_traits.at( chosen_ret );
    int rc = 0;
    if( you.has_permanent_trait( treatment ) ) {
        trait_id lastrevert = treatment;
        you.remove_mutation( treatment );
        do {
            for( const trait_id &c : you.get_mutations( false, true ) ) {
                if( std::find( c->replacements.begin(), c->replacements.end(),
                               lastrevert ) != c->replacements.end() ) {
                    lastrevert = c;
                    you.remove_mutation( c );
                }
            }
            rc++;
        } while( rc < 10 );

    } else {
        do {
            you.mutate_towards( treatment );
            rc++;
        } while( !you.has_permanent_trait( treatment ) && rc < 10 );
    }

    // Remove esper potential
    if( you.has_permanent_trait( trait_ESPER_ADVANCEMENT_OKAY ) ) {
        you.remove_mutation( trait_ESPER_ADVANCEMENT_OKAY );
    }
    if( you.has_permanent_trait( trait_ESPER_STARTER_ADVANCEMENT_OKAY ) ) {
        you.remove_mutation( trait_ESPER_STARTER_ADVANCEMENT_OKAY );
    }

    // Add a trait to prevent later esper enkindling
    you.set_mutation( trait_CANNOT_GAIN_PSIONICS );

    //Handle Thesholds changing/removal.
    auto highest_id = std::max_element( you.mutation_category_level.begin(),
                                        you.mutation_category_level.end(),
                                        []( const std::pair<mutation_category_id, int> &p1,
    const std::pair<mutation_category_id, int> &p2 ) {
        return p1.second < p2.second;
    } );
    const mutation_category_trait &highest_mct = mutation_category_trait::get_category(
            highest_id->first );

    //Since chimera grants access to most post thresh traits with little inconvenience, we prevent the player from getting it through genemill.
    if( highest_id->first != mutation_category_CHIMERA &&
        you.get_threshold_category() != mutation_category_CHIMERA ) {
        if( highest_id->second > 30 && !you.has_permanent_trait( highest_mct.threshold_mut ) ) {
            genemill_remove_thresh( you, highest_id->first );
            you.set_mutation( highest_mct.threshold_mut );
            you.add_msg_if_player(
                _( "As you wake, you find yourself much more attuned to your new form than before." ) );

        } else if( highest_id->second < 30 && you.crossed_threshold() ) {
            genemill_remove_thresh( you, mutation_category_id::NULL_ID() );
            you.add_msg_if_player(
                _( "As you wake, you feel like if you have lost a once important part of yourself." ) );
        }
    }
    //Consume the template if its single use.
    item_location selected = item_map[chosen_ret];
    if( selected->has_flag( flag_NANOFAB_TEMPLATE_SINGLE_USE ) ) {
        selected.remove_item();
    }
}
