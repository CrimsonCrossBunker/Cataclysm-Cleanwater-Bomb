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
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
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

static const bionic_id bio_shock( "bio_shock" );
static const furn_str_id furn_f_translocator_buoy( "f_translocator_buoy" );


std::optional<int> iuse::change_eyes( Character *p, item *, const tripoint_bub_ms & )
{
    if( p != nullptr && p->world() != nullptr && p == &p->world()->player() ) {
        ccb::domains::character::customize_appearance( *(p),  customize_appearance_choice::EYES );
    }
    return std::nullopt;
}

std::optional<int> iuse::change_skin( Character *p, item *, const tripoint_bub_ms & )
{
    if( p != nullptr && p->world() != nullptr && p == &p->world()->player() ) {
        ccb::domains::character::customize_appearance( *(p),  customize_appearance_choice::SKIN );
    }
    return std::nullopt;
}

std::optional<int> iuse::scba_mask_activate( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p->has_item_with_flag( flag_SCBA_TANK_ON ) ) {
        p->add_msg_if_player( m_bad,
                              _( "You don't have an active air source." ), it->tname() );
    } else if( !ccb::domains::items::activation_success( *( it ),
               ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "You fail to adjust your damaged %s so it doesn't leak." ),
                              it->tname() );
        return std::nullopt;

    } else {
        p->add_msg_if_player(
            _( "You test the regulator and prep your %s for breathing.  Air is flowing." ), it->tname() );
        it->active = true;
        it->convert( itype_id( it->typeId().str() + "_scba_on" ), p );
    }

    return 0;
}

std::optional<int> iuse::scba_tank_activate( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p->has_item_with_flag( flag_SCBA ) ) {
        p->add_msg_if_player( m_bad,
                              _( "You don't have a regulator to attach to your %s." ), it->tname() );
    } else if( !ccb::domains::items::activation_success( *( it ),
               ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "The valve on your %s is stuck!" ),
                              it->tname() );
        return std::nullopt;

    } else {
        p->add_msg_if_player( _( "You open the valve on your %s." ), it->tname() );
        it->active = true;
        it->convert( itype_id( it->typeId().str() + "_on" ), p );
    }

    return 0;
}

std::optional<int> iuse::gasmask_activate( Character *p, item *it, const tripoint_bub_ms & )
{
    if( it->ammo_remaining( ) == 0 ) {
        p->add_msg_if_player( _( "Your %s doesn't have a filter." ), it->tname() );
    } else if( !ccb::domains::items::activation_success( *( it ),
               ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "You fail to adjust your damaged %s so it doesn't leak." ),
                              it->tname() );
        return std::nullopt;

    } else {
        p->add_msg_if_player( _( "You prepare your %s." ), it->tname() );
        it->active = true;
        it->set_var( "overwrite_env_resist", ccb::domains::items::get_base_env_resist_w_filter( *(it) ) );
    }

    return 0;
}

std::optional<int> iuse::papr_mask_activate( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p->has_item_with_flag( flag_PAPR_BLOWER ) ) {
        p->add_msg_if_player( m_bad,
                              _( "You don't have an active PAPR blower unit so the %s fails to function." ), it->tname() );
    } else if( !ccb::domains::items::activation_success( *( it ),
               ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "You fail to adjust your damaged %s so it doesn't leak." ),
                              it->tname() );
        return std::nullopt;

    } else {
        p->add_msg_if_player( _( "You prepare your %s." ), it->tname() );
        it->active = true;
        it->set_var( "overwrite_env_resist", ccb::domains::items::get_base_env_resist_w_filter( *(it) ) );
    }

    return 0;
}

std::optional<int> iuse::gasmask( Character *p, item *it, const tripoint_bub_ms &pos )
{
    map &here = target_map( p );

    if( p && p->is_worn( *it ) ) {
        if( ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
            // In case if failed the previous tick.
            it->set_var( "overwrite_env_resist", ccb::domains::items::get_base_env_resist_w_filter( *(it) ) );
        } else {
            p->add_msg_if_player( m_bad, _( "Your damaged %s is leaking." ), it->tname() );
            it->set_var( "overwrite_env_resist", 0 );
            return std::nullopt;
        }

        // calculate amount of absorbed gas per filter charge
        const field &gasfield = here.field_at( pos );
        for( const auto &dfield : gasfield ) {
            const field_entry &entry = dfield.second;
            int gas_abs_factor = to_turns<int>( entry.get_field_type()->gas_absorption_factor );
            // Not set, skip this field
            if( gas_abs_factor == 0 ) {
                continue;
            }
            const field_intensity_level &int_level = entry.get_intensity_level();
            // 6000 is the amount of "gas absorbed" charges in a full 100 capacity gas mask cartridge.
            // factor/concentration gives an amount of seconds the cartidge is expected to last in current conditions.
            /// 6000/that is the amount of "gas absorbed" charges to tick up every second in order to reach that number.
            float gas_absorbed = 6000 / ( static_cast<float>( gas_abs_factor ) / static_cast<float>
                                          ( int_level.concentration ) );
            add_msg_debug( debugmode::DF_IUSE, "Absorbing %g/60 from field: 6000 / (%d * %d)", gas_absorbed,
                           gas_abs_factor, int_level.concentration );
            if( gas_absorbed > 0 ) {
                it->set_var( "gas_absorbed", it->get_var( "gas_absorbed", 0 ) + gas_absorbed );
            }
        }
        if( it->get_var( "gas_absorbed", 0 ) >= 60 ) {
            ccb::domains::items::ammo_consume( *it, 1, here, pos, p );
            it->set_var( "gas_absorbed", 0 );
            if( it->ammo_remaining( ) < 10 ) {
                p->add_msg_player_or_npc(
                    m_bad,
                    _( "Your %s is getting hard to breathe in!" ),
                    _( "<npcname>'s gas mask is getting hard to breathe in!" )
                    , it->tname() );
            }
        }
        if( it->ammo_remaining( ) == 0 ) {
            p->add_msg_player_or_npc(
                m_bad,
                _( "Your %s requires new filters!" ),
                _( "<npcname> needs new gas mask filters!" )
                , it->tname() );
        }
    }

    if( it->ammo_remaining( ) == 0 ) {
        it->set_var( "overwrite_env_resist", 0 );
        it->active = false;
    }

    return 0;
}

std::optional<int> iuse::papr_mask( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p && p->is_worn( *it ) ) {
        if( ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
            // In case if failed the previous tick.
            it->set_var( "overwrite_env_resist", ccb::domains::items::get_base_env_resist_w_filter( *(it) ) );
        } else {
            p->add_msg_if_player( m_bad, _( "Your damaged %s is leaking." ), it->tname() );
            it->set_var( "overwrite_env_resist", 0 );
            return std::nullopt;
        }
        if( p && !p->has_item_with_flag( flag_PAPR_BLOWER ) ) {
            p->add_msg_if_player( m_bad, _( "Your PAPR system stops working!" ) );
            it->set_var( "overwrite_env_resist", 0 );
            it->active = false;
        }
    }
    return 0;
}

std::optional<int> iuse::papr_blower( Character *p, item *it, const tripoint_bub_ms &pos )
{
    map &here = target_map( p );
    // calculate amount of absorbed gas per filter charge
    const field &gasfield = here.field_at( pos );
    for( const auto &dfield : gasfield ) {
        const field_entry &entry = dfield.second;
        int gas_abs_factor = to_turns<int>( entry.get_field_type()->gas_absorption_factor );
        // Not set, skip this field
        if( gas_abs_factor == 0 ) {
            continue;
        }
        const field_intensity_level &int_level = entry.get_intensity_level();
        // 6000 is the amount of "gas absorbed" charges in a full 100 capacity gas mask cartridge.
        // factor/concentration gives an amount of seconds the cartidge is expected to last in current conditions.
        /// 6000/that is the amount of "gas absorbed" charges to tick up every second in order to reach that number.
        float gas_absorbed = 6000 / ( static_cast<float>( gas_abs_factor ) / static_cast<float>
                                      ( int_level.concentration ) );
        add_msg_debug( debugmode::DF_IUSE, "Absorbing %g/60 from field: 6000 / (%d * %d)", gas_absorbed,
                       gas_abs_factor, int_level.concentration );
        if( gas_absorbed > 0 ) {
            it->set_var( "gas_absorbed", it->get_var( "gas_absorbed", 0 ) + gas_absorbed );
        }
    }
    if( it->get_var( "gas_absorbed", 0 ) >= 60 ) {
        ccb::domains::items::ammo_consume_in_pocket( *(it),  "papr_blower_filter", 1, here, pos );
        it->set_var( "gas_absorbed", 0 );
        if( ccb::domains::items::ammo_remaining_in_pocket( *(it),  "papr_blower_filter" ) < 10 ) {
            p->add_msg_player_or_npc(
                m_bad,
                _( "Your %s is struggling to filter gas!" ),
                _( "<npcname>'s PAPR blower is struggling to filter gas!" )
                , it->tname() );
        }
    }
    if( ccb::domains::items::ammo_remaining_in_pocket( *(it),  "papr_blower_filter" ) == 0 ) {
        p->add_msg_player_or_npc(
            m_bad,
            _( "Your %s requires new filters!" ),
            _( "<npcname> needs new PAPR blower filters!" )
            , it->tname() );
        it->deactivate();
    }
    return 0;
}

std::optional<int> iuse::scba_mask( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p && p->is_worn( *it ) ) {
        if( p && !p->has_item_with_flag( flag_SCBA_TANK_ON ) ) {
            it->active = false;
            it->type->transform_into.value().transform( p, *it, true );
            p->add_msg_if_player( m_bad, _( "Air has stopped flowing into your %s!" ), it->tname() );
        }
    }
    return 0;
}

std::optional<int> iuse::ehandcuffs_tick( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( target_map( p ).has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos.xy() ) ) {
        it->unset_flag( flag_NO_UNWIELD );
        ccb::domains::items::ammo_unset( *(it) );
        it->active = false;
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_good,
                                  _( "%s automatically turned off!" ), it->tname() );
        return 0;
    }

    if( !p ) {
        // Active but not in use. Deactivate
        sounds::sound( it != nullptr ? it->runtime_state().world : nullptr, pos, 2,
                       sounds::sound_t::combat, "Click.", true, "tools", "handcuffs" );
        it->unset_flag( flag_NO_UNWIELD );
        it->active = false;
        return 0;
    }

    if( it->charges == 0 ) {
        sounds::sound( p->world(), pos, 2, sounds::sound_t::combat, "Click.", true, "tools",
                       "handcuffs" );
        it->unset_flag( flag_NO_UNWIELD );
        it->active = false;

        if( p ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_good,
                                      _( "%s on your wrists opened!" ), it->tname() );
        }

        return 0;
    }

    if( ccb::domains::character::has_active_bionic( *(p),  bio_shock ) && p->get_power_level() >= bio_shock->power_trigger &&
        ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  5 ) ) {
        ccb::domains::character::mod_power_level( *(p),  -bio_shock->power_trigger );

        it->unset_flag( flag_NO_UNWIELD );
        it->charges = 0;
        it->active = false;
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_good,
                                  _( "The %s crackle with electricity from your bionic, then come off your hands!" ),
                                  it->tname() );

        return 0;
    }

    if( calendar::once_every( p != nullptr ? p->world() : nullptr, 1_minutes ) ) {
        sounds::sound( p->world(), pos, 10, sounds::sound_t::alarm, _( "a police siren, whoop WHOOP" ),
                       true, "environment", "police_siren" );
    }

    const point_bub_ms p2( it->get_var( "HANDCUFFS_X", 0 ), it->get_var( "HANDCUFFS_Y", 0 ) );

    if( ( it->ammo_remaining( p ) > it->type->maximum_charges() - 1000 ) &&
        ( p2.x() != pos.x() || p2.y() != pos.y() ) ) {

        if( p->is_elec_immune() ) {
            if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  10 ) ) {
                ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_good,
                                          _( "The cuffs try to shock you, but you're protected from electricity." ) );
            }
        } else {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_bad,
                                      _( "Ouch, the cuffs shock you!" ) );

            p->apply_damage( nullptr, bodypart_id( "arm_l" ),
                             ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  0, 2 ) );
            p->apply_damage( nullptr, bodypart_id( "arm_r" ),
                             ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  0, 2 ) );
            p->mod_pain( ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  2, 5 ) );

        }

        it->charges -= 50;
        if( it->charges < 1 ) {
            it->charges = 1;
        }

        it->set_var( "HANDCUFFS_X", pos.x() );
        it->set_var( "HANDCUFFS_Y", pos.y() );

        return 0;

    }

    return 0;
}

std::optional<int> iuse::ehandcuffs( Character *const p, item *it, const tripoint_bub_ms & )
{
    const ccb::sim::WorldRuntime *const world = p != nullptr ? p->world() : nullptr;
    if( it->active ) {
        ccb::sim::messages::push(
            world, _( "The %s are clamped tightly on your wrists.  You can't take them off." ),
            it->tname() );
    } else {
        ccb::sim::messages::push( world, _( "The %s have discharged and can be taken off." ),
                                  it->tname() );
    }

    return 1;
}

std::optional<int> iuse::afs_translocator( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        return std::nullopt;
    }

    map &here = target_map( p );
    const ccb::protocol::ChoiceAnswer *const dest_ans = ccb::sim::ChoiceSession::query_active(
        p != nullptr ? p->world() : nullptr,
        ccb::protocol::ChoiceSpec::target_coord( "iuse::afs_translocator", _( "Create buoy where?" ) ) );
    if( !dest_ans || dest_ans->cancelled || !dest_ans->target_coord ) {
        return std::nullopt;
    }

    tripoint_bub_ms dest = here.get_bub( tripoint_abs_ms(
        dest_ans->target_coord->x, dest_ans->target_coord->y, dest_ans->target_coord->z ) );

    p->mod_moves( -to_moves<int>( 2_seconds ) );

    if( here.impassable( dest ) || here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, dest ) ||
        here.has_furn( dest ) ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                  _( "The %s, emits a short angry beep." ), it->tname() );
        return std::nullopt;
    } else {
        here.furn_set( dest, furn_f_translocator_buoy );
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                  _( "Space warps momentarily as the %s is created." ),
                                  furn_f_translocator_buoy.obj().name() );
        return  1;
    }
}

std::optional<int> iuse::foodperson_voice( Character *p, item *, const tripoint_bub_ms &pos )
{
    if( calendar::once_every( p != nullptr ? p->world() : nullptr, 1_minutes ) ) {
        const SpeechBubble &speech = get_speech( "foodperson_mask",
                                     ( p != nullptr ? p->world() : nullptr ) );
        sounds::sound( p != nullptr ? p->world() : nullptr, pos, speech.volume,
                       sounds::sound_t::alarm, speech.text.translated(), true, "speech",
                       "foodperson_mask" );
    }
    return 0;
}

std::optional<int> iuse::foodperson( Character *p, item *it, const tripoint_bub_ms & )
{
    // Prevent crash if battery was somehow removed.
    if( !ccb::domains::items::magazine_current( *(it) ) ) {
        return std::nullopt;
    }

    time_duration shift = time_duration::from_turns( ccb::domains::items::magazine_current( *(it) )->ammo_remaining( ) *
        it->type->tool->turns_per_charge );

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_info, _( "Your HUD of your %s remains dark." ),
                              it->tname() );
        return std::nullopt;
    }

    p->add_msg_if_player( m_info, _( "Your HUD lights-up: \"Your shift ends in %s\"." ),
                          to_string( ( p != nullptr ? p->world() : nullptr ), shift ) );
    return 0;
}

std::optional<int> iuse::measure_resonance( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        p->add_msg_if_player( m_info, _( "The device doesn't have enough power to function!" ) );
        return std::nullopt;
    }

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "The %s display remains blank." ), it->tname() );
        return std::nullopt;
    }

    // Get a list of resonant artifacts to show the player.
    std::vector<ccb::protocol::ChoiceOption> scan_options;
    std::vector<item_location> artifacts;
    for( const item_location &item_loc : p->all_items_loc() ) {
        const item *tested_item = item_loc.get_item();
        if( !ccb::domains::items::get_proc_enchantments( *(tested_item) ).empty() ) {
            // We've found an item with an enchantment. This doesn't guarantee it is an artifact! Prune the list to only items with resonance
            bool is_resonant_artifact = false;
            for( enchant_cache &maybe_artifact : ccb::domains::items::get_proc_enchantments( *(tested_item) ) ) {
                if( maybe_artifact.get_value_add( enchant_vals::mod::ARTIFACT_RESONANCE ) ) {
                    // Found an artifact with resonance!
                    is_resonant_artifact = true;
                }
            }
            if( is_resonant_artifact ) {
                scan_options.push_back( {
                    std::to_string( artifacts.size() ), item_loc.get_item()->tname(), true
                } );
                artifacts.emplace_back( item_loc );
            }
        }
    }

    if( artifacts.empty() ) {
        p->add_msg_if_player(
            m_info,
            _( "The device indicates none of the items on your person resonate with registered nether phenomena." ) );
        // Explicitly no cost for passive detection
        return std::nullopt;
    }
    const std::string scan_title =
        _( "The device found these items have resonant properties.\nChoose one to scan." );
    const ccb::protocol::ChoiceAnswer *const scan_ans = ccb::sim::ChoiceSession::query_active(
        p != nullptr ? p->world() : nullptr,
        ccb::protocol::ChoiceSpec::select_one(
            "iuse::measure_resonance_select", scan_title, std::move( scan_options ) ) );
    const int choice = ( scan_ans && !scan_ans->cancelled && scan_ans->selected_index )
                       ? *scan_ans->selected_index : -1;

    if( choice < 0 || static_cast<size_t>( choice ) >= artifacts.size() ) {
        // Player exited menu. No cost, return early.
        return std::nullopt;
    }

    int actual_resonance = 0;
    // Add up the resonance of all the enchantments on the selected item to get the item's total resonance
    for( enchant_cache &this_ench : ccb::domains::items::get_proc_enchantments( *(artifacts.at( choice ).get_item()) ) ) {
        actual_resonance += this_ench.get_value_add( enchant_vals::mod::ARTIFACT_RESONANCE );
    }
    // Random 15% +- on the detection, no freebies here.
    int resonance_offset_low = 0.85 * actual_resonance;
    int resonance_offset_high = 1.15 * actual_resonance;
    int detected_resonance = ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),
                             resonance_offset_low, resonance_offset_high );
    // Different messages for different resonance levels? Dangerous resonance levels are in suffer::from_artifact_resonance
    p->add_msg_if_player(
        m_info, _( "Detected resonance approximately equal to %i units." ), detected_resonance );

    ccb::domains::items::consume_tool_uses( *( it ),  1, target_map( p ), p->pos_bub(), p );
    p->mod_moves( -to_moves<int>( 2_minutes ) );


    return 0;
}

std::optional<int> iuse::change_outfit( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !( p->world() != nullptr &&
           p->world()->controls() != nullptr ? p->world()->controls()->controlled(
               *p ) : p->has_native_player_control() ) ) {
        debugmsg( "NPC %s tried to swap outfit", p->get_name() );
        return std::nullopt;
    }

    p->assign_activity( outfit_swap_actor( item_location{*p, it} ) );

    // Deleting the item we activated is handled in outfit_swap_actor::finish
    return std::nullopt;
}

