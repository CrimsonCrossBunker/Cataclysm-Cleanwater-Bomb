#include "domains/iuse/iuse_actor.h"
#include "sim/world/choice_session.h"

#include <cstdint>

#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <stdexcept>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <utility>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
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
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iuse character has no bound WorldRuntime map context" );
}
} // namespace

static const skill_id skill_fabrication( "fabrication" );


void salvage_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "cost", cost );
    optional( obj, false, "moves_per_part", moves_per_part, 25 );
}

std::unique_ptr<iuse_actor> salvage_actor::clone() const
{
    return std::make_unique<salvage_actor>( *this );
}

bool salvage_actor::valid_activation_choices( const item_activation_choices &choices,
        const time_point & ) const
{
    return !choices.lumber && ( choices.salvage.has_value() != !choices.salvage_batch.empty() ) &&
           !choices.timer_seconds && !choices.radio &&
           choices.remote_vehicle_action.empty() && !choices.remote_vehicle_uid &&
           !choices.fire_target && !choices.fire_tinder;
}

bool salvage_actor::query_salvage_choices( Character &who, const item &tool,
        item_activation_choices &choices ) const
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    choices = {};
    const character_action_guard lifetime( who );
    map &here = target_map( who );
    const auto context = here.get_context_reference();
    item_location selected;
    {
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : who.all_items_loc() ) {
            if( cand && cand.get_item() != &tool && valid_to_cut_up( nullptr, *cand ) ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        for( const tripoint_bub_ms &pos : here.points_in_radius( who.pos_bub( here ), 1 ) ) {
            for( item &map_it : here.i_at( pos ) ) {
                if( &map_it != &tool && valid_to_cut_up( nullptr, map_it ) ) {
                    opts.push_back( { std::to_string( candidates.size() ), map_it.tname(), true } );
                    candidates.emplace_back( map_cursor( here, pos ), &map_it );
                }
            }
        }
        if( !candidates.empty() ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        here.world(),
                        ccb::protocol::ChoiceSpec::select_one(
                            "iuse_actor::salvage_target", _( "Cut up what?" ), std::move( opts ) ) );
            if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
                selected = candidates[*ans->selected_index];
            }
        }
    }
    if( !lifetime || !context || !selected || selected.get_item() == &tool ) {
        return false;
    }
    return confirm_salvage_choices( who, tool, { selected }, false, choices );
}

bool salvage_actor::confirm_salvage_choices( Character &who, const item &tool,
        const std::vector<item_location> &targets, bool bulk, item_activation_choices &choices ) const
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    choices = {};
    if( targets.empty() || ( !bulk && targets.size() != 1 ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    map &here = target_map( who );
    const auto context = here.get_context_reference();
    std::vector<salvage_selection> selected;
    bool theft = false;
    for( const item_location &target : targets ) {
        if( !target || target.get_item() == &tool ||
            !valid_to_cut_up( &who, *target ) || !lifetime || !context || !target ) {
            return false;
        }
        salvage_selection entry;
        entry.target = capture_item_source( who, target );
        entry.type = target->typeId();
        entry.allow_equipped = who.is_worn( *target ) || who.is_wielding( *target );
        entry.allow_theft = !target->is_owned_by( who, true );
        theft = theft || entry.allow_theft;
        selected.push_back( entry );
    }
    if( theft ) {
        const std::string prompt_msg =
            _( "Cutting these items may anger the people who own them, continue?" );
        const ccb::protocol::ChoiceAnswer *const theft_ans = ccb::sim::ChoiceSession::query_active(
                    here.world(),
                    ccb::protocol::ChoiceSpec::confirm( "iuse_actor::salvage_theft", prompt_msg ) );
        if( !theft_ans || theft_ans->cancelled || !theft_ans->confirmed ) {
            return false;
        }
    }
    if( !lifetime || !context ) {
        return false;
    }
    for( size_t i = 0; i < targets.size(); ++i ) {
        if( !targets[i] || targets[i]->typeId() != selected[i].type ||
            resolve_item_source( who, here, selected[i].target ) != targets[i] ) {
            return false;
        }
    }
    if( bulk ) {
        choices.salvage_batch = std::move( selected );
    } else {
        choices.salvage = selected.front();
    }
    return true;
}

std::optional<int> salvage_actor::use( Character *p, item &cutter, map *here,
                                       const tripoint_bub_ms &position ) const
{
    if( !p || !( p->world() != nullptr && p == &p->world()->player() ) || !here ) {
        return std::nullopt;
    }
    const auto source = cutter.get_safe_reference();
    item_activation_choices choices;
    if( !query_salvage_choices( *p, cutter, choices ) || !source ) {
        return std::nullopt;
    }
    return use_with_choices( p, cutter, here, position, choices );
}

std::optional<int> salvage_actor::use_with_choices( Character *p, item &cutter, map *here,
        const tripoint_bub_ms &, const item_activation_choices &choices ) const
{
    if( !p || !here || !valid_activation_choices( choices ) ) {
        return std::nullopt;
    }
    if( !choices.salvage_batch.empty() ) {
        if( p->mind().activity || !ccb::domains::character::has_morale_to_craft( *p ) ||
            choices.salvage_batch.size() > here->i_at( p->pos_bub() ).size() ) {
            return std::nullopt;
        }
        const item_location source = locate_cutting_tool( *p, cutter );
        if( !source || !source.held_by( *p ) ) {
            return std::nullopt;
        }
        std::set<int64_t> selected_ids;
        for( const salvage_selection &entry : choices.salvage_batch ) {
            // The native batch menu selects only top-level items on the work tile.
            if( entry.target.kind != "map" || entry.target.path.size() != 1 ||
                entry.target.position != p->pos_abs() ||
                !selected_ids.insert( entry.target.path.front() ).second ) {
                return std::nullopt;
            }
            const item_location target = resolve_item_source( *p, *here, entry.target, 0 );
            if( !target || target->typeId() != entry.type || !valid_to_cut_up( nullptr, *target ) ||
                ( !entry.allow_theft && !target->is_owned_by( *p, true ) ) ) {
                return std::nullopt;
            }
        }
        p->assign_activity( longsalvage_activity_actor( *p, source, choices.salvage_batch ) );
        // Starting a queue does not use the cutter. Each committed cut pays once.
        return 0;
    }
    const salvage_selection &selection = *choices.salvage;
    item_location selected = resolve_item_source( *p, *here, selection.target );
    if( !selected || selected->typeId() != selection.type || selected.get_item() == &cutter ||
        !valid_to_cut_up( nullptr, *selected ) ||
        ( !selection.allow_equipped && ( p->is_worn( *selected ) || p->is_wielding( *selected ) ) ) ||
        ( !selection.allow_theft && !selected->is_owned_by( *p, true ) ) ) {
        return std::nullopt;
    }
    const character_action_guard lifetime( *p );
    const auto context = here->get_context_reference();
    const auto tool = cutter.get_safe_reference();
    if( !selected->is_owned_by( *p, true ) && selected->get_owner() ) {
        ccb::sim::WorldRuntime *const world = p->world() != nullptr ? p->world() : here->world();
        if( world == nullptr ) {
            throw std::logic_error( "salvage_actor::use_with_choices requires bound WorldRuntime" );
        }
        ccb::domains::game::on_witness_theft( *world, *selected, *p );
    }
    if( !lifetime || !context || !tool || !selected ||
        resolve_item_source( *p, *here, selection.target ) != selected ||
        selected->typeId() != selection.type ) {
        return std::nullopt;
    }
    return try_to_cut_up( *p, cutter, selected, true );
}

std::optional<int> salvage_actor::try_to_cut_up( Character &p, item &cutter,
        item_location &cut, bool confirmed ) const
{
    const character_action_guard lifetime( p );
    const auto source = cutter.get_safe_reference();
    if( !cut || !valid_to_cut_up( confirmed ? nullptr : &p, *cut ) || !lifetime || !source || !cut ) {
        return std::nullopt;
    }
    if( &cutter == cut.get_item() ) {
        p.add_msg_if_player( m_info, _( "You can not cut the %s with itself." ), cutter.tname() );
        return std::nullopt;
    }
    const int charges = cost >= 0 ? cost : 1;
    return cut_up( p, cutter, cut ) ? std::make_optional( charges ) : std::nullopt;
}

// Helper to visit instances of all the sub-materials of an item.
static void visit_salvage_products( const item &it,
                                    const std::function<void( const item & )> &func )
{
    for( const auto &material : it.made_of() ) {
        if( const std::optional<itype_id> id = material.first->salvaged_into() ) {
            item exemplar( *id );
            func( exemplar );
        }
    }
}

static units::mass proportional_weight( const item &it, int material_portions )
{
    int total_portions = std::max( 1, it.type->mat_portion_total );
    return it.weight() * material_portions / total_portions;
}

// Helper to determine if there's enough of any material to even produce a result when cut up.
static bool can_produce_results( const item &it )
{
    for( const std::pair<const material_id, int> &mat : it.made_of() ) {
        if( const std::optional<itype_id> mat_id = mat.first->salvaged_into() ) {
            item material( *mat_id );
            if( material.count_by_charges() ) {
                material.charges = 1;
            }
            if( material.weight() <= proportional_weight( it, mat.second ) ) {
                return true;
            }
        }
    }
    return false;
}

int salvage_actor::time_to_cut_up( const item &it ) const
{
    units::mass total_material_weight;
    int num_materials = 0;
    visit_salvage_products( it, [&total_material_weight, &num_materials]( const item & exemplar ) {
        total_material_weight += exemplar.weight();
        num_materials += 1;
    } );
    if( num_materials == 0 ) {
        return 0;
    }
    units::mass average_material_weight = total_material_weight / num_materials;
    int count = it.weight() / average_material_weight;
    return moves_per_part * count;
}

// If p is a nullptr, it does not print messages or query for confirmation
// it here is the item that is a candidate for being cut up.
bool salvage_actor::valid_to_cut_up( const Character *const p, const item &it ) const
{
    // There must be some historical significance to these items.
    if( !ccb::domains::items::is_salvageable( it ) ) {
        if( p ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                      _( "Can't salvage anything from %s." ), it.tname() );
        }
        if( ccb::domains::items::is_disassemblable( it ) ) {
            if( p ) {
                ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                          _( "Try disassembling the %s instead." ), it.tname() );
            }
        }
        return false;
    }

    if( !it.empty() ) {
        if( p ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                      _( "Please empty the %s before cutting it up." ), it.tname() );
        }
        return false;
    }
    if( !can_produce_results( it ) ) {
        if( p ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                      _( "The %s is too small to salvage material from." ), it.tname() );
        }
        return false;
    }
    if( p ) {
        // Softer warnings at the end so we don't ask permission and then tell them no.
        if( &it == p->get_wielded_item().get_item() ) {
            const std::string prompt_msg = _( "You are wielding that, are you sure?" );
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        p->world(),
                        ccb::protocol::ChoiceSpec::confirm( "iuse_actor::salvage_wielded", prompt_msg ) );
            return ans && !ans->cancelled && ans->confirmed;
        } else if( p->is_worn( it ) ) {
            const std::string prompt_msg = _( "You're wearing that, are you sure?" );
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        p->world(),
                        ccb::protocol::ChoiceSpec::confirm( "iuse_actor::salvage_worn", prompt_msg ) );
            return ans && !ans->cancelled && ans->confirmed;
        }
    }

    return true;
}

// Find a recipe that can be used to craft item x. Searches craft and uncraft recipes
// Used only by salvage_actor::cut_up
static std::optional<recipe> find_uncraft_recipe( const item &x )
{
    auto is_valid_uncraft = [&x]( const recipe & curr ) -> bool {
        return !( curr.obsolete || curr.result() != x.typeId()
                  || curr.makes_amount() > 1 || curr.is_null() );
    };

    // Check uncraft first, then crafting recipes if none was found
    recipe uncraft = recipe_dictionary::get_uncraft( x.typeId() );
    if( is_valid_uncraft( uncraft ) ) {
        return uncraft;
    }

    auto iter = std::find_if( recipe_dict.begin(), recipe_dict.end(),
    [&]( const std::pair<const recipe_id, recipe> &curr ) {
        return is_valid_uncraft( curr.second );
    } );
    if( iter != recipe_dict.end() ) {
        return iter->second;
    }
    return std::nullopt;
}

std::map<itype_id, int> salvage_actor::salvage_results( item_location cut, double efficiency,
        const time_point &now )
{
    if( efficiency > 1.0 ) {
        debugmsg( "Salvaging for more materials than exists in item.  Salvage eff %f%% item %s",
                  efficiency * 100.0, cut.get_item()->tname() );
    }

    std::map<itype_id, int> salvage;
    std::map<material_id, units::mass> mat_to_weight;
    std::set<material_id> mat_set;
    for( const std::pair<const material_id, int> &mat : cut.get_item()->made_of() ) {
        mat_set.insert( mat.first );
    }


    auto distribute_uniformly = [&mat_to_weight]( const item & x, float num_adjusted ) -> void {
        for( const auto &type : x.made_of() )
        {
            mat_to_weight[type.first] += proportional_weight( x, type.second ) * num_adjusted;
        }
    };

    // efficiency is decreased every time the ingredients of a recipe have more mass than the output
    // num_adjusted represents the number of items and efficiency in one value
    std::function<void( item, float )> cut_up_component =
        [&salvage, &mat_set, &distribute_uniformly, &cut_up_component, now]
    ( const item & curr, float num_adjusted ) -> void {

        // If it is one of the basic components, add it into the list
        if( curr.type->is_basic_component() )
        {
            int num_actual = static_cast<int>( num_adjusted );
            salvage[curr.typeId()] += num_actual;
            return;
        }

        // Discard invalid component
        // Non-salvageable items are discarded even if made of appropriate material
        if( !ccb::domains::items::made_of_any( curr,  mat_set ) || !ccb::domains::items::is_salvageable( curr ) )
        {
            return;
        }

        // Items count by charges are not always smaller than base materials
        // Necessary for e.g. bones -> bone splinters
        if( curr.count_by_charges() )
        {
            distribute_uniformly( curr, num_adjusted );
            return;
        }

        // All intact components are also cut up and destroyed
        if( !curr.components.empty() )
        {
            for( const item_components::type_vector_pair &tvp : curr.components ) {
                for( const item &iter : tvp.second ) {
                    cut_up_component( iter, num_adjusted );
                }
            }
            return;
        }

        // Try to find an available recipe and "restore" its components
        std::optional<recipe> uncraft = find_uncraft_recipe( curr );
        if( uncraft )
        {
            const requirement_data requirements = uncraft->simple_requirements();

            units::mass ingredient_weight = 0_gram;
            for( const auto &altercomps : requirements.get_components() ) {
                if( !altercomps.empty() && altercomps.front().type ) {
                    ingredient_weight += altercomps.front().type->weight * altercomps.front().count;
                }
            }
            // We decrease efficiency so on avg no more mass is salvaged than the original item weighed
            num_adjusted *= std::min( 1.0f, static_cast<float>( curr.weight().value() )
                                      / static_cast<float>( ingredient_weight.value() ) );

            // Find default components set from recipe
            for( const auto &altercomps : requirements.get_components() ) {
                const item_comp &comp = altercomps.front();
                item next = item( comp.type, now );
                if( next.count_by_charges() ) {
                    next.charges = 1;
                }
                cut_up_component( next, num_adjusted * comp.count );
            }
        } else
        {
            // No recipe was found so we guess and distribute the weight uniformly.
            // This is imprecise but it can't be exploited as no recipe exists for the item
            distribute_uniformly( curr, num_adjusted );
        }
    };

    // Decompose the item into irreducible parts
    cut_up_component( *cut.get_item(), efficiency );

    // Add the uniformly distributed mass to the relevant salvage items
    for( const auto &iter : mat_to_weight ) {
        if( const std::optional<itype_id> id = iter.first->salvaged_into() ) {
            salvage[*id] += iter.second / id->obj().weight;
        }
    }

    return salvage;
}

namespace
{

void settle_salvaged_products( Character &p, map &here,
                               const character_action_guard &lifetime,
                               const safe_reference<map> &context,
                               const tripoint_abs_ms &origin, uint64_t generation,
                               item_location::type cut_type,
                               const tripoint_bub_ms &position,
                               std::vector<item_location> &products )
{
    for( item_location &product : products ) {
        if( !lifetime || !context || p.pos_abs() != origin ||
            p.mind().activity.identity_generation() != generation ) {
            break;
        }
        if( !product || product.where() != item_location::type::map ||
            product.pos_bub( here ) != position ) {
            continue;
        }
        if( cut_type == item_location::type::character &&
            !product->made_of( phase_id::LIQUID ) &&
            ccb::domains::character::can_pickWeight( p, *product, false ) &&
            p.can_pickVolume( *product ) && ( product->is_gun() ||
                                              !ccb::domains::items::is_irremovable( *product ) ) ) {
            ccb::domains::character::transfer_item_to_inventory( p, product, item( *product ) );
            if( !lifetime || !context || p.pos_abs() != origin ||
                p.mind().activity.identity_generation() != generation ) {
                break;
            }
            if( !product ) {
                continue;
            }
        }
        if( cut_type != item_location::type::character ) {
            if( const auto cargo = here.veh_at( position ).cargo(); cargo &&
                !ccb::domains::items::is_bucket_nonempty( *product ) &&
                cargo->vehicle().add_item( here, cargo->part(), *product ) ) {
                product.remove_item();
                continue;
            }
        }
        // This also invokes native drop actions, settling only the actual
        // quantity handled. A full tile keeps the staged remainder intact.
        ccb::domains::maps::transfer_item_or_charges( here, position, product, item( *product ), p );
    }
}

} // namespace

bool salvage_actor::cut_up( Character &p, item &cutter, item_location &cut ) const
{
    map &here = target_map( p );
    const character_action_guard lifetime( p );
    const auto context = here.get_context_reference();
    const auto tool = cutter.get_safe_reference();
    const itype_id cutter_type = cutter.typeId();
    const auto origin = p.pos_abs();
    const uint64_t generation = p.mind().activity.identity_generation();
    const item_source source = capture_item_source( p, cut );
    if( resolve_item_source( p, here, source ) != cut ) {
        return false;
    }
    item original( *cut );
    const auto unchanged = [&]() {
        return lifetime && context && tool && cutter.typeId() == cutter_type && !cutter.is_broken() &&
               ccb::domains::items::ammo_sufficient( cutter,  &p, "salvage" ) && p.pos_abs() == origin &&
               p.mind().activity.identity_generation() == generation && cut &&
               resolve_item_source( p, here, source ) == cut &&
               ccb::domains::items::same_snapshot( *cut, original );
    };

    // Retain native loss rolls and practice order. A practice hook may replace
    // the source or operator; it must not redirect the subsequent destruction.
    float efficiency = 1.0;
    const int entropy_threshold = std::max( 0,
                                            5 - static_cast<int>( round( p.get_skill_level( skill_fabrication ) ) ) );
    if( ccb::sim::random::range( p.world(),  1, 10 ) <= entropy_threshold ) {
        efficiency *= 0.9;
    }
    if( dice( p.world(),  3, 4 ) > p.get_dex() ) {
        efficiency *= 0.95;
    }
    efficiency *= std::pow( 0.8, original.damage_level() );
    p.practice( skill_fabrication, ccb::sim::random::range( p.world(),  0, 5 ), 1 );
    if( !unchanged() ) {
        return false;
    }
    const std::map<itype_id, int> salvage = salvage_results( cut, efficiency,
                                            calendar::now( p.world() ) );
    const item_location::type cut_type = cut.where();
    const tripoint_bub_ms position = cut.pos_bub( here );
    const bool filthy = original.is_filthy();
    const int part_cost = moves_per_part;
    p.add_msg_if_player( m_info, _( "You try to salvage materials from the %s." ), original.tname() );

    // Commit the complete yield before acquisition/drop callbacks. Each staged
    // item is a real world item, so interruption leaves the unhandled remainder
    // beside the source rather than destroying it or generating it twice.
    std::vector<item_location> products;
    for( const auto &[type, count] : salvage ) {
        item result( type, calendar::now( p.world() ) );
        int amount = count;
        if( amount <= 0 ) {
            p.add_msg_if_player( m_bad, _( "Could not salvage a %s." ), result.display_name() );
            continue;
        }
        p.mod_moves( -part_cost );
        if( result.count_by_charges() ) {
            result.charges = amount;
            amount = 1;
        }
        p.add_msg_if_player( m_good, n_gettext( "Salvaged %1$i %2$s.", "Salvaged %1$i %2$s.", amount ),
                             amount, result.display_name( amount ) );
        if( filthy ) {
            result.set_flag( flag_FILTHY );
        }
        for( int i = 0; i < amount; ++i ) {
            item &placed = ccb::domains::maps::add_item_unprocessed( here,  position, result );
            if( !placed.is_null() ) {
                products.emplace_back( map_cursor( here, position ), &placed );
            }
        }
    }
    // Wielded-item removal emits an event after clearing the original slot.
    // The committed products must already survive such an interruption.
    cut.remove_item();
    if( !lifetime || !context ) {
        return true;
    }
    remove_ammo( original, p );
    if( !lifetime || !context ) {
        return true;
    }
    p.calc_encumbrance();
    settle_salvaged_products( p, here, lifetime, context, origin, generation, cut_type,
                              position, products );
    return true;
}

