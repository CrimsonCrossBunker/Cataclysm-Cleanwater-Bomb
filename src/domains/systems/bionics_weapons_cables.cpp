#include "bionics.h"
#include "domains/systems/systems_internal.h"

#include "radio_car_control.h"
#include <flat_set.h>
#include <magic.h>
#include <translation.h>
#include <type_id.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <forward_list>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "ballistics.h"
#include "bionics.h"
#include "bionic_activation.h"
#include "item_disposition.h"
#include "bionic_water_activity.h"
#include "bionic_world_effects.h"
#include "character_action_guard.h"
#include "mp_inventory_activity.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "color.h"
#include "condition.h"
#include "coordinates.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "dispersion.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "generic_factory.h"
#include "handle_liquid.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "json.h"
#include "lua_platform_content.h"
#include "lua_platform_hooks.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "teleport.h"
#include "translations.h"
#include "units.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"

static const bionic_id bio_cqb( "bio_cqb" );
static const bionic_id bio_remote( "bio_remote" );
static const itype_id itype_remotevehcontrol( "remotevehcontrol" );
static const json_character_flag json_flag_BIONIC_GUN( "BIONIC_GUN" );
static const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );
static const json_character_flag json_flag_BIONIC_WEAPON( "BIONIC_WEAPON" );
static const material_id material_muscle( "muscle" );

void npc::discharge_cbm_weapon( bool fired, bool stow_real_weapon )
{
    if( !is_using_bionic_weapon() ) {
        return;
    }

    item *pseudo_gun = get_wielded_item().get_item();
    if( pseudo_gun != nullptr ) {
        if( fired ) {
            mod_power_level( -pseudo_gun->get_gun_bionic_drain() );
        }
    } else {
        debugmsg( "NPC tried to use a non-existent bionic gun with UID %d", weapon_bionic_uid );
    }

    set_wielded_item( real_weapon );
    real_weapon = item();
    weapon_bionic_uid = 0;

    item *real_weapon_ptr = get_wielded_item().get_item();
    if( stow_real_weapon && real_weapon_ptr != nullptr ) {
        stow_item( *real_weapon_ptr );
    }
}

void npc::deactivate_or_discharge_bionic_weapon( bool stow_real_weapon )
{
    if( !is_using_bionic_weapon() ) {
        return;
    }

    std::optional<bionic *> bio_opt = find_bionic_by_uid( get_weapon_bionic_uid() );
    if( !bio_opt ) {
        debugmsg( "NPC tried to use a non-existent gun bionic with UID %d", weapon_bionic_uid );
        return;
    }

    bionic &bio = **bio_opt;

    if( bio.powered ) {
        deactivate_bionic( bio );
    } else {
        if( bio.info().has_flag( json_flag_BIONIC_GUN ) ) {
            discharge_cbm_weapon( false, stow_real_weapon );
        }
    }
}

void npc::check_or_use_weapon_cbm( const bionic_id &cbm_id )
{
    // if we're already using a bio_weapon, keep using it
    if( is_using_bionic_weapon() ) {
        return;
    }
    const units::energy free_power = available_offensive_cbm_power();
    if( free_power <= 0_mJ ) {
        return;
    }

    int index = 0;
    bool found = false;
    for( bionic &i : *my_bionics ) {
        if( i.id == cbm_id && !i.powered ) {
            found = true;
            break;
        }
        index += 1;
    }
    if( !found ) {
        return;
    }
    bionic &bio = ( *my_bionics )[index];

    item_location weapon = get_wielded_item();
    const item &weap = weapon ? *weapon : null_item_reference();

    int ammo_count = weap.ammo_remaining( this );
    const units::energy ups_drain = weap.get_gun_ups_drain();
    if( ups_drain > 0_kJ ) {
        ammo_count = units::from_kilojoule( static_cast<std::int64_t>( ammo_count ) ) / ups_drain;
    }

    // the weapon value from `weapon_value` may be different from `npc_attack_rating`
    // to avoid NPC infinitely switch weapon,
    // only use bionic weapon when the ammo of wielded gun has been used up
    bool ammo_used_up = !weap.is_gun() || ( ammo_count <= 0 && !can_reload_current() );
    if( !ammo_used_up ) {
        return;
    }

    if( bio.info().has_flag( json_flag_BIONIC_GUN ) ) {
        if( !bio.has_weapon() ) {
            debugmsg( "NPC tried to activate gun bionic \"%s\" without fake_weapon",
                      bio.info().id.str() );
            return;
        }

        const item cbm_weapon = bio.get_weapon();
        bool not_allowed = !rules.has_flag( ally_rule::use_guns ) ||
                           ( rules.has_flag( ally_rule::use_silent ) && !cbm_weapon.is_silent() );
        if( is_player_ally() && not_allowed ) {
            return;
        }

        if( evaluate_weapon( weap ) < evaluate_weapon( cbm_weapon ) ) {
            if( real_weapon.is_null() ) {
                // Prevent replacing real weapon when migrating saves
                real_weapon = weap;
            }
            set_wielded_item( cbm_weapon );
            weapon_bionic_uid = bio.get_uid();
        }

    } else if( bio.info().has_flag( json_flag_BIONIC_WEAPON ) && !weap.has_flag( flag_NO_UNWIELD ) &&
               free_power > bio.info().power_activate ) {

        if( !bio.has_weapon() ) {
            debugmsg( "NPC tried to activate weapon bionic \"%s\" without fake_weapon",
                      bio.info().id.str() );
            return;
        }

        const item cbm_weapon = bio.get_weapon();

        if( evaluate_weapon( weap ) < evaluate_weapon( cbm_weapon ) ) {
            if( is_armed() ) {
                stow_item( *weapon );
            }
            add_msg_if_player_sees( pos_bub(), m_info, _( "%s activates their %s." ),
                                    disp_name(), bio.info().name );

            set_wielded_item( cbm_weapon );
            mod_power_level( -bio.info().power_activate );
            bio.powered = true;
            weapon_bionic_uid = bio.get_uid();
        }
    }
}

ret_val<void> Character::can_deactivate_bionic( bionic &bio, bool eff_only ) const
{

    if( bio.incapacitated_time > 0_turns ) {
        return ret_val<void>::make_failure( _( "Your %s is shorting out and can't be deactivated." ),
                                            bio.info().name );
    }

    if( !eff_only ) {
        if( !bio.powered ) {
            // It's already off!
            return ret_val<void>::make_failure();
        }
        if( !bio.info().has_flag( json_flag_BIONIC_TOGGLED ) ) {
            // It's a fire-and-forget bionic, we can't turn it off but have to wait for
            //it to run out of charge
            return ret_val<void>::make_failure( _( "You can't deactivate your %s manually!" ),
                                                bio.info().name );
        }
        if( get_power_level() < bio.info().power_deactivate ) {
            return ret_val<void>::make_failure( _( "You don't have the power to deactivate your %s." ),
                                                bio.info().name );
        }
    }

    return ret_val<void>::make_success();
}

bool Character::deactivate_bionic( bionic &initial_bio, bool eff_only )
{
    const character_action_guard lifetime( *this, eff_only );
    if( !lifetime ) {
        return false;
    }
    if( !eff_only && is_avatar() ) {
        if( const auto client = cata_mp::client_deactivate_bionic( initial_bio ) ) {
            return *client;
        }
    }
    const safe_reference<Creature> character_reference = get_safe_reference();
    const map &here = get_map();

    const auto can_deactivate = can_deactivate_bionic( initial_bio, eff_only );
    bio_flag_cache.clear();
    if( !can_deactivate.success() ) {
        if( !can_deactivate.str().empty() ) {
            add_msg_if_player( m_info, can_deactivate.str() );
        }
        return false;
    }

    // Just do the effect, no stat changing or messages
    if( !eff_only ) {
        //We can actually deactivate now, do deactivation-y things
        mod_power_level( -initial_bio.info().power_deactivate );
        initial_bio.powered = false;
        add_msg_if_player( m_neutral, _( "You deactivate your %s." ), initial_bio.info().name );
    }

    // Deactivation effects go here

    const bionic_uid deactivation_uid = initial_bio.get_uid();
    const bionic_id deactivated_bionic_id = initial_bio.id;
    const units::energy deactivation_cost = initial_bio.info().power_deactivate;
    const std::vector<effect_on_condition_id> deactivation_eocs =
        deactivated_bionic_id->deactivated_eocs;
    for( const effect_on_condition_id &eoc : deactivation_eocs ) {
        dialogue d( get_talker_for( *this ), nullptr );
        eoc->activate_activation_only( d, "a bionic deactivation", "bionic being activated", "bionic" );
        Creature *live_creature = character_reference.get();
        Character *live_character = live_creature == nullptr ? nullptr :
                                    live_creature->as_character();
        if( !lifetime || live_character == nullptr ) {
            return false;
        }
        if( !live_character->find_bionic_by_uid( deactivation_uid ) ) {
            return true;
        }
    }
    cata::lua_platform::dispatch_native_hook( "on_bionic_deactivated", {
        { "character", this },
        { "bionic", cata::lua_platform::native_callback_id{ "bionic", deactivated_bionic_id.str() } },
        { "bionic_uid", static_cast<std::int64_t>( deactivation_uid ) },
        {
            "deactivation_cost_millijoules",
            units::to_millijoule( deactivation_cost )
        }
    } );
    Creature *live_creature = character_reference.get();
    Character *live_character = live_creature == nullptr ? nullptr :
                                live_creature->as_character();
    if( !lifetime || live_character == nullptr ) {
        return false;
    }
    const std::optional<bionic *> deactivated_bionic =
        live_character->find_bionic_by_uid( deactivation_uid );
    if( !deactivated_bionic ) {
        return true;
    }
    bionic &bio = **deactivated_bionic;

    if( bio.info().has_flag( json_flag_BIONIC_WEAPON ) ) {
        if( bio.get_uid() == get_weapon_bionic_uid() ) {
            bio.set_weapon( *get_wielded_item() );
            add_msg_if_player( _( "You withdraw your %s." ), weapon.tname() );
            if( get_player_view().sees( here, pos_bub( here ) ) ) {
                if( male ) {
                    add_msg_if_npc( m_info, _( "<npcname> withdraws his %s." ), weapon.tname() );
                } else {
                    add_msg_if_npc( m_info, _( "<npcname> withdraws her %s." ), weapon.tname() );
                }
            }
            set_wielded_item( item() );
            weapon_bionic_uid = 0;
            cached_info.erase( "weapon_value" );
        }
    } else if( bio.id == bio_cqb ) {
        martial_arts_data->selected_style_check();
    } else if( bio.id == bio_remote ) {
        if( get_remote_vehicle( *this, get_map() ) != nullptr &&
            !has_active_item( itype_remotevehcontrol ) ) {
            set_remote_vehicle( *this, get_map(), nullptr );
        }
        if( radio_car_uses_bionic( *this, get_map(), deactivation_uid ) ) {
            disconnect_radio_car( *this );
        }
    }

    const bool has_enchantments = !bio.id->enchantments.empty();
    const bool has_pseudo_items = bio.has_weapon() || !bio.info().passive_pseudo_items.empty() ||
                                  !bio.info().toggled_pseudo_items.empty();
    calc_encumbrance();
    if( !lifetime ) {
        return false;
    }
    if( has_enchantments ) {
        recalculate_enchantment_cache();
        if( !lifetime ) {
            return false;
        }
    }

    // Also reset crafting inventory cache if this bionic spawned a fake item
    if( has_pseudo_items ) {
        invalidate_pseudo_items();
        invalidate_crafting_inventory();
    }

    return true;
}

std::vector<bionic_id> Character::get_bionic_fueled_with_muscle() const
{
    std::vector<bionic_id> bionics;

    for( const bionic_id &bid : get_bionics() ) {
        for( const material_id &fuel : bid->fuel_opts ) {
            if( fuel == material_muscle ) {
                bionics.emplace_back( bid );
            }
        }
    }

    return bionics;
}

std::vector<bionic_id> Character::get_fueled_bionics() const
{
    std::vector<bionic_id> bionics;
    for( const bionic_id &bid : get_bionics() ) {
        if( !bid->fuel_opts.empty() ) {
            bionics.emplace_back( bid );
        }
    }
    return bionics;
}

bionic_id Character::get_remote_fueled_bionic() const
{
    for( const bionic_id &bid : get_bionics() ) {
        if( bid->is_remote_fueled ) {
            return bid;
        }
    }
    return bionic_id();
}

std::vector<item *> Character::get_bionic_fuels( const bionic_id &bio )
{
    std::vector<item *> stored_fuels;

    for( item_location it : top_items_loc() ) {
        if( !it->has_flag( flag_BIONIC_FUEL_SOURCE ) ) {
            continue;
        }
        for( const material_id &mat : bio->fuel_opts ) {
            if( it->ammo_remaining( ) && it->first_ammo().made_of( mat ) ) {
                // Ammo from magazines
                stored_fuels.emplace_back( it.get_item() );
            } else {
                for( item *cit : it->all_items_top() ) {
                    // Fuel from containers
                    if( cit->made_of( mat ) ) {
                        stored_fuels.emplace_back( it.get_item() );
                        break;
                    }
                }
            }
        }
    }

    return stored_fuels;
}

namespace
{
std::vector<item *> cable_power_sources( Character &who, const flag_id &flag, link_state supply )
{
    std::set<int64_t> attached;
    std::set<int64_t> connected;
    int legacy_connections = 0;
    for( const item_location &cable : who.cache_get_items_with( flag_CABLE_SPOOL ) ) {
        if( !cable->has_link_data() || cable->link().source != supply ) {
            continue;
        }
        const int64_t uid = cable->link().s_item_uid;
        const bool complete = cable->link_has_states( supply, link_state::bio_cable );
        if( uid > 0 ) {
            attached.insert( uid );
            if( complete ) {
                connected.insert( uid );
            }
        } else if( complete ) {
            ++legacy_connections;
        }
    }

    std::vector<item *> result;
    if( connected.empty() && legacy_connections == 0 ) {
        return result;
    }
    for( item_location device : who.all_items_loc() ) {
        if( !device || !device->has_flag( flag ) || device->get_var( "cable" ) != "plugged_in" ||
            ( supply == link_state::ups && !device->ammo_remaining() ) ) {
            continue;
        }
        const int64_t uid = device->uid().get_value();
        if( connected.count( uid ) &&
            ( supply != link_state::solarpack || who.is_worn( *device ) ) ) {
            result.push_back( device.get_item() );
        } else if( legacy_connections > 0 && !attached.count( uid ) ) {
            result.push_back( device.get_item() );
            --legacy_connections;
        }
    }
    return result;
}
} // namespace

std::vector<item *> Character::get_cable_ups()
{
    return cable_power_sources( *this, flag_IS_UPS, link_state::ups );
}

std::vector<item *> Character::get_cable_solar()
{
    return cable_power_sources( *this, flag_SOLARPACK_ON, link_state::solarpack );
}

std::vector<vehicle *> Character::get_cable_vehicle() const
{
    std::vector<vehicle *> remote_vehicles;

    const std::vector<item_location> cables = cache_get_items_with( flag_CABLE_SPOOL,
    []( const item_location & it ) {
        return it->link_has_state( link_state::bio_cable ) &&
               ( it->link_has_state( link_state::vehicle_battery ) ||
                 it->link_has_state( link_state::vehicle_port ) );
    } );
    int n = cables.size();
    if( n == 0 ) {
        return remote_vehicles;
    }

    map &here = get_map();

    for( const item_location &cable : cables ) {
        if( cable->link().t_veh ) {
            remote_vehicles.emplace_back( cable->link().t_veh.get() );
        } else {
            const optional_vpart_position vp = here.veh_at( cable->link().t_abs_pos );
            if( vp ) {
                remote_vehicles.emplace_back( &vp->vehicle() );
            }
        }
    }

    return remote_vehicles;
}

bool Character::is_using_bionic_weapon() const
{
    return !!get_weapon_bionic_uid();
}

bionic_uid Character::get_weapon_bionic_uid() const
{
    return weapon_bionic_uid;
}

float Character::bionic_armor_bonus( const bodypart_id &bp, const damage_type_id &dt ) const
{
    float result = 0.0f;
    for( const bionic_id &bid : get_bionics() ) {
        const auto prot = bid->protec.find( bp.id() );
        if( prot != bid->protec.end() ) {
            result += prot->second.type_resist( dt );
        }
    }

    return result;
}

void Character::update_bionic_power_capacity()
{
    max_power_level_cached = 0_kJ;
    for( const bionic_id &bid : get_bionics() ) {
        max_power_level_cached += bid->capacity;
    }
    max_power_level_cached = clamp( max_power_level_cached, 0_kJ, units::energy::max() );

    set_power_level( get_power_level() );
}

void Character::force_bionic_deactivation( bionic &bio )
{
    const safe_reference<Creature> character_reference = get_safe_reference();
    const bionic_uid bio_uid = bio.get_uid();
    time_duration old_time = bio.incapacitated_time;
    bio.incapacitated_time = 0_turns;
    deactivate_bionic( bio, true );
    Creature *live_creature = character_reference.get();
    Character *live_character = live_creature == nullptr ? nullptr :
                                live_creature->as_character();
    if( live_character == nullptr ) {
        return;
    }
    const std::optional<bionic *> current_bio =
        live_character->find_bionic_by_uid( bio_uid );
    if( current_bio ) {
        ( **current_bio ).powered = false;
        ( **current_bio ).incapacitated_time = old_time;
    }
}

