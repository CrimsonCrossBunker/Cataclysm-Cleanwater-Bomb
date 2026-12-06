#include "domains/combat/ranged.h"

#include "combat_internal.h"

#include "domains/map/map_viewpoint.h"
#include "domains/combat/ranged_actions.h"
#include "domains/combat/sling.h"
#include "domains/items/fault.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include "domains/systems/coordinates.h"
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/combat/dispersion.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "domains/systems/input_enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/combat/vfx_emit.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"

static const ammo_effect_str_id ammo_effect_ACT_ON_RANGED_HIT( "ACT_ON_RANGED_HIT" );
static const ammo_effect_str_id ammo_effect_BLACKPOWDER( "BLACKPOWDER" );
static const ammo_effect_str_id ammo_effect_BOUNCE( "BOUNCE" );
static const ammo_effect_str_id ammo_effect_CUSTOM_EXPLOSION( "CUSTOM_EXPLOSION" );
static const ammo_effect_str_id ammo_effect_EXPLOSIVE( "EXPLOSIVE" );
static const ammo_effect_str_id ammo_effect_IGNITE( "IGNITE" );
static const ammo_effect_str_id ammo_effect_LASER( "LASER" );
static const ammo_effect_str_id ammo_effect_LIGHTNING( "LIGHTNING" );
static const ammo_effect_str_id ammo_effect_LIQUID( "LIQUID" );
static const ammo_effect_str_id ammo_effect_PLASMA( "PLASMA" );
static const ammo_effect_str_id ammo_effect_SHOT( "SHOT" );
static const ammo_effect_str_id ammo_effect_WHIP( "WHIP" );
static const ammo_effect_str_id ammo_effect_WIDE( "WIDE" );
static const ammotype ammo_120mm( "120mm" );
static const ammotype ammo_12mm( "12mm" );
static const ammotype ammo_40x46mm( "40x46mm" );
static const ammotype ammo_40x53mm( "40x53mm" );
static const ammotype ammo_66mm( "66mm" );
static const ammotype ammo_84x246mm( "84x246mm" );
static const ammotype ammo_RPG_7( "RPG-7" );
static const ammotype ammo_arrow( "arrow" );
static const ammotype ammo_atgm( "atgm" );
static const ammotype ammo_atlatl( "atlatl" );
static const ammotype ammo_bolt( "bolt" );
static const ammotype ammo_bolt_ballista( "bolt_ballista" );
static const ammotype ammo_flammable( "flammable" );
static const ammotype ammo_homebrew_rocket( "homebrew_rocket" );
static const ammotype ammo_m235( "m235" );
static const ammotype ammo_metal_rail( "metal_rail" );
static const ammotype ammo_strange_arrow( "strange_arrow" );
static const character_modifier_id
character_modifier_ranged_dispersion_manip_mod( "ranged_dispersion_manip_mod" );
static const flag_id json_flag_FILTHY( "FILTHY" );
static const skill_id skill_archery( "archery" );
static const skill_id skill_dodge( "dodge" );
static const skill_id skill_driving( "driving" );
static const skill_id skill_gun( "gun" );
static const skill_id skill_swimming( "swimming" );
static const skill_id skill_throw( "throw" );

using ccb::internal::combat_split::get_default_aim_type;
using ccb::internal::combat_split::time_to_attack;

std::vector < aim_type > ccb::domains::character::get_aim_types( const Character &char_self,  const item &gun )
{
    std::vector < aim_type > aim_types { get_default_aim_type() };
    if( !gun.is_gun() ) {
        return aim_types;
    }
    int sight_dispersion = ccb::domains::character::most_accurate_aiming_method_limit( char_self,  gun );
    // Aiming thresholds are dependent on weapon sight dispersion, attempting to place thresholds
    // at 10%, 5% and 0% of the difference between MAX_RECOIL and sight dispersion.
    std::vector < int > thresholds = {
        static_cast < int >( ( ( MAX_RECOIL - sight_dispersion ) / 10.0 ) + sight_dispersion ),
        static_cast < int >( ( ( MAX_RECOIL - sight_dispersion ) / 40.0 ) + sight_dispersion ),
        static_cast < int >( sight_dispersion )
    };
    // Remove duplicate thresholds.
    std::vector < int >::iterator thresholds_it = std::adjacent_find( thresholds.begin(),
        thresholds.end() );
    while( thresholds_it != thresholds.end() ) {
        thresholds.erase( thresholds_it );
        thresholds_it = std::adjacent_find( thresholds.begin(), thresholds.end() );
    }
    thresholds_it = thresholds.begin();
    aim_types.push_back( aim_type { _( "Regular" ), "AIMED_SHOT", _( "[%c] to aim and fire." ),
                                    true, *thresholds_it } );
    ++thresholds_it;
    if( thresholds_it != thresholds.end() ) {
        aim_types.push_back( aim_type { _( "Careful" ), "CAREFUL_SHOT",
                                        _( "[%c] to take careful aim and fire." ), true,
                                        *thresholds_it } );
        ++thresholds_it;
    }
    if( thresholds_it != thresholds.end() ) {
        aim_types.push_back( aim_type { _( "Precise" ), "PRECISE_SHOT",
                                        _( "[%c] to take precise aim and fire." ), true,
                                        *thresholds_it } );
    }
    return aim_types;
}

namespace ccb::internal::combat_split
{
projectile make_gun_projectile( const item &gun, Character &guy )
{
    projectile proj;
    proj.speed  = 1000;
    proj.impact = ccb::domains::items::gun_damage( gun );
    proj.shot_impact = ccb::domains::items::gun_damage( gun,  true, true );

    proj.range = ccb::domains::items::gun_range( gun,  &guy );
    proj.proj_effects = ccb::domains::items::ammo_effects( gun );

    if( ccb::domains::items::has_ammo_data( gun ) && ccb::domains::items::ammo_data( gun )->phase == phase_id::LIQUID ) {
        proj.proj_effects.insert( ammo_effect_LIQUID );
    }

    auto &fx = proj.proj_effects;

    if( ( ccb::domains::items::has_ammo_data( gun ) && ccb::domains::items::ammo_data( gun )->phase == phase_id::LIQUID ) ||
        fx.count( ammo_effect_SHOT ) || fx.count( ammo_effect_BOUNCE ) ) {
        fx.insert( ammo_effect_WIDE );
    }

    if( ccb::domains::items::has_ammo( gun ) ) {
        const auto &ammo = ccb::domains::items::ammo_data( gun )->ammo;

        // Some projectiles have a chance of being recoverable
        bool recover = ccb::sim::random::ratio( guy.world(),  ammo->recovery_chance, 100 );

        if( recover && !fx.count( ammo_effect_IGNITE ) && !fx.count( ammo_effect_EXPLOSIVE ) ) {
            // Recover the actual round, including its damage, flags and label.
            // Recreating it from the type loses the state needed for restacking.
            item drop = ccb::domains::items::loaded_ammo( gun );
            drop.charges = 1;
            drop.active = fx.count( ammo_effect_ACT_ON_RANGED_HIT );
            proj.set_drop( drop );
        }

        proj.critical_multiplier = ammo->critical_multiplier;
        proj.count = ammo->count;
        proj.shot_spread = ammo->shot_spread * ccb::domains::items::gun_shot_spread_multiplier( gun );
        if( !ammo->drop.is_null() && ccb::sim::random::ratio( guy.world(),  ammo->drop_chance, 1.0 ) ) {
            item drop( ammo->drop );
            if( ammo->drop_active ) {
                drop.activate();
            }
            proj.set_drop( drop );
        }

        if( fx.count( ammo_effect_CUSTOM_EXPLOSION ) > 0 ) {
            proj.set_custom_explosion( ccb::domains::items::ammo_data( gun )->explosion );
        }
    }

    return proj;
}

int time_to_attack( const Character &p, const itype &firing )
{
    const skill_id &skill_used = firing.gun->skill_used;
    const time_info_t &info = skill_used->time_to_attack();

    const float reduction = info.time_reduction_per_level * p.get_skill_level( skill_used );
    const int time = static_cast < int >( round( info.base_time - reduction ) );

    const int ret = std::max( info.min_time, time );

    add_msg_debug( debugmode::DF_RANGED, "time to attack: %d", ret );

    return ret;
}
} // namespace ccb::internal::combat_split

int reload_and_shoot_time( const Character &p, const item_location &loc )
{
    int time = 0;
    if( loc ) {
        // At low stamina levels, firing starts getting slow.
        const item_location gun = p.get_wielded_item();
        int sta_percent = ( 100 * p.get_stamina() ) / p.get_stamina_max();
        time += ( sta_percent < 25 ) ? ( ( 25 - sta_percent ) * 2 ) : 0;
        item::reload_option opt = item::reload_option( &p, gun, loc,
            item::reload_option::POCKET_FALLBACK );
        time += opt.moves();
    }
    return time;
}

bool ready_ranged_ammo( Character &who, item &gun, const item_location &ammo )
{
    const int moves = reload_and_shoot_time( who, ammo );
    if( !ammo || !ccb::domains::items::reload( gun,  who, ammo, 1 ) ) {
        return false;
    }
    who.mod_moves( -moves );
    ccb::domains::character::burn_energy_arms( who,
            -ccb::domains::items::get_min_str( gun, who ) * static_cast < int >( 0.006f *
                    options_manager::get_option<int>( ( who.world() != nullptr ? who.world()->options() : nullptr ),
                            "PLAYER_MAX_STAMINA_BASE" ) ) );
    return true;
}

bool unload_ready_ranged_ammo( Character &who, item &gun )
{
    if( !gun.has_flag( flag_RELOAD_AND_SHOOT ) || !gun.ammo_remaining() ) {
        return false;
    }
    item ammo( gun.ammo_current(), calendar::now( who.world() ), gun.ammo_remaining() );
    if( gun.is_filthy() ) {
        ammo.set_flag( flag_FILTHY );
    }
    const int before = ammo.charges;
    const int cost = ccb::domains::character::item_reload_cost( who,  gun, ammo, before ) / 2;
    if( !ccb::domains::character::add_or_drop_with_msg( who,  ammo, before > 1 ) ) {
        return false;
    }
    who.mod_moves( -cost );
    gun.ammo_set( gun.ammo_current(), gun.ammo_remaining() - before );
    who.invalidate_weight_carried_cache();
    return true;
}

namespace ccb::internal::combat_split
{
void cycle_action( item &weap, const itype_id &ammo, map *here, const tripoint_bub_ms &pos )
{
    // eject casings and linkages in random direction avoiding walls using player position as fallback
    std::vector < tripoint_bub_ms > tiles = closest_points_first( pos, 1 );
    tiles.erase( tiles.begin() );
    tiles.erase( std::remove_if( tiles.begin(), tiles.end(), [&]( const tripoint_bub_ms & e ) {
        return !here->passable( e );
    } ), tiles.end() );
    tripoint_bub_ms eject{ tiles.empty() ? pos : random_entry( ( here != nullptr ? here->world() : nullptr ),  tiles ) };

    // for turrets try and drop casings or linkages directly to any CARGO part on the same tile
    const std::optional < vpart_reference > ovp_cargo = weap.has_flag( flag_VEHICLE )
        ? here->veh_at( pos ).cargo()
        : std::nullopt;

    item *brass_catcher = ccb::domains::items::gunmod_find_by_flag( weap,  flag_BRASS_CATCHER );
    if( !!ammo->ammo->casing ) {
        item casing = item( *ammo->ammo->casing );
        // blackpowder can gum up casings too
        if( ( *ammo->ammo ).ammo_effects.count( ammo_effect_BLACKPOWDER ) ) {
            casing.set_flag( json_flag_FILTHY );
        }
        if( weap.has_flag( flag_RELOAD_EJECT ) ) {
            ccb::domains::items::force_insert_item( weap,  casing.set_flag( flag_CASING ),
                                    pocket_type::MAGAZINE );
            weap.on_contents_changed();
        } else {
            if( brass_catcher && ccb::domains::items::can_contain( *(brass_catcher),  casing ).success() ) {
                brass_catcher->put_in( casing, pocket_type::CONTAINER );
            } else if( ovp_cargo ) {
                ovp_cargo->vehicle().add_item( *here, ovp_cargo->part(), casing );
            } else {
                here->add_item_or_charges( eject, casing );
            }

            // TODO: Refine critera to handle overlapping maps.
            if( here->is_reality_bubble() ) {
                sfx::play_variant_sound( here->world(), "fire_gun", "brass_eject",
                                         sfx::get_heard_volume( here->world(), eject ),
                                         sfx::get_heard_angle( here->world(), eject ) );
            }
        }
    }

    // some magazines also eject disintegrating linkages
    const item *mag = ccb::domains::items::magazine_current( weap );
    if( mag && mag->type->magazine->linkage ) {
        item linkage( *mag->type->magazine->linkage, calendar::now( here->world() ), 1 );
        if( !( brass_catcher &&
               brass_catcher->put_in( linkage, pocket_type::CONTAINER ).success() ) ) {
            if( ovp_cargo ) {
                ovp_cargo->items().insert( *here, linkage );
            } else {
                here->add_item_or_charges( eject, linkage );
            }
        }
    }
}

void make_gun_sound_effect( const Character &p, bool burst, item *weapon )
{
    const item::sound_data data = ccb::domains::items::gun_noise( *(weapon),  burst );
    if( data.volume > 0 ) {
        sounds::sound( p.world(), p.pos_bub(), data.volume, sounds::sound_t::combat,
                       data.sound.empty() ? _( "Bang!" ) : data.sound );
    }
    tname::segment_bitset segs( tname::unprefixed_tname );
    segs.set( tname::segments::CONTENTS, false );
    p.add_msg_if_player( _( "You shoot your %1$s.  %2$s" ), weapon->tname( 1, segs ),
                         uppercase_first_letter( data.sound ) );
}

// Muzzle flash: a brief point of light at the muzzle, nudged one tile toward the
// aim so the shot direction reads. Played for player, NPC and turret fire alike,
// but only when the muzzle tile is actually visible (so an off-screen shooter
// isn't given away), and suppressed for quiet weapons (silenced guns, air guns)
// and for non-firearms (bows/crossbows/thrown) which have no muzzle flash. The
// recipe (muzzle_flash) carries its own tiny screen shake.
void make_gun_flash_effect( const Character &p, const tripoint_bub_ms &target, item &gun )
{
    if( !options_manager::get_option<bool>( ( p.world() != nullptr ? p.world()->options() : nullptr ),
                                            "ANIMATIONS" ) ) {
        return;
    }
    // No flash from bows, crossbows, atlatls, slings, etc. — only chemical-propellant
    // firearms have a muzzle flash. gun_noise volume already folds in suppressors and
    // air guns, so a low value also covers silenced fire.
    const skill_id &skill = ccb::domains::items::gun_skill( gun );
    if( skill == skill_archery || skill == skill_throw ) {
        return;
    }
    // gun_noise() returns the *burst* noise when passed true; a single representative
    // shot is enough to decide whether there's a visible flash.
    constexpr int flash_loudness_threshold = 5;
    if( ccb::domains::items::gun_noise( gun,  false ).volume < flash_loudness_threshold ) {
        return;
    }
    // Only draw it where the player can see the muzzle; otherwise it would reveal a
    // hidden shooter's position.
    const tripoint_bub_ms muzzle = p.pos_bub();
    const map &here = p.active_map();
    const viewer *const player_view = p.world() != nullptr ? p.world()->player_view() : nullptr;
    if( player_view == nullptr || !player_view->sees( here, muzzle ) ) {
        return;
    }

    vfx_emit e;
    e.shape = vfx_shape::point;
    e.light = explosion_lights::muzzle_flash;
    // Nudge the point one tile toward the target so the flash sits at the barrel end
    // rather than dead-centre on the shooter, giving a sense of direction.
    e.origin = muzzle;
    if( target != muzzle ) {
        const std::vector < tripoint_bub_ms > path = line_to( muzzle, target );
        if( !path.empty() ) {
            e.origin = path.front();
        }
    }
    e.target = e.origin;
    explosion_handler::play_vfx( e, here );
}
} // namespace ccb::internal::combat_split

item::sound_data ccb::domains::items::gun_noise( const item &item_self,  const bool burst )
{
    if( !item_self.is_gun() ) {
        return { 0, "" };
    }

    int noise = item_self.type->gun->loudness;
    if( ccb::domains::items::has_ammo( item_self ) ) {
        noise += ccb::domains::items::ammo_data( item_self )->ammo->loudness;
    }
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        noise += mod->type->gunmod->loudness;
        noise *= mod->type->gunmod->loudness_multiplier;
    }

    noise = std::max( noise, 0 );

    const std::set < ammotype > &at = item_self.ammo_types();
    if( at.count( ammo_40x46mm ) || at.count( ammo_40x53mm ) ) {
        // Grenade launchers
        return { 8, _( "Thunk!" ) };

    } else if( at.count( ammo_12mm ) || at.count( ammo_metal_rail ) ) {
        // Railguns
        return { 24, _( "tz-CRACKck!" ) };

    } else if( at.count( ammo_flammable ) || at.count( ammo_66mm ) || at.count( ammo_120mm ) ||
               at.count( ammo_84x246mm ) || at.count( ammo_m235 ) || at.count( ammo_atgm ) ||
               at.count( ammo_RPG_7 ) || at.count( ammo_homebrew_rocket ) ) {
        // Rocket launchers and flamethrowers
        return { 4, _( "Fwoosh!" ) };
    } else if( at.count( ammo_arrow ) ) {
        return { noise, _( "whizz!" ) };
    } else if( at.count( ammo_strange_arrow ) ) {
        return { noise, _( "Crack!" ) };
    } else if( at.count( ammo_bolt ) || at.count( ammo_bolt_ballista ) ) {
        return { noise, _( "thonk!" ) };
    } else if( at.count( ammo_atlatl ) ) {
        return { noise, _( "swoosh!" ) };
    }

    auto fx = ccb::domains::items::ammo_effects( item_self );

    if( fx.count( ammo_effect_LASER ) || fx.count( ammo_effect_PLASMA ) ) {
        if( noise < 20 ) {
            return { noise, _( "Fzzt!" ) };
        } else if( noise < 40 ) {
            return { noise, _( "Pew!" ) };
        } else if( noise < 60 ) {
            return { noise, _( "Tsewww!" ) };
        } else {
            return { noise, _( "Kra-kow!" ) };
        }

    } else if( fx.count( ammo_effect_LIGHTNING ) ) {
        if( noise < 20 ) {
            return { noise, _( "Bzzt!" ) };
        } else if( noise < 40 ) {
            return { noise, _( "Bzap!" ) };
        } else if( noise < 60 ) {
            return { noise, _( "Bzaapp!" ) };
        } else {
            return { noise, _( "Kra-koom!" ) };
        }

    } else if( fx.count( ammo_effect_WHIP ) ) {
        return { noise, _( "Crack!" ) };

    } else if( fx.count( ammo_effect_LIQUID ) ) {
        return { noise, _( "Splash!" ) };

    } else if( noise > 0 ) {
        if( noise < 10 ) {
            return { noise, burst ? _( "Brrrip!" ) : _( "plink!" ) };
        } else if( noise < 150 ) {
            return { noise, burst ? _( "Brrrap!" ) : _( "bang!" ) };
        } else if( noise < 175 ) {
            return { noise, burst ? _( "P-p-p-pow!" ) : _( "blam!" ) };
        } else {
            return { noise, burst ? _( "Kaboom!" ) : _( "kerblam!" ) };
        }
    }

    return { 0, "" }; // silent weapons
}

static double dispersion_from_skill( double skill, double weapon_dispersion )
{
    if( skill >= MAX_SKILL ) {
        return 0.0;
    }
    double skill_shortfall = static_cast < double >( MAX_SKILL ) - skill;
    double dispersion_penalty = skill_shortfall;
    double skill_threshold = 5;
    if( skill >= skill_threshold ) {
        double post_threshold_skill_shortfall = static_cast < double >( MAX_SKILL ) - skill;
        // Lack of mastery multiplies the dispersion of the weapon.
        return dispersion_penalty + ( weapon_dispersion * post_threshold_skill_shortfall * 1.25 ) /
               ( static_cast < double >( MAX_SKILL ) - skill_threshold );
    }
    // Unskilled shooters suffer greater penalties, still scaling with weapon penalties.
    double pre_threshold_skill_shortfall = skill_threshold - skill;
    dispersion_penalty += weapon_dispersion *
                          ( 1.25 + pre_threshold_skill_shortfall / skill_threshold );

    return dispersion_penalty;
}

// utility functions for projectile_attack
dispersion_sources ccb::domains::character::get_weapon_dispersion( const Character &char_self,  const item &obj )
{
    int weapon_dispersion = ccb::domains::items::gun_dispersion( obj, char_self.world(), true, true );
    dispersion_sources dispersion( weapon_dispersion );
    dispersion.add_range( ccb::domains::character::ranged_dex_mod( char_self ) );

    dispersion.add_range( ccb::domains::character::get_modifier( char_self,  character_modifier_ranged_dispersion_manip_mod ) );

    if( char_self.is_driving() ) {
        // get volume of gun (or for auxiliary gunmods the parent gun)
        const item *parent = char_self.has_item( obj ) ? char_self.find_parent( obj ) : nullptr;
        const int vol = ( parent ? parent->volume() : obj.volume() ) / 250_ml;

        /** @EFFECT_DRIVING reduces the inaccuracy penalty when using guns whilst driving */
        dispersion.add_range( std::max( vol - char_self.get_skill_level( skill_driving ), 1.0f ) * 20 );
    }

    if( char_self.is_mounted() && char_self.get_steed_type() == steed_type::ANIMAL ) {
        const riding_config &config = get_riding_config();
        int mounted_penalty = std::max( 0,
                                        config.mounted_ranged_dispersion_penalty -
                                        static_cast < int >( char_self.get_skill_level( skill_swimming ) ) *
                                        config.ranged_dispersion_skill_reduction );
        if( char_self.has_proficiency( config.mounted_ranged_proficiency ) ) {
            mounted_penalty = std::max( 0,
                                        mounted_penalty - config.mounted_ranged_proficiency_bonus );
        }
        dispersion.add_range( mounted_penalty );
    }

    /** @EFFECT_GUN improves usage of accurate weapons and sights */
    double avgSkill = static_cast < double >( char_self.get_skill_level( skill_gun ) +
        char_self.get_skill_level( ccb::domains::items::gun_skill( obj ) ) ) / 2.0;
    avgSkill = std::min( avgSkill, static_cast < double >( MAX_SKILL ) );
    // If the value is affected by the accuracy of the firearm itself,
    // then beginners will rely heavily on high-precision weapons, while experts are not.
    // Obviously this is not true.
    // So use a constant instead.
    if( ccb::domains::items::gun_skill( obj ) == skill_archery ) {
        dispersion.add_range( dispersion_from_skill( avgSkill,
                450 / options_manager::get_option<float>( ( char_self.world() != nullptr ?
                        char_self.world()->options() : nullptr ),
                        "GUN_DISPERSION_DIVIDER" ) ) );
    } else {
        dispersion.add_range( dispersion_from_skill( avgSkill,
                300 / options_manager::get_option<float>( ( char_self.world() != nullptr ?
                        char_self.world()->options() : nullptr ),
                        "GUN_DISPERSION_DIVIDER" ) ) );
    }

    float disperation_mod = char_self.enchantment_cache->modify_value(
                                enchant_vals::mod::WEAPON_DISPERSION,
                                1.0f );
    if( disperation_mod != 1.0f ) {
        dispersion.add_multiplier( disperation_mod );
    }

    // Range is effectively four times longer when shooting unflagged/flagged guns underwater/out of water.
    if( char_self.is_underwater() != obj.has_flag( flag_UNDERWATER_GUN ) ) {
        // Adding dispersion for additional debuff
        dispersion.add_range( 150 );
        dispersion.add_multiplier( 4 );
    }

    return dispersion;
}

double ccb::domains::character::gun_value( const Character &char_self,  const item &weap, int ammo )
{
    // TODO: Mods
    // TODO: Allow using a specified type of ammo rather than default or current
    if( !weap.type->gun ) {
        return 0.0;
    }

    if( ammo <= 0 || !char_self.meets_requirements( weap ) ) {
        return 0.0;
    }

    const islot_gun &gun = *weap.type->gun;
    itype_id ammo_type = itype_id::NULL_ID();
    if( !weap.ammo_current().is_null() ) {
        ammo_type = weap.ammo_current();
    } else if( ccb::domains::items::magazine_current( weap ) ) {
        ammo_type = ccb::domains::items::common_ammo_default( weap );
    } else if( weap.is_magazine() ) {
        ammo_type = weap.ammo_default();
    } else if( !ccb::domains::items::magazine_default( weap ).is_null() ) {
        ammo_type = item( ccb::domains::items::magazine_default( weap ) ).ammo_default();
    }
    const itype *def_ammo_i = !ammo_type.is_null() ?
                              item::find_type( ammo_type ) :
                              nullptr;

    damage_instance gun_damage = ccb::domains::items::gun_damage( weap );
    item tmp = weap;
    if( tmp.is_magazine() || ccb::domains::items::magazine_current( tmp ) || ccb::domains::items::magazine_default( tmp ) ) {
        tmp.ammo_set( ammo_type );
    }
    int total_dispersion = ccb::domains::character::get_weapon_dispersion( char_self,  tmp ).max() + ccb::domains::items::sight_dispersion( tmp,  char_self ).second;

    if( def_ammo_i != nullptr && def_ammo_i->ammo ) {
        const islot_ammo &def_ammo = *def_ammo_i->ammo;
        gun_damage.add( def_ammo.damage );
        total_dispersion += def_ammo.dispersion;
    }

    float damage_factor = gun_damage.total_damage();
    if( damage_factor > 0 && !gun_damage.empty() ) {
        // TODO: Multiple damage types
        damage_factor += 0.5f * gun_damage.damage_units.front().res_pen;
    }

    int move_cost = time_to_attack( char_self, *weap.type );
    if( gun.clip != 0 && gun.clip < 10 ) {
        // TODO: RELOAD_ONE should get a penalty here
        int reload_cost = gun.reload_time + ccb::domains::character::encumb( char_self,  bodypart_id( "hand_l" ) ) + ccb::domains::character::encumb( char_self, 
                              bodypart_id( "hand_r" ) );
        reload_cost /= gun.clip;
        move_cost += reload_cost;
    }

    // "Medium range" below means 9 tiles, "short range" means 4
    // Those are guarantees (assuming maximum time spent aiming)
    static const std::vector < std::pair < float, float>> dispersion_thresholds = {{
            // Headshots all the time
            { 0.0f, 5.0f },
            // Critical at medium range
            { 100.0f, 4.5f },
            // Critical at short range or good hit at medium
            { 200.0f, 3.5f },
            // OK hits at medium
            { 300.0f, 3.0f },
            // Point blank headshots
            { 450.0f, 2.5f },
            // OK hits at short
            { 700.0f, 1.5f },
            // Glances at medium, criticals at point blank
            { 1000.0f, 1.0f },
            // Nothing guaranteed, pure gamble
            { 2000.0f, 0.1f },
        }
    };

    static const std::vector < std::pair < float, float>> move_cost_thresholds = {{
            { 10.0f, 4.0f },
            { 25.0f, 3.0f },
            { 100.0f, 1.0f },
            { 500.0f, 0.5f },
        }
    };

    float move_cost_factor = multi_lerp( move_cost_thresholds, move_cost );

    // Penalty for dodging in melee makes the gun unusable in melee
    // Until NPCs get proper kiting, at least
    int melee_penalty = weap.volume() / 250_ml - char_self.get_skill_level( skill_dodge );
    if( melee_penalty <= 0 ) {
        // Dispersion matters less if you can just use the gun in melee
        total_dispersion = std::min < int > ( total_dispersion / move_cost_factor, total_dispersion );
    }

    float dispersion_factor = multi_lerp( dispersion_thresholds, total_dispersion );

    float damage_and_accuracy = damage_factor * dispersion_factor;

    // TODO: Some better approximation of the ability to keep on shooting
    static const std::vector < std::pair < float, float>> capacity_thresholds = {{
            { 1.0f, 0.5f },
            { 5.0f, 1.0f },
            { 10.0f, 1.5f },
            { 20.0f, 2.0f },
            { 50.0f, 3.0f },
        }
    };

    // How much until reload
    float capacity = gun.clip > 0 ? std::min < float > ( gun.clip, ammo ) : ammo;
    // How much until dry and a new weapon is needed
    capacity += std::min < float > ( 1.0, ammo / 20.0 );
    double capacity_factor = multi_lerp( capacity_thresholds, capacity );

    double gun_value = damage_and_accuracy * capacity_factor;

    add_msg_debug( debugmode::DF_RANGED,
                   "%s as gun: %.1f total, %.1f dispersion, %.1f damage, %.1f capacity",
                   weap.type->get_id().str(), gun_value, dispersion_factor, damage_factor,
                   capacity_factor );
    return std::max( 0.0, gun_value );
}

