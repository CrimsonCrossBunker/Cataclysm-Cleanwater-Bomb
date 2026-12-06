#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
namespace
{
map &target_map( const Creature *who )
{
    cata_assert( who != nullptr && who->world() != nullptr &&
                 who->world()->active_map_context() != nullptr );
    return who->world()->current_map();
}
} // namespace

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_electric( "electric" );
static const efftype_id effect_eyebot_assisted( "eyebot_assisted" );
static const efftype_id effect_eyebot_depleted( "eyebot_depleted" );
static const itype_id itype_badge_deputy( "badge_deputy" );
static const itype_id itype_badge_detective( "badge_detective" );
static const itype_id itype_badge_marshal( "badge_marshal" );
static const itype_id itype_badge_swat( "badge_swat" );
static const itype_id itype_e_handcuffs( "e_handcuffs" );
static const itype_id itype_processor( "processor" );
static const mtype_id mon_turret_searchlight( "mon_turret_searchlight" );
static const trait_id trait_PROF_FED( "PROF_FED" );
static const trait_id trait_PROF_PD_DET( "PROF_PD_DET" );
static const trait_id trait_PROF_POLICE( "PROF_POLICE" );
static const trait_id trait_PROF_SWAT( "PROF_SWAT" );

// shared utility functions
static bool within_visual_range( monster *z, int max_range )
{
    const map &here = target_map( z );
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );

    Character &player_character = rt->player();
    return !( rl_dist( z->pos_abs(), player_character.pos_abs() ) > max_range ||
              !z->sees( here, player_character ) );
}

bool mattack::photograph( monster *z )
{
    map &here = target_map( z );

    if( !within_visual_range( z, 6 ) ) {
        return false;
    }

    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    const item_location weapon = player_character.get_wielded_item();
    // Badges should NOT be swappable between roles.
    // Hence separate checking.
    // If you are in fact listed as a police officer
    if( player_character.has_trait( trait_PROF_POLICE ) ) {
        // And you're wearing your badge
        if( player_character.is_wearing( itype_badge_deputy ) ) {
            if( ccb::sim::random::chance( player_character.world(),  3 ) ) {
                ccb::sim::messages::push( player_character.world(),  m_info,
                                          _( "The %s flashes a LED and departs.  Human officer on scene." ),
                                          z->name() );
                z->no_corpse_quiet = true;
                z->no_extra_death_drops = true;
                z->die( &here, nullptr );
                return false;
            } else {
                ccb::sim::messages::push( player_character.world(),  m_info,
                                          _( "The %s acknowledges you as an officer responding, but hangs around to watch." ),
                                          z->name() );
                ccb::sim::messages::push( player_character.world(),  m_info,
                                          _( "Probably some now-obsolete Internal Affairs subroutine…" ) );
                return true;
            }
        }
    }

    if( player_character.has_trait( trait_PROF_PD_DET ) ) {
        // And you have your shield on
        if( player_character.is_wearing( itype_badge_detective ) ) {
            if( ccb::sim::random::chance( player_character.world(),  4 ) ) {
                ccb::sim::messages::push( player_character.world(),  m_info,
                                          _( "The %s flashes a LED and departs.  Human officer on scene." ),
                                          z->name() );
                z->no_corpse_quiet = true;
                z->no_extra_death_drops = true;
                z->die( &here, nullptr );
                return false;
            } else {
                ccb::sim::messages::push( player_character.world(),  m_info,
                                          _( "The %s acknowledges you as an officer responding, but hangs around to watch." ),
                                          z->name() );
                ccb::sim::messages::push( player_character.world(),  m_info,
                                          _( "Ops used to do that in case you needed backup…" ) );
                return true;
            }
        }
    } else if( player_character.has_trait( trait_PROF_SWAT ) ) {
        // And you're wearing your badge
        if( player_character.is_wearing( itype_badge_swat ) ) {
            if( ccb::sim::random::chance( player_character.world(),  3 ) ) {
                ccb::sim::messages::push( player_character.world(),  m_info,
                                          _( "The %s flashes a LED and departs.  SWAT's working the area." ),
                                          z->name() );
                z->no_corpse_quiet = true;
                z->no_extra_death_drops = true;
                z->die( &here, nullptr );
                return false;
            } else {
                ccb::sim::messages::push( player_character.world(),  m_info,
                                          _( "The %s acknowledges you as SWAT onsite, but hangs around to watch." ),
                                          z->name() );
                ccb::sim::messages::push( player_character.world(),  m_info,
                                          _( "Probably some now-obsolete Internal Affairs subroutine…" ) );
                return true;
            }
        }
    }

    if( player_character.has_trait( trait_PROF_FED ) ) {
        // And you're wearing your badge
        if( player_character.is_wearing( itype_badge_marshal ) ) {
            ccb::sim::messages::push( player_character.world(),  m_info,
                                      _( "The %s flashes a LED and departs.  The Feds got this." ), z->name() );
            z->no_corpse_quiet = true;
            z->no_extra_death_drops = true;
            z->die( &here, nullptr );
            return false;
        }
    }

    if( z->friendly || ( weapon && weapon->typeId() == itype_e_handcuffs ) ) {
        // Friendly (hacked?) bot ignore the player. Arrested suspect ignored too.
        // TODO: might need to be revisited when it can target npcs.
        return false;
    }
    z->mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );
    ccb::sim::messages::push( player_character.world(),  m_warning, _( "The %s takes your picture!" ),
                              z->name() );
    // TODO: Make the player known to the faction
    std::string msg;
    if( ccb::sim::random::chance( player_character.world(),  6 ) ) {
        if( player_character.identity().male ) {
            msg = SNIPPET.expand( _( "a robotic voice boom, \"Citizen <male_full_name>!\"" ),
                                  player_character.world() );
        } else {
            msg = SNIPPET.expand( _( "a robotic voice boom, \"Citizen <female_full_name>!\"" ),
                                  player_character.world() );
        }
    } else if( ccb::sim::random::chance( player_character.world(),  3 ) ) {
        msg = string_format( _( "a robotic voice boom, \"Citizen %s!\"" ), player_character.identity().name );
    } else {
        msg = _( "a robotic voice boom, \"Citizen… database connection lost!\"" );
    }
    sounds::sound( z->world(), z->pos_bub(), 15, sounds::sound_t::alert, msg, false, "speech",
                   z->type->id.str() );

    if( player_character.is_armed() ) {
        std::string msg = string_format( _( "\"Drop your %s!  Now!\"" ),
                                         weapon->is_gun() ? _( "gun" ) : _( "weapon" ) );
        sounds::sound( z->world(), z->pos_bub(), 15, sounds::sound_t::alert, msg );
    }
    const SpeechBubble &speech = get_speech( z->type->id.str(), player_character.world() );
    sounds::sound( z->world(), z->pos_bub(), speech.volume, sounds::sound_t::alert,
                   speech.text.translated() );

    const effect &depleted = z->get_effect( effect_eyebot_depleted );
    const effect &assisted = z->get_effect( effect_eyebot_assisted );
    const bool is_depleted = !depleted.is_null() &&
                             depleted.get_intensity() == depleted.get_max_intensity();
    const bool fully_assisted = !assisted.is_null() &&
                                assisted.get_intensity() == assisted.get_max_intensity();
    if( fully_assisted || is_depleted ) {
        // Only spawn 3 every 6 hours
        // Or stop once this eyebot has spawned 10 bots
        return true;
    }

    cata_assert( rt->timed_events() != nullptr );
    rt->timed_events()->add(
        timed_event_type::ROBOT_ATTACK, calendar::now( *rt ) + ccb::sim::random::range( rt, 15_turns,
                30_turns ),
        0, player_character.pos_abs() );
    z->add_effect( effect_source::empty(), effect_eyebot_assisted, 6_hours );
    z->add_effect( effect_source::empty(), effect_eyebot_depleted, 1_minutes, true, 0 );

    return true;
}

bool mattack::tazer( monster *z )
{
    Creature *target = z->attack_target();
    if( target == nullptr || !z->is_adjacent( target, false ) ) {
        return false;
    }

    taze( z, target );
    return true;
}

void mattack::taze( monster *z, Creature *target )
{
    map &here = target_map( z );

    // It takes a while
    z->mod_moves( -to_moves<int>( 2_seconds ) );
    if( target == nullptr ) {
        return;
    };

    /** @EFFECT_DODGE increases chance of dodging a tazer attack */
    const bool tazer_was_dodged = target->dodge_check( z );
    const int tazer_resistance = target->get_armor_type( damage_bash,
                                 bodypart_id( "torso" ) );
    const bool tazer_was_armored = dice( ( target != nullptr ? target->world() : nullptr ),  15,
                                         10 ) < dice( ( target != nullptr ? target->world() : nullptr ),  tazer_resistance, 10 );

    if( tazer_was_dodged || target->uncanny_dodge() ) {
        target->add_msg_if_player( m_bad, _( "The %s attempts to shock you but you dodge." ),
                                   z->name() );
        return;
    }

    if( tazer_was_armored ) {
        target->add_msg_if_player( m_bad, _( "The %s unsuccessfully attempts to shock you." ),
                                   z->name() );
        return;
    }

    int dam = target->deal_damage( z, bodypart_id( "torso" ), damage_instance( damage_electric,
                                   ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  1,
                                           5 ) ) ).total_damage();
    if( dam == 0 ) {
        target->add_msg_player_or_npc( _( "The %s unsuccessfully attempts to shock you." ),
                                       _( "The %s unsuccessfully attempts to shock <npcname>." ),
                                       z->name() );
        return;
    }

    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    game_message_type m_type = target->attitude_to( rt->player() ) ==
                               Creature::Attitude::FRIENDLY ?
                               m_bad : m_neutral;
    target->add_msg_player_or_npc( m_type,
                                   _( "The %s shocks you!" ),
                                   _( "The %s shocks <npcname>!" ),
                                   z->name() );
    target->check_dead_state( &here );
}

namespace
{

void init_searchlight_lamps( monster *z, map &here, const tripoint_bub_ms &pos,
                             const point_bub_ms &zpos, const int max_lamp_count )
{
    const ccb::sim::WorldRuntime *const rt = z != nullptr ? z->world() : nullptr;
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    for( int i = 0; i < max_lamp_count; i++ ) {
        item settings( itype_processor, calendar::turn_zero );
        settings.set_var( "SL_PREFER_UP", "TRUE" );
        settings.set_var( "SL_PREFER_DOWN", "TRUE" );
        settings.set_var( "SL_PREFER_RIGHT", "TRUE" );
        settings.set_var( "SL_PREFER_LEFT", "TRUE" );

        for( const tripoint_bub_ms &dest : here.points_in_radius( pos, 24 ) ) {
            const monster *const mon = creatures.creature_at<monster>( dest );
            if( mon && mon->type->id == mon_turret_searchlight ) {
                if( dest.x() < zpos.x() ) {
                    settings.set_var( "SL_PREFER_LEFT", "FALSE" );
                }
                if( dest.x() > zpos.x() ) {
                    settings.set_var( "SL_PREFER_RIGHT", "FALSE" );
                }
                if( dest.y() < zpos.y() ) {
                    settings.set_var( "SL_PREFER_UP", "FALSE" );
                }
                if( dest.y() > zpos.y() ) {
                    settings.set_var( "SL_PREFER_DOWN", "FALSE" );
                }
            }
        }
        settings.set_var( "SL_SPOT_X", 0 );
        settings.set_var( "SL_SPOT_Y", 0 );
        settings.set_var( "DESTROY_ITEM_ON_MON_DEATH", "TRUE" );
        z->add_item( settings );
    }
}

void step_searchlight_lamp( monster *z, map &here, const Character &player_character,
                            const tripoint_bub_ms &pos, const point_bub_ms &zpos, item &settings )
{
    const int rng_dir = ccb::sim::random::range( player_character.world(),  0, 7 );
    if( ccb::sim::random::chance( player_character.world(),  5 ) ) {
        if( !ccb::sim::random::chance( player_character.world(),  5 ) ) {
            settings.set_var( "SL_DIR", rng_dir );
        } else {
            const int rng_pref = ccb::sim::random::range( player_character.world(),  0, 3 );
            static const std::array<std::string, 4> settings_names = {{
                    "SL_PREFER_UP", "SL_PREFER_RIGHT", "SL_PREFER_DOWN", "SL_PREFER_LEFT"
                }
            };
            if( settings.get_var( settings_names[rng_pref] ) == "TRUE" ) {
                settings.set_var( "SL_DIR", rng_pref * 2 );
            }
        }
    }

    point_bub_ms p( zpos + point( settings.get_var( "SL_SPOT_X", 0 ),
                                  settings.get_var( "SL_SPOT_Y", 0 ) ) );
    const point_bub_ms preshift_p = p;
    static constexpr std::array<point, 8> dir_offsets = {{
            { 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 },
            { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }
        }
    };
    int shift = 0;
    for( int step = 0; step < ccb::sim::random::range( player_character.world(),  1, 2 ); step++ ) {
        if( !z->sees( here, player_character ) ) {
            shift = settings.get_var( "SL_DIR", shift );
            if( shift >= 0 && shift < 8 ) {
                p += dir_offsets[shift];
            }
        } else {
            if( p.x() < pos.x() ) {
                p.x()++;
            }
            if( p.x() > pos.x() ) {
                p.x()--;
            }
            if( p.y() < pos.y() ) {
                p.y()++;
            }
            if( p.y() > pos.y() ) {
                p.y()--;
            }
        }
        if( rl_dist( p, zpos ) > 50 ) {
            if( p.x() > zpos.x() ) {
                p.x()--;
            }
            if( p.x() < zpos.x() ) {
                p.x()++;
            }
            if( p.y() > zpos.y() ) {
                p.y()--;
            }
            if( p.y() < zpos.y() ) {
                p.y()++;
            }
        }
    }

    tripoint_bub_ms t( p, pos.z() );
    if( z->sees( here, t, false, 0 ) ) {
        settings.set_var( "SL_SPOT_X", p.x() - zpos.x() );
        settings.set_var( "SL_SPOT_Y", p.y() - zpos.y() );
    } else {
        t = tripoint_bub_ms( preshift_p, pos.z() );
        if( !z->sees( here, t, false, 0 ) ) {
            settings.set_var( "SL_SPOT_X", 0 );
            settings.set_var( "SL_SPOT_Y", 0 );
            t = pos;
        }
    }
    here.add_field( t, field_type_id( "fd_spotlight" ), 1 );
}

} // namespace

bool mattack::searchlight( monster *z )
{
    map &here = target_map( z );

    int max_lamp_count = 3;
    if( z->get_hp() < z->get_hp_max() ) {
        max_lamp_count--;
    }
    if( z->get_hp() < z->get_hp_max() / 3 ) {
        max_lamp_count--;
    }

    const tripoint_bub_ms pos = z->pos_bub( here );
    const point_bub_ms zpos( pos.xy() );

    if( z->inv.empty() ) {
        init_searchlight_lamps( z, here, pos, zpos, max_lamp_count );
    }

    if( calendar::once_every( z->world() != nullptr ? z->world() : here.world(), 10_minutes ) ) {
        bool generator_ok = false;
        for( int x = zpos.x() - 24; x < zpos.x() + 24; x++ ) {
            for( int y = zpos.y() - 24; y < zpos.y() + 24; y++ ) {
                if( here.has_flag( ter_furn_flag::TFLAG_ACTIVE_GENERATOR, tripoint_bub_ms( x, y, pos.z() ) ) ) {
                    generator_ok = true;
                }
            }
        }
        if( !generator_ok ) {
            for( item &settings : z->inv ) {
                settings.set_var( "SL_POWER", "OFF" );
            }
            return true;
        }
    }

    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    for( int i = 0; i < max_lamp_count; i++ ) {
        item &settings = z->inv[i];
        if( settings.get_var( "SL_POWER" ) == "OFF" ) {
            return true;
        }
        step_searchlight_lamp( z, here, player_character, pos, zpos, settings );
    }
    return true;
}

bool mattack::copbot( monster *z )
{
    const map &here = target_map( z );

    Creature *target = z->attack_target();
    if( target == nullptr ) {
        return false;
    }

    // TODO: Make it recognize zeds as human, but ignore animals
    Character *foe = dynamic_cast<Character *>( target );
    bool sees_u = foe != nullptr && z->sees( here, *foe );
    bool cuffed = foe != nullptr && foe->get_wielded_item() &&
                  foe->get_wielded_item()->typeId() == itype_e_handcuffs;
    // Taze first, then ask questions (simplifies later checks for non-humans)
    if( !cuffed && z->is_adjacent( target, true ) ) {
        taze( z, target );
        return true;
    }

    if( rl_dist( z->pos_abs(), target->pos_abs() ) > 2 || foe == nullptr ||
        !z->sees( here, *target ) ) {
        if( ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  3 ) ) {
            if( sees_u ) {
                if( foe->unarmed_attack() ) {
                    sounds::sound( here.world(), z->pos_bub(), 18, sounds::sound_t::alert,
                                   _( "a robotic voice boom, \"Citizen, Halt!\"" ), false, "speech",
                                   z->type->id.str() );
                } else if( !cuffed ) {
                    sounds::sound( here.world(), z->pos_bub(), 18, sounds::sound_t::alert,
                                   _( "a robotic voice boom, \"Please put down your weapon.\"" ), false, "speech",
                                   z->type->id.str() );
                }
            } else {
                sounds::sound( here.world(), z->pos_bub(), 18, sounds::sound_t::alert,
                               _( "a robotic voice boom, \"Come out with your hands up!\"" ), false, "speech",
                               z->type->id.str() );
            }
        } else {
            sounds::sound( here.world(), z->pos_bub(), 18, sounds::sound_t::alarm,
                           _( "a police siren, whoop WHOOP" ), false, "environment", "police_siren" );
        }
        return true;
    }

    // If cuffed don't attack the player, unless the bot is damaged
    // presumably because of the player's actions
    if( z->get_hp() == z->get_hp_max() ) {
        z->anger = 1;
    } else {
        z->anger = z->type->agro;
    }

    return true;
}

bool mattack::generator( monster *z )
{
    sounds::sound( z->world(), z->pos_bub(), 100, sounds::sound_t::activity, "hmmmm" );
    if( calendar::once_every( z->world(), 1_minutes ) && z->get_hp() < z->get_hp_max() ) {
        z->heal( 1 );
    }

    return true;
}
