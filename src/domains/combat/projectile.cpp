#include "domains/combat/projectile.h"

#include "domains/systems/compatibility.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include <algorithm>
#include <memory>
#include <string>

#include "domains/items/ammo_effect.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "item.h"
#include "sim/world/world_runtime.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_health_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_world_ops.h"

static const field_type_str_id field_fd_foamcrete( "fd_foamcrete" );

static const ter_str_id ter_t_foamcrete_floor( "t_foamcrete_floor" );
static const ter_str_id ter_t_foamcrete_wall( "t_foamcrete_wall" );

projectile::projectile() :
    critical_multiplier( 2.0 ), drop( nullptr ), custom_explosion( nullptr )
{ }

projectile::~projectile() = default;

projectile::projectile( projectile && ) noexcept( set_is_noexcept ) = default;

projectile::projectile( const projectile &other )
{
    *this = other;
}

projectile &projectile::operator=( const projectile &other )
{
    if( this == &other ) {
        return *this;
    }
    impact = other.impact;
    speed = other.speed;
    range = other.range;
    count = other.count;
    multishot = other.multishot;
    shot_spread = other.shot_spread;
    shot_impact = other.shot_impact;
    proj_effects = other.proj_effects;
    critical_multiplier = other.critical_multiplier;
    set_drop( other.get_drop() );
    set_custom_explosion( other.get_custom_explosion() );

    return *this;
}

const item &projectile::get_drop() const
{
    if( drop != nullptr ) {
        return *drop;
    }

    static const item null_drop;
    return null_drop;
}

void projectile::set_drop( const item &it )
{
    if( it.is_null() ) {
        unset_drop();
    } else {
        drop = std::make_unique<item>( it );
    }
}

void projectile::set_drop( item &&it )
{
    if( it.is_null() ) {
        unset_drop();
    } else {
        drop = std::make_unique<item>( std::move( it ) );
    }
}

void projectile::unset_drop()
{
    drop.reset( nullptr );
}

const explosion_data &projectile::get_custom_explosion() const
{
    if( custom_explosion != nullptr ) {
        return *custom_explosion;
    }

    static const explosion_data null_explosion{};
    return null_explosion;
}

void projectile::set_custom_explosion( const explosion_data &ex )
{
    custom_explosion = std::make_unique<explosion_data>( ex );
}

void projectile::unset_custom_explosion()
{
    custom_explosion.reset();
}

static void foamcrete_build( map &here, const tripoint_bub_ms &p )
{
    if( !( ter_t_foamcrete_wall.is_valid() && ter_t_foamcrete_floor.is_valid() &&
           field_fd_foamcrete.is_valid() ) ) {
        debugmsg( "Foamcrete terrains or fields are missing" );
        return;
    }

    if( here.has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR, p ) ) {
        for( const tripoint_bub_ms &ep : here.points_in_radius( p, 1 ) ) {
            if( here.has_flag_ter( ter_furn_flag::TFLAG_SUPPORTS_ROOF, ep ) ) {
                here.ter_set( p, ter_t_foamcrete_floor );
                here.add_field( p, field_fd_foamcrete, 1 );
                return;
            }
        }
        ccb::sim::messages::push( here.world(),  m_bad,
                                  _( "The foamcrete falls without a wall to anchor against." ) );
    } else if( here.get_field_intensity( p, field_fd_foamcrete ) >= 2 ) {
        ccb::domains::maps::bash( here,  p, 9001, false, true, false );
        here.ter_set( p, ter_t_foamcrete_wall );
    } else {
        here.add_field( p, field_fd_foamcrete, 1 );
    }
}

namespace
{
bool tile_has_fire( const map &here, const tripoint_bub_ms &pt )
{
    for( const auto &fd : here.field_at( pt ) ) {
        if( fd.first->has_fire ) {
            return true;
        }
    }
    return false;
}

void apply_single_aoe_field_effect( map &here, Character &player_character, Creature *const source,
                                    const tripoint_bub_ms &p, const aoe_field_effect &aoe )
{
    for( const tripoint_bub_ms &pt : points_in_radius_circ( p, aoe.radius, aoe.radius_z ) ) {
        if( !ccb::sim::random::ratio( player_character.world(), aoe.chance, 100 ) ) {
            continue;
        }
        if( aoe.check_passable && !here.passable( pt ) ) {
            continue;
        }
        here.add_field( pt, aoe.field_type, ccb::sim::random::range( player_character.world(),
                        aoe.intensity_min, aoe.intensity_max ), 0_turns,
                        true, effect_source( source ) );
        if( ccb::domains::character::has_unfulfilled_pyromania( player_character ) &&
            tile_has_fire( here, pt ) ) {
            ccb::domains::character::fulfill_pyromania_sees( player_character, here, pt, "" );
        }
    }
}

void apply_single_aoe_creature_effect( map &here, Character &player_character, Creature *const source,
                                       const tripoint_bub_ms &p, const aoe_effect &eff )
{
    for( Creature *const cr : ccb::domains::maps::get_creatures_in_radius_circ( here, p, eff.radius ) ) {
        if( eff.all_bp ) {
            for( const bodypart_id &bp : cr->get_all_body_parts() ) {
                cr->add_effect( effect_source( source ), eff.effect, eff.duration, bp,
                                false, ccb::sim::random::range( player_character.world(), eff.intensity_min,
                                        eff.intensity_max ) );
            }
            continue;
        }
        const int hits = ccb::sim::random::range( player_character.world(), eff.hits_amount.first,
                         eff.hits_amount.second );
        for( int i = 0; i < hits; ++i ) {
            cr->add_effect( effect_source( source ), eff.effect, eff.duration, cr->random_body_part( true ),
                            false, ccb::sim::random::range( player_character.world(), eff.intensity_min,
                                    eff.intensity_max ) );
        }
    }
}

void apply_single_ammo_effect( ccb::sim::WorldRuntime *const wr, map &here,
                               Character &player_character,
                               const safe_reference<Creature> &source_ref, Creature *const source,
                               const tripoint_bub_ms &p, const ammo_effect &ae,
                               const int dealt_damage )
{
    Creature *( *live_ptr )( Creature *, const safe_reference<Creature> & ) =
    []( Creature *candidate, const safe_reference<Creature> &ref ) -> Creature * {
        return ( candidate != nullptr && ref && !candidate->is_dead_state() ) ? candidate : nullptr;
    };

    for( const aoe_field_effect &aoe : ae.aoe_field_types ) {
        apply_single_aoe_field_effect( here, player_character, live_ptr( source, source_ref ), p, aoe );
    }
    for( const aoe_effect &eff : ae.aoe_effects ) {
        apply_single_aoe_creature_effect( here, player_character, live_ptr( source, source_ref ), p, eff );
    }
    if( ae.aoe_explosion_data.power > 0 ) {
        explosion_handler::explosion( live_ptr( source, source_ref ), &here, p, ae.aoe_explosion_data );
    }
    if( ae.do_flashbang ) {
        explosion_handler::flashbang( *wr, p );
    }
    if( ae.do_emp_blast ) {
        explosion_handler::emp_blast( *wr, p );
    }
    if( ae.foamcrete_build ) {
        foamcrete_build( here, p );
    }

    Creature *const impact_target =
        wr->creatures() != nullptr ? wr->creatures()->creature_at( p ) : nullptr;
    const safe_reference<Creature> impact_target_ref =
        impact_target != nullptr ? impact_target->get_safe_reference() : safe_reference<Creature> {};
    ccb::sim::scripting::active_domain_script_port( wr ).invoke_ammo_effect_handler(
        ae.id.str(), live_ptr( source, source_ref ),
        ( impact_target != nullptr && impact_target_ref && !impact_target->is_dead_state() ) ?
        impact_target : nullptr,
        ccb::sim::scripting::to_domain_point3( p ), dealt_damage );

    if( !ae.always_cast_spell && dealt_damage <= 0 ) {
        return;
    }
    for( const fake_spell &f_spell : ae.spell_data ) {
        const spell ammo_spell = f_spell.get_spell();
        if( Creature *const live_source = live_ptr( source, source_ref ) ) {
            ammo_spell.cast_all_effects( *live_source, p );
            if( live_ptr( source, source_ref ) != nullptr ) {
                ammo_spell.make_sound( p, *source );
            }
        } else {
            ammo_spell.cast_all_effects( wr, p );
            ammo_spell.make_sound( wr, p, ammo_spell.sound_volume( player_character ) );
        }
    }
}
} // namespace

void apply_ammo_effects( const ccb::sim::WorldRuntime *const world, Creature *source,
                         const tripoint_bub_ms &p, const std::set<ammo_effect_str_id> &effects,
                         const int dealt_damage )
{
    ccb::sim::WorldRuntime *const source_wr =
        world != nullptr ? const_cast<ccb::sim::WorldRuntime *>( world ) :
        ( ( source != nullptr && source->world() != nullptr ) ? source->world() : nullptr );
    if( source_wr == nullptr || source_wr->active_map_context() == nullptr ) {
        return;
    }
    map &here = source_wr->current_map();
    ccb::sim::WorldRuntime *const wr = here.world() != nullptr ? here.world() : source_wr;
    Character &player_character = wr->player();
    const safe_reference<Creature> source_ref =
        source != nullptr ? source->get_safe_reference() : safe_reference<Creature> {};

    for( const ammo_effect_str_id &ae_str : effects ) {
        const ammo_effect ae = ae_str.obj();
        if( ccb::sim::random::ratio( player_character.world(), ae.trigger_chance, 100 ) &&
            effects.count( ae.id ) > 0 ) {
            apply_single_ammo_effect( wr, here, player_character, source_ref, source, p, ae, dealt_damage );
        }
    }
}

int max_aoe_size( const std::set<ammo_effect_str_id> &tags )
{
    int aoe_size = 0;
    for( const ammo_effect &aed : ammo_effects::get_all() ) {
        if( tags.count( aed.id ) > 0 ) {
            for( const aoe_field_effect &ammo_aoe_effect : aed.aoe_field_types ) {
                aoe_size = std::max( aoe_size, ammo_aoe_effect.size ) ;
            }
        }
    }
    return aoe_size;
}

void multi_projectile_hit_message( const ccb::sim::WorldRuntime *const world, Creature *critter,
                                   int hit_count, int damage_taken,
                                   const std::string &projectile_name )
{
    const ccb::sim::WorldRuntime *const wr =
        world != nullptr ? world : ( critter != nullptr ? critter->world() : nullptr );
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return;
    }
    const map &here = wr->current_map();

    if( hit_count > 0 &&
        ( here.world() != nullptr ? here.world()->player() : wr->player() ).sees(
            here, *critter ) ) {
        std::string damage_description = ( damage_taken > 0 ) ?
                                         string_format( _( "dealing %d damage" ), damage_taken ) :
                                         _( "but they deal no damage" );
        critter->report_multi_projectile_hit( hit_count, projectile_name, damage_description );
    }
}
