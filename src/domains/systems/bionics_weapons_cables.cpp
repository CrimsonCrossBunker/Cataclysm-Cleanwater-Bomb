#include "domains/character/bionics.h"
#include "domains/systems/systems_internal.h"

#include "domains/vehicles/radio_car_control.h"
#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/items/item_disposition.h"
#include "domains/character/bionic_world_effects.h"
#include "domains/character/character_action_guard.h"
#include "sim/world/world_session_hooks.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/combat/dispersion.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/items/flag.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

static const bionic_id bio_cqb( "bio_cqb" );
static const bionic_id bio_remote( "bio_remote" );
static const itype_id itype_remotevehcontrol( "remotevehcontrol" );
static const json_character_flag json_flag_BIONIC_GUN( "BIONIC_GUN" );
static const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );
static const json_character_flag json_flag_BIONIC_WEAPON( "BIONIC_WEAPON" );
static const material_id material_muscle( "muscle" );

void npc::discharge_cbm_weapon( bool fired, bool stow_real_weapon )
{
    if( !ccb::domains::character::is_using_bionic_weapon( *this ) ) {
        return;
    }

    item *pseudo_gun = get_wielded_item().get_item();
    if( pseudo_gun != nullptr ) {
        if( fired ) {
            ccb::domains::character::mod_power_level( *this,
                    -ccb::domains::items::get_gun_bionic_drain( *( pseudo_gun ) ) );
        }
    } else {
        debugmsg( "NPC tried to use a non-existent bionic gun with UID %d", body_state_.weapon_bionic_uid );
    }

    set_wielded_item( real_weapon );
    real_weapon = item();
    body_state_.weapon_bionic_uid = 0;

    item *real_weapon_ptr = get_wielded_item().get_item();
    if( stow_real_weapon && real_weapon_ptr != nullptr ) {
        stow_item( *real_weapon_ptr );
    }
}

void npc::deactivate_or_discharge_bionic_weapon( bool stow_real_weapon )
{
    if( !ccb::domains::character::is_using_bionic_weapon( *this ) ) {
        return;
    }

    std::optional<bionic *> bio_opt = find_bionic_by_uid( ccb::domains::character::get_weapon_bionic_uid( *this ) );
    if( !bio_opt ) {
        debugmsg( "NPC tried to use a non-existent gun bionic with UID %d", body_state_.weapon_bionic_uid );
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
    if( ccb::domains::character::is_using_bionic_weapon( *this ) ) {
        return;
    }
    const units::energy free_power = available_offensive_cbm_power();
    if( free_power <= 0_mJ ) {
        return;
    }

    int index = 0;
    bool found = false;
    for( bionic &i : *body_state_.my_bionics ) {
        if( i.id == cbm_id && !i.powered ) {
            found = true;
            break;
        }
        index += 1;
    }
    if( !found ) {
        return;
    }
    bionic &bio = ( *body_state_.my_bionics )[index];

    item_location weapon = get_wielded_item();
    const item &weap = weapon ? *weapon : null_item_reference();

    int ammo_count = weap.ammo_remaining( this );
    const units::energy ups_drain = ccb::domains::items::get_gun_ups_drain( weap );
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
                           ( rules.has_flag( ally_rule::use_silent ) && !ccb::domains::items::is_silent( cbm_weapon ) );
        if( is_player_ally() && not_allowed ) {
            return;
        }

        if( ccb::domains::character::evaluate_weapon( *this,
                weap ) < ccb::domains::character::evaluate_weapon( *this,  cbm_weapon ) ) {
            if( real_weapon.is_null() ) {
                // Prevent replacing real weapon when migrating saves
                real_weapon = weap;
            }
            set_wielded_item( cbm_weapon );
            body_state_.weapon_bionic_uid = bio.get_uid();
        }

    } else if( bio.info().has_flag( json_flag_BIONIC_WEAPON ) && !weap.has_flag( flag_NO_UNWIELD ) &&
               free_power > bio.info().power_activate ) {

        if( !bio.has_weapon() ) {
            debugmsg( "NPC tried to activate weapon bionic \"%s\" without fake_weapon",
                      bio.info().id.str() );
            return;
        }

        const item cbm_weapon = bio.get_weapon();

        if( ccb::domains::character::evaluate_weapon( *this,
                weap ) < ccb::domains::character::evaluate_weapon( *this,  cbm_weapon ) ) {
            if( is_armed() ) {
                stow_item( *weapon );
            }
            add_msg_if_player_sees( world(), pos_bub(), m_info, _( "%s activates their %s." ),
                                    disp_name(), bio.info().name );

            set_wielded_item( cbm_weapon );
            ccb::domains::character::mod_power_level( *this,  -bio.info().power_activate );
            bio.powered = true;
            body_state_.weapon_bionic_uid = bio.get_uid();
        }
    }
}

ret_val<void> ccb::domains::character::can_deactivate_bionic( const Character &char_self,  bionic &bio, bool eff_only )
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
        if( char_self.get_power_level() < bio.info().power_deactivate ) {
            return ret_val<void>::make_failure( _( "You don't have the power to deactivate your %s." ),
                                                bio.info().name );
        }
    }

    return ret_val<void>::make_success();
}

namespace
{
void announce_bionic_weapon_withdrawal( Character &who, const item &weapon )
{
    who.add_msg_if_player( _( "You withdraw your %s." ), weapon.tname() );
    if( who.world() == nullptr || who.world()->active_map_context() == nullptr ||
        who.world()->player_view() == nullptr ) {
        return;
    }
    const map &here = who.world()->current_map();
    if( who.world()->player_view()->sees( here, who.pos_bub( here ) ) ) {
        who.add_msg_if_npc( m_info,
                            who.get_gender() ? _( "<npcname> withdraws his %s." ) :
                            _( "<npcname> withdraws her %s." ),
                            weapon.tname() );
    }
}

bool item_matches_bionic_fuel_material( const item_location &it, const material_id &mat )
{
    if( it->ammo_remaining() && ccb::domains::items::first_ammo( *it ).made_of( mat ) ) {
        return true;
    }
    for( const item *cit : it->all_items_top() ) {
        if( cit->made_of( mat ) ) {
            return true;
        }
    }
    return false;
}
} // namespace

bool Character::deactivate_bionic( bionic &initial_bio, bool eff_only )
{
    const character_action_guard lifetime( *this, eff_only );
    if( !lifetime ) {
        return false;
    }
    if( !eff_only && world() != nullptr && world()->mp_hooks() != nullptr &&
        this == world()->primary_character() ) {
        if( const auto client = world()->mp_hooks()->client_deactivate_bionic( *world(), initial_bio ) ) {
            return *client;
        }
    }
    const safe_reference<Creature> character_reference = get_safe_reference();

    const auto can_deactivate = ccb::domains::character::can_deactivate_bionic( *this,  initial_bio, eff_only );
    body_state_.bio_flag_cache.clear();
    if( !can_deactivate.success() ) {
        if( !can_deactivate.str().empty() ) {
            add_msg_if_player( m_info, can_deactivate.str() );
        }
        return false;
    }

    std::optional<ccb::domains::character::pain_reaction_scope> pain_reaction;
    if( !eff_only && initial_bio.info().has_active_flag(
            json_character_flag( "POWERED_THERMAL_PAIN_RELIEF" ) ) ) {
        pain_reaction.emplace( *this );
    }

    // Just do the effect, no stat changing or messages
    if( !eff_only ) {
        //We can actually deactivate now, do deactivation-y things
        ccb::domains::character::mod_power_level( *this,  -initial_bio.info().power_deactivate );
        initial_bio.powered = false;
        add_msg_if_player( m_neutral, _( "You deactivate your %s." ), initial_bio.info().name );
    }

    // Deactivation effects go here

    const bionic_uid deactivation_uid = initial_bio.get_uid();
    const bionic_id deactivated_bionic_id = initial_bio.id;
    const units::energy deactivation_cost = initial_bio.info().power_deactivate;
    ccb::sim::scripting::domain_script_port( world() ).dispatch_native_hook( "on_bionic_deactivated", {
        { "character", this },
        { "bionic", ccb::sim::scripting::DomainCallbackId{ "bionic", deactivated_bionic_id.str() } },
        { "bionic_uid", static_cast<std::int64_t>( deactivation_uid ) },
        {
            "deactivation_cost_millijoules",
            units::to_millijoule( deactivation_cost )
        }
    } );
    if( !lifetime || !character_reference ) {
        return false;
    }
    const std::optional<bionic *> deactivated_bionic =
        find_bionic_by_uid( deactivation_uid );
    if( !deactivated_bionic ) {
        return true;
    }
    bionic &bio = **deactivated_bionic;

    if( bio.info().has_flag( json_flag_BIONIC_WEAPON ) ) {
        if( bio.get_uid() == ccb::domains::character::get_weapon_bionic_uid( *this ) ) {
            bio.set_weapon( *get_wielded_item() );
            announce_bionic_weapon_withdrawal( *this, inventory_.weapon );
            set_wielded_item( item() );
            body_state_.weapon_bionic_uid = 0;
            mind_.cached_info.erase( "weapon_value" );
        }
    } else if( bio.id == bio_cqb ) {
        progression_.martial_arts_data->selected_style_check();
    } else if( bio.id == bio_remote ) {
        if( world() != nullptr && world()->active_map_context() != nullptr ) {
            map &here = world()->current_map();
            if( get_remote_vehicle( *this, here ) != nullptr &&
                !ccb::domains::character::has_active_item( *this,  itype_remotevehcontrol ) ) {
                set_remote_vehicle( *this, here, nullptr );
            }
            if( radio_car_uses_bionic( *this, here, deactivation_uid ) ) {
                disconnect_radio_car( *this );
            }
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
        ccb::domains::character::invalidate_pseudo_items( *this );
        invalidate_crafting_inventory();
    }

    ccb::domains::character::notify_conditions_changed( *this );
    return true;
}

std::vector<bionic_id> ccb::domains::character::get_bionic_fueled_with_muscle(
    const Character &char_self )
{
    std::vector<bionic_id> bionics;

    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        for( const material_id &fuel : bid->fuel_opts ) {
            if( fuel == material_muscle ) {
                bionics.emplace_back( bid );
            }
        }
    }

    return bionics;
}

std::vector<bionic_id> ccb::domains::character::get_fueled_bionics( const Character &char_self )
{
    std::vector<bionic_id> bionics;
    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        if( !bid->fuel_opts.empty() ) {
            bionics.emplace_back( bid );
        }
    }
    return bionics;
}

bionic_id ccb::domains::character::get_remote_fueled_bionic( const Character &char_self )
{
    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        if( bid->is_remote_fueled ) {
            return bid;
        }
    }
    return bionic_id();
}

std::vector<item *> ccb::domains::character::get_bionic_fuels( Character &char_self,
        const bionic_id &bio )
{
    std::vector<item *> stored_fuels;

    for( item_location it : ccb::domains::character::top_items_loc( char_self ) ) {
        if( !it->has_flag( flag_BIONIC_FUEL_SOURCE ) ) {
            continue;
        }
        for( const material_id &mat : bio->fuel_opts ) {
            if( item_matches_bionic_fuel_material( it, mat ) ) {
                stored_fuels.emplace_back( it.get_item() );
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
    for( const item_location &cable : ccb::domains::character::cache_get_items_with( who,
            flag_CABLE_SPOOL ) ) {
        if( !ccb::domains::items::has_link_data( *( cable ) ) ||
            ccb::domains::items::link( *( cable ) ).source != supply ) {
            continue;
        }
        const int64_t uid = ccb::domains::items::link( *( cable ) ).s_item_uid;
        const bool complete = ccb::domains::items::link_has_states( *( cable ),  supply,
                              link_state::bio_cable );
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

std::vector<item *> ccb::domains::character::get_cable_ups( Character &char_self )
{
    return cable_power_sources( char_self, flag_IS_UPS, link_state::ups );
}

std::vector<item *> ccb::domains::character::get_cable_solar( Character &char_self )
{
    return cable_power_sources( char_self, flag_SOLARPACK_ON, link_state::solarpack );
}

std::vector<vehicle *> ccb::domains::character::get_cable_vehicle( const Character &char_self )
{
    std::vector<vehicle *> remote_vehicles;

    const std::vector<item_location> cables = ccb::domains::character::cache_get_items_with( char_self,
            flag_CABLE_SPOOL,
    []( const item_location & it ) {
        return ccb::domains::items::link_has_state( *( it ),  link_state::bio_cable ) &&
               ( ccb::domains::items::link_has_state( *( it ),  link_state::vehicle_battery ) ||
                 ccb::domains::items::link_has_state( *( it ),  link_state::vehicle_port ) );
    } );
    int n = cables.size();
    if( n == 0 ) {
        return remote_vehicles;
    }

    map *const here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr ) ?
                      &char_self.world()->current_map() : nullptr;

    for( const item_location &cable : cables ) {
        if( ccb::domains::items::link( *( cable ) ).t_veh ) {
            remote_vehicles.emplace_back( ccb::domains::items::link( *( cable ) ).t_veh.get() );
        } else if( here != nullptr ) {
            const optional_vpart_position vp = here->veh_at( ccb::domains::items::link( *
                                               ( cable ) ).t_abs_pos );
            if( vp ) {
                remote_vehicles.emplace_back( &vp->vehicle() );
            }
        }
    }

    return remote_vehicles;
}

bool ccb::domains::character::is_using_bionic_weapon( const Character &char_self )
{
    return !!ccb::domains::character::get_weapon_bionic_uid( char_self );
}

bionic_uid ccb::domains::character::get_weapon_bionic_uid( const Character &char_self )
{
    return char_self.body_state().weapon_bionic_uid;
}

float ccb::domains::character::bionic_armor_bonus( const Character &char_self,
        const bodypart_id &bp, const damage_type_id &dt )
{
    float result = 0.0f;
    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        const auto prot = bid->protec.find( bp.id() );
        if( prot != bid->protec.end() ) {
            result += prot->second.type_resist( dt );
        }
    }

    return result;
}

void ccb::domains::character::update_bionic_power_capacity( Character &char_self )
{
    char_self.body_state().max_power_level_cached = 0_kJ;
    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        char_self.body_state().max_power_level_cached += bid->capacity;
    }
    char_self.body_state().max_power_level_cached = clamp(
                char_self.body_state().max_power_level_cached, 0_kJ, units::energy::max() );

    char_self.set_power_level( char_self.get_power_level() );
}

void ccb::domains::character::force_bionic_deactivation( Character &char_self,  bionic &bio )
{
    const safe_reference<Creature> character_reference = char_self.get_safe_reference();
    const bionic_uid bio_uid = bio.get_uid();
    time_duration old_time = bio.incapacitated_time;
    bio.incapacitated_time = 0_turns;
    char_self.deactivate_bionic( bio, true );
    if( !character_reference ) {
        return;
    }
    const std::optional<bionic *> current_bio =
        char_self.find_bionic_by_uid( bio_uid );
    if( current_bio ) {
        ( **current_bio ).powered = false;
        ( **current_bio ).incapacitated_time = old_time;
    }
}

