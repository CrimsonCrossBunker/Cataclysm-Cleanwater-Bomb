#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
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
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "protocol/command.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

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
    if( you.world() == nullptr || you.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = you.world()->current_map();
    // Select an item to which it is possible to apply a diamond coating
    item_location loc = ccb::internal::iexamine_split::query_nearby_or_inv_item(
                            you, here, "iexamine::cvdmachine_item",
                            _( "Apply diamond coating" ), 1,
                            _( "You don't have a suitable item to coat with diamond" ),
    []( const item_location & cand ) {
        return ccb::domains::items::has_edged_damage( *cand ) &&
               !cand->has_flag( flag_DIAMOND ) && !cand->has_flag( flag_NO_CVD ) &&
               ( cand->made_of( material_steel ) || cand->made_of( material_ch_steel ) ||
                 cand->made_of( material_hc_steel ) || cand->made_of( material_lc_steel ) ||
                 cand->made_of( material_mc_steel ) || cand->made_of( material_qt_steel ) ||
                 cand->made_of( material_iron ) );
    } );

    if( !loc ) {
        return;
    }

    // Require materials proportional to selected item volume
    auto qty = loc->volume() / 250_ml;
    qty = std::max( 1, qty );
    requirement_data reqs = *requirement_data_cvd_diamond * qty;

    if( !reqs.can_make_with_inventory( &you, you.crafting_inventory(), is_crafting_component ) ) {
        const std::string missing = reqs.list_missing();
        ccb::sim::messages::push( you.world(), m_info, "%s", missing );
        return;
    }

    // Consume materials
    for( const auto &e : reqs.get_components() ) {
        you.consume_items( e, 1, is_crafting_component );
    }
    for( const auto &e : reqs.get_tools() ) {
        ccb::domains::character::consume_tools( you,  e );
    }
    you.invalidate_crafting_inventory();

    // Apply flag to item
    loc->set_flag( flag_DIAMOND );
    ccb::sim::messages::push( you.world(),  m_good, _( "You apply a diamond coating to your %s" ),
                              loc->type_name() );
    you.mod_moves( -to_moves<int>( 10_seconds ) );
}

/**
 * Change player eye and skin color
 */
void iexamine::change_appearance( Character &you, const tripoint_bub_ms & )
{
    const std::string title = _( "Change what?" );
    std::vector<ccb::protocol::ChoiceOption> options = {
        { "eyes", _( "Change eye color" ), true },
        { "skin", _( "Change skin color" ), true },
    };
    const std::string chosen = ccb::internal::iexamine_split::query_menu_id(
                                   you.world(), "iexamine::change_appearance", title, std::move( options ), true );
    if( chosen == "eyes" ) {
        ccb::domains::character::customize_appearance( you,  customize_appearance_choice::EYES );
    } else if( chosen == "skin" ) {
        ccb::domains::character::customize_appearance( you,  customize_appearance_choice::SKIN );
    }
}

void iexamine::iso_recycler( Character &you, const tripoint_bub_ms &examp )
{
    if( you.world() == nullptr || you.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = you.world()->current_map();
    map_cursor cur = map_cursor( here, examp );
    std::vector<item_location> recyclables;
    units::mass ammo_mass = 0_gram;
    int basic_count = 0;
    int premium_count = 0;
    bool chastize = false;

    cur.visit_items( [&basic_count, &ammo_mass, &premium_count, &chastize, &recyclables,
    &cur ]( item * it, item * ) {

        if( it->is_ammo() ) {
            const damage_instance &dam = ccb::domains::items::ammo_data( *(it) )->ammo->damage;
            dam.total_damage() > 12 ? ammo_mass += it->weight() * 0.6 : ammo_mass += it->weight() * 0.05;
            recyclables.emplace_back( cur, it );
        } else if( it->is_gun() || it->is_magazine() ) {
            //Recycling contained ammo
            if( ccb::domains::items::has_ammo( *(it) ) ) {
                const item &ammo = ccb::domains::items::first_ammo( *(it) );
                const damage_instance &dam = ccb::domains::items::ammo_data( ammo )->ammo->damage;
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
        ccb::sim::messages::push( you.world(),
                                  _( "Non recyclables detected.  Please clasify residues properly." ) );
    }

    for( item_location it : recyclables ) {
        it.remove_item();
    }

    const time_point now = calendar::now( here.world() );
    if( premium_count > 0 ) {
        here.spawn_item( examp, itype_iso_material_disc_quality, premium_count, 0, now );
    }
    if( basic_count > 0 ) {
        here.spawn_item( examp, itype_iso_material_disc_basic, basic_count, 0, now );
    }
    if( ammo_mass / itype_iso_material_disc_ammo->weight > 1 ) {
        here.spawn_item( examp, itype_iso_material_disc_ammo,
                         ammo_mass / itype_iso_material_disc_ammo->weight, 0, now );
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
            ccb::domains::character::remove_mutation( you,  mut );
            do {
                for( const trait_id &c : you.get_mutations( false, true ) ) {
                    if( std::find( c->replacements.begin(), c->replacements.end(),
                                   lastrevert ) != c->replacements.end() && ( !c->threshreq.empty() ||
                                           std::find( c->category.begin(), c->category.end(), highest_id ) != c->category.end() ) ) {
                        lastrevert = c;
                        ccb::domains::character::remove_mutation( you,  c );
                    } else {
                        break;
                    }
                }
                rc++;
            } while( rc < 10 );
        }
    }
}

namespace
{

std::vector<ccb::protocol::ChoiceOption> build_genemill_menu_options(
    Character &you, const std::vector<item_location> &genetech,
    std::vector<trait_id> &available_traits, std::map<int, item_location> &item_map )
{
    std::vector<ccb::protocol::ChoiceOption> options;
    int i = 0;
    for( const item_location &it : genetech ) {
        for( trait_id trait : it->template_traits ) {
            item_map[i] = it;
            available_traits.push_back( trait );
            bool can_select = true;
            std::string context_string;
            std::string label;

            if( you.has_permanent_trait( trait ) ) {
                label = trait->name();
                context_string = string_format( "    <color_green>%s</color>",
                                                _( "Trait will be reverted to base human morphology." ) );
            } else {
                const mutation_branch &mut = trait.obj();
                label = mut.name();
                std::vector<std::string> bionics;
                for( const bionic_id &bid : ccb::domains::character::get_bionics( you ) ) {
                    if( bid->mutation_conflicts.count( trait ) != 0 ) {
                        bionics.push_back( bid->name.translated() );
                    }
                }
                if( !bionics.empty() ) {
                    context_string = string_format( "    <color_red>%s %s</color>",
                                                    _( "Conflicts with installed:" ),
                                                    string_join( bionics, ", " ) );
                    can_select = false;
                } else if( !mut.threshreq.empty() ) {
                    bool c_has_threshreq = false;
                    for( const trait_id &c : mut.threshreq ) {
                        if( you.has_permanent_trait( c ) ) {
                            c_has_threshreq = true;
                            break;
                        }
                    }
                    if( !c_has_threshreq ) {
                        context_string = string_format( "    <color_red>%s ",
                                                        _( "Requires any of the following traits:" ) );
                        for( size_t idx = 0; idx + 1 < mut.threshreq.size(); idx++ ) {
                            context_string += mut.threshreq[idx]->name() + ", ";
                        }
                        context_string += mut.threshreq.back()->name() + "</color>";
                        can_select = false;
                    }
                }
            }

            options.push_back( {
                string_format( "%d:%s", i, trait.str() ),
                context_string.empty() ? label : label + context_string,
                can_select
            } );
            i++;
        }
    }
    return options;
}

void apply_genemill_treatment( Character &you, const trait_id &treatment, item_location selected )
{
    int rc = 0;
    if( you.has_permanent_trait( treatment ) ) {
        trait_id lastrevert = treatment;
        ccb::domains::character::remove_mutation( you, treatment );
        do {
            for( const trait_id &c : you.get_mutations( false, true ) ) {
                if( std::find( c->replacements.begin(), c->replacements.end(),
                               lastrevert ) != c->replacements.end() ) {
                    lastrevert = c;
                    ccb::domains::character::remove_mutation( you, c );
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

    if( you.has_permanent_trait( trait_ESPER_ADVANCEMENT_OKAY ) ) {
        ccb::domains::character::remove_mutation( you, trait_ESPER_ADVANCEMENT_OKAY );
    }
    if( you.has_permanent_trait( trait_ESPER_STARTER_ADVANCEMENT_OKAY ) ) {
        ccb::domains::character::remove_mutation( you, trait_ESPER_STARTER_ADVANCEMENT_OKAY );
    }
    you.set_mutation( trait_CANNOT_GAIN_PSIONICS );

    auto highest_id = std::max_element( you.body_state().mutation_category_level.begin(),
                                        you.body_state().mutation_category_level.end(),
                                        []( const std::pair<mutation_category_id, int> &p1,
    const std::pair<mutation_category_id, int> &p2 ) {
        return p1.second < p2.second;
    } );
    const mutation_category_trait &highest_mct = mutation_category_trait::get_category(
            highest_id->first );

    if( highest_id->first != mutation_category_CHIMERA &&
        ccb::domains::character::get_threshold_category( you ) != mutation_category_CHIMERA ) {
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
    if( selected->has_flag( flag_NANOFAB_TEMPLATE_SINGLE_USE ) ) {
        selected.remove_item();
    }
}

} // namespace

/**
 * GENEMILL: Like a Nanofab, but for your genes.
 * Used in aftershock, and maybe in other mods.
 */
void iexamine::genemill( Character &you, const tripoint_bub_ms & )
{
    std::vector<item_location> genetech;
    for( item_location &loc : you.all_items_loc() ) {
        if( loc->has_flag( flag_GENE_TECH ) ) {
            genetech.push_back( loc );
        }
    }
    if( genetech.empty() ) {
        ccb::sim::messages::push( you.world(), m_info, "%s",
                                  _( "You aren't carrying any genetic treatments." ) );
        return;
    }

    std::vector<trait_id> available_traits;
    std::map<int, item_location> item_map;
    std::vector<ccb::protocol::ChoiceOption> options =
        build_genemill_menu_options( you, genetech, available_traits, item_map );

    const int chosen_ret = ccb::internal::iexamine_split::query_menu_index(
                               you.world(), "iexamine::genemill", _( "Select Genetic Treatment" ),
                               std::move( options ), true );
    if( chosen_ret < 0 || static_cast<size_t>( chosen_ret ) >= available_traits.size() ) {
        return;
    }
    apply_genemill_treatment( you, available_traits.at( chosen_ret ), item_map[chosen_ret] );
}
