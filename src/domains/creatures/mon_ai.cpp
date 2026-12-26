#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/character/player_control.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/options.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/creatures/monster_ops.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"
namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace

static const efftype_id effect_docile( "docile" );
static const efftype_id effect_hibernating( "hibernating" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_weather_torpor( "weather_torpor" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const json_character_flag json_flag_ANIMALDISCORD( "ANIMALDISCORD" );
static const json_character_flag json_flag_ANIMALDISCORD2( "ANIMALDISCORD2" );
static const json_character_flag json_flag_ANIMALEMPATH( "ANIMALEMPATH" );
static const json_character_flag json_flag_ANIMALEMPATH2( "ANIMALEMPATH2" );
static const mfaction_str_id monfaction_acid_ant( "acid_ant" );
static const mfaction_str_id monfaction_ant( "ant" );
static const mfaction_str_id monfaction_bee( "bee" );
static const mfaction_str_id monfaction_nether_player_hate( "nether_player_hate" );
static const mfaction_str_id monfaction_wasp( "wasp" );
static const species_id species_AMPHIBIAN( "AMPHIBIAN" );
static const species_id species_FUNGUS( "FUNGUS" );
static const species_id species_MAMMAL( "MAMMAL" );
static const species_id species_ZOMBIE( "ZOMBIE" );
static const trait_id trait_BEE( "BEE" );
static const trait_id trait_FLOWERS( "FLOWERS" );
static const trait_id trait_MYCUS_FRIEND( "MYCUS_FRIEND" );
static const trait_id trait_PHEROMONE_AMPHIBIAN( "PHEROMONE_AMPHIBIAN" );
static const trait_id trait_PHEROMONE_INSECT( "PHEROMONE_INSECT" );
static const trait_id trait_PHEROMONE_MAMMAL( "PHEROMONE_MAMMAL" );
static const trait_id trait_TERRIFYING( "TERRIFYING" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );

void monster::set_patrol_route( const std::vector<point_rel_ms> &patrol_pts_rel_ms )
{
    const tripoint_abs_ms base_abs_ms = project_to<coords::ms>( pos_abs_omt() );
    for( const point_rel_ms &patrol_pt : patrol_pts_rel_ms ) {
        patrol_route.push_back( base_abs_ms + patrol_pt );
    }
    next_patrol_point = 0;
}

monster_patrol_view monster::patrol_view() const
{
    monster_patrol_view view{ patrol_route.size(), next_patrol_point, std::nullopt };
    if( next_patrol_point >= 0 &&
        static_cast<std::size_t>( next_patrol_point ) < patrol_route.size() ) {
        view.goal = patrol_route[next_patrol_point];
    }
    return view;
}

void monster::shift( const point_rel_sm & )
{
    // TODO: migrate this to absolute coords and get rid of shift()
    path.clear();
}

bool monster::has_dest() const
{
    return goal.has_value();
}

tripoint_abs_ms monster::get_dest() const
{
    return goal ? *goal : pos_abs();
}

void monster::set_dest( const tripoint_abs_ms &p )
{
    if( !goal || rl_dist( p, *goal ) > 2 ) {
        reset_pathfinding_cd();
    }
    goal = p;
    wake_ai_tier( calendar::now( world() ) + 10_turns );
}

void monster::unset_dest()
{
    goal = std::nullopt;
    path.clear();
}

bool monster::is_wandering() const
{
    return !has_dest() && patrol_route.empty();
}

void monster::wander_to( const tripoint_abs_ms &p, int f )
{
    wander_pos = p;
    wandf = f;
    wake_ai_tier( calendar::now( world() ) + 10_turns );
}

Creature *monster::attack_target()
{
    const map &here = target_map( *this );

    if( !has_dest() ) {
        return nullptr;
    }

    const ccb::sim::WorldRuntime *const rt = world();
    Creature *target = ( rt != nullptr && rt->creatures() != nullptr ) ?
                       rt->creatures()->creature_at( get_dest() ) : nullptr;
    if( target == nullptr || target == this || target->is_dead_state() ||
        attitude_to( *target ) == Attitude::FRIENDLY || !sees( here,  *target ) ||
        target->is_hallucination() ) {
        return nullptr;
    }

    return target;
}

void monster::witness_thievery( item *it )
{
    ccb::sim::messages::push( world(),  m_bad, _( "%1$s saw the %2$s being stolen!" ), get_name(),
                              it->tname() );
    std::vector<npc *> friends;
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt != nullptr && rt->creatures() != nullptr ) {
        for( npc &guy : rt->creatures()->all_npcs() ) {
            if( guy.get_faction() && guy.get_faction()->mon_faction == faction.id() ) {
                friends.push_back( &guy );
            }
        }
    }
    if( friends.empty() ) {
        aggro_character = true;
        anger = 100;
        return;
    }
    std::sort( friends.begin(), friends.end(), npc::theft_witness_compare );
    friends[0]->witness_thievery( it );
}

bool monster::is_fleeing( Character &u ) const
{
    if( effect_cache[FLEEING] ) {
        return true;
    }
    if( anger >= 100 || morale >= 100 ) {
        return false;
    }
    monster_attitude att = attitude( &u );
    if( att == MATT_FLEE ) {
        return true;
    }
    if( att != MATT_FOLLOW ) {
        return false;
    }
    // Scale vertical separation for fliers (one z is roughly four meters).
    constexpr int FLIER_Z_PENALTY = 4;
    int effective;
    if( flies() ) {
        const int xy = rl_dist( pos_bub().xy(), u.pos_bub().xy() );
        const int z_diff = std::abs( pos_abs().z() - u.pos_abs().z() );
        effective = xy + z_diff * FLIER_Z_PENALTY;
    } else {
        effective = rl_dist( pos_bub(), u.pos_bub() );
    }
    return effective <= 4;
}

Creature::Attitude monster::attitude_to( const Creature &other ) const
{
    if( other.monster_type_id().has_value() ) {
        if( &other == this ) {
            return Attitude::FRIENDLY;
        }

        const bool other_friendly = other.is_friendly_monster();
        mf_attitude faction_att = faction.obj().attitude( other.get_monster_faction() );
        if( ( friendly != 0 && other_friendly ) ||
            ( friendly == 0 && !other_friendly && faction_att == MFA_FRIENDLY ) ) {
            // Friendly (to player) monsters are friendly to each other
            // Unfriendly monsters go by faction attitude
            return Attitude::FRIENDLY;
            // NOLINTNEXTLINE(bugprone-branch-clone)
        } else if( friendly == 0 && !other_friendly && faction_att == MFA_HATE ) {
            // Stuff that hates a specific faction will always attack that faction
            return Attitude::HOSTILE;
        } else if( ( friendly == 0 && !other_friendly && faction_att == MFA_NEUTRAL ) ||
                   morale < 0 || anger < 10 ) {
            // Stuff that won't attack is neutral to everything
            return Attitude::NEUTRAL;
        } else {
            return Attitude::HOSTILE;
        }
    } else if( const Character *p = other.as_character() ) {
        switch( attitude( p ) ) {
            case MATT_FRIEND:
                return Attitude::FRIENDLY;
            case MATT_FPASSIVE:
            case MATT_FLEE:
            case MATT_IGNORE:
            case MATT_FOLLOW:
                return Attitude::NEUTRAL;
            case MATT_ATTACK:
                return Attitude::HOSTILE;
            case MATT_NULL:
            case NUM_MONSTER_ATTITUDES:
                break;
        }
    }
    // Should not happen!, creature should be either player or monster
    return Attitude::NEUTRAL;
}

static std::optional<monster_attitude> apply_character_attitude_modifiers(
    const monster &mon, const Character &u, int &effective_anger, int &effective_morale )
{
    if( mon.faction == monfaction_bee ) {
        if( u.has_trait( trait_BEE ) ) {
            return MATT_FRIEND;
        }
        if( u.has_trait( trait_FLOWERS ) ) {
            effective_anger -= 10;
        }
    }
    if( auto *u_fac = u.get_faction(); u_fac && u_fac->mon_faction &&
        mon.faction == u_fac->mon_faction ) {
        return MATT_FRIEND;
    }
    if( mon.type->in_species( species_FUNGUS ) &&
        ( u.has_trait( trait_THRESH_MYCUS ) || u.has_trait( trait_MYCUS_FRIEND ) ) ) {
        return MATT_FRIEND;
    }
    if( effective_anger >= 10 && mon.type->in_species( species_MAMMAL ) &&
        u.has_trait( trait_PHEROMONE_MAMMAL ) ) {
        effective_anger -= 20;
    }
    if( effective_anger >= 10 && mon.type->in_species( species_AMPHIBIAN ) &&
        u.has_trait( trait_PHEROMONE_AMPHIBIAN ) ) {
        effective_anger -= 20;
    }
    if( ( mon.faction == monfaction_acid_ant || mon.faction == monfaction_ant ||
          mon.faction == monfaction_bee || mon.faction == monfaction_wasp ) &&
        effective_anger >= 10 && u.has_trait( trait_PHEROMONE_INSECT ) ) {
        effective_anger -= 20;
    }
    if( u.has_trait( trait_TERRIFYING ) ) {
        effective_morale -= 10;
    }

    if( mon.has_flag( mon_flag_ANIMAL ) ) {
        if( u.has_flag( json_flag_ANIMALDISCORD ) ) {
            if( effective_anger >= 10 ) {
                effective_anger += 10;
            }
            if( effective_anger < 10 ) {
                effective_morale -= 5;
            }
        } else if( u.has_flag( json_flag_ANIMALDISCORD2 ) ) {
            if( effective_anger >= 20 ) {
                effective_anger += 20;
            }
            if( effective_anger < 20 ) {
                effective_morale -= 5;
            }
        } else if( u.has_flag( json_flag_ANIMALEMPATH ) ) {
            effective_anger -= 10;
            if( effective_anger < 10 ) {
                effective_morale += 55;
            }
        } else if( u.has_flag( json_flag_ANIMALEMPATH2 ) ) {
            effective_anger -= 20;
            if( effective_anger < 20 ) {
                effective_morale += 80;
            }
        }
    }

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( u ) ) {
        const mutation_branch &branch = *mut;
        if( branch.ignored_by.empty() && branch.anger_relations.empty() ) {
            continue;
        }
        for( const species_id &spe : branch.ignored_by ) {
            if( mon.type->in_species( spe ) ) {
                return MATT_IGNORE;
            }
        }
        for( const std::pair<const species_id, int> &elem : branch.anger_relations ) {
            if( mon.type->in_species( elem.first ) ) {
                effective_anger += elem.second;
            }
        }
    }
    return std::nullopt;
}

monster_attitude monster::attitude( const Character *u ) const
{
    if( u != nullptr && faction == monfaction_nether_player_hate &&
        !( ( u->world() != nullptr && u->world()->controls() != nullptr ) ?
           u->world()->controls()->controlled( *u ) : u->has_native_player_control() ) &&
        options_manager::get_option<bool>( ( world() != nullptr ? world()->options() : nullptr ),
                                           "PORTAL_STORM_IGNORE_NPC" ) ) {
        return MATT_FPASSIVE;
    }

    if( friendly != 0 ) {
        if( has_effect( effect_docile ) ) {
            return MATT_FPASSIVE;
        }
        if( u != nullptr ) {
            if( ( u->world() != nullptr && u->world()->controls() != nullptr ) ?
                u->world()->controls()->controlled( *u ) : u->has_native_player_control() ) {
                return MATT_FRIEND;
            }
            if( u->get_attitude() != NPCATT_KILL && !type->in_species( species_ZOMBIE ) ) {
                return MATT_FRIEND;
            }
            if( u->is_hallucination() ) {
                return MATT_IGNORE;
            }
        }
    }

    if( effect_cache[FLEEING] ) {
        return MATT_FLEE;
    }

    bool target_has_anger_relation = false;
    if( u != nullptr ) {
        for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( *u ) ) {
            for( const std::pair<const species_id, int> &elem : mut->anger_relations ) {
                if( type->in_species( elem.first ) ) {
                    target_has_anger_relation = true;
                    break;
                }
            }
            if( target_has_anger_relation ) {
                break;
            }
        }
    }
    if( u != nullptr && !aggro_character && !target_has_anger_relation ) {
        return MATT_IGNORE;
    }

    int effective_anger = anger;
    int effective_morale = morale;
    if( u != nullptr ) {
        if( const std::optional<monster_attitude> override_att =
                apply_character_attitude_modifiers( *this, *u, effective_anger, effective_morale ) ) {
            return *override_att;
        }
    }

    if( effective_morale < 0 ) {
        return ( effective_morale + effective_anger > 0 && get_hp() > get_hp_max() / 3 )
               ? MATT_FOLLOW : MATT_FLEE;
    }
    if( effective_anger <= 0 ) {
        return get_hp() <= 0.6 * get_hp_max() ? MATT_FLEE : MATT_IGNORE;
    }
    if( effective_anger < 10 ) {
        return MATT_FOLLOW;
    }
    if( has_flag( mon_flag_KEEP_DISTANCE ) &&
        rl_dist( pos_abs(), get_dest() ) < type->tracking_distance ) {
        return MATT_FLEE;
    }
    return MATT_ATTACK;
}

void monster::process_triggers()
{
    process_trigger( mon_trigger::STALK, [this]() {
        return anger > 0 && ccb::sim::random::chance( world(),  5 ) ? 1 : 0;
    } );

    process_trigger( mon_trigger::BRIGHT_LIGHT, [this]() {
        int ret = 0;
        static const int dim_light = round( .75 * default_daylight_level() );
        int light = round( target_map( *this ).ambient_light_at( pos_bub() ) );
        if( light >= dim_light ) {
            ret += 10;
        }
        return ret;
    } );

    process_trigger( mon_trigger::FIRE, [this]() {
        int ret = 0;
        map &here = target_map( *this );
        const field_type_id fd_fire = ::fd_fire; // convert to int_id once
        for( const tripoint_bub_ms &p : here.points_in_radius( pos_bub(), 3 ) ) {
            // note using `has_field_at` without bound checks,
            // as points that come from `points_in_radius` are guaranteed to be in bounds
            const int fire_intensity =
                ccb::domains::maps::has_field_at( here,  p, false ) ? 5 * here.get_field_intensity( p,
                        fd_fire ) : 0;
            ret += fire_intensity;
        }
        return ret;
    } );

    if( morale != type->morale && ccb::sim::random::chance( world(),  4 ) &&
        ( ( std::abs( morale - type->morale ) > 15 ) || ccb::sim::random::chance( world(),  2 ) ) ) {
        if( morale < type->morale ) {
            morale++;
        } else {
            morale--;
        }
    }

    if( anger != type->agro && ccb::sim::random::chance( world(),  4 ) &&
        ( ( std::abs( anger - type->agro ) > 15 ) || ccb::sim::random::chance( world(),  2 ) ) ) {
        if( anger < type->agro ) {
            anger++;
        } else {
            anger--;
        }
    }

    // If we got angry at characters have a chance at calming down
    if( anger == type->agro && aggro_character && !type->aggro_character &&
        !ccb::sim::random::ratio( world(),  anger, 100 ) ) {
        add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro reset", name() );
        aggro_character = false;
    }

    // Cap values at [-100, 100] to prevent perma-angry moose etc.
    morale = std::min( 100, std::max( -100, morale ) );
    anger  = std::min( 100, std::max( -100, anger ) );
}

// This adjusts anger/morale levels given a single trigger.
void monster::process_trigger( mon_trigger trig, int amount )
{
    if( type->has_anger_trigger( trig ) ) {
        anger += amount;
    }
    if( type->has_fear_trigger( trig ) ) {
        morale -= amount;
    }
    if( type->has_placate_trigger( trig ) ) {
        anger -= amount;
    }
}

void monster::process_trigger( mon_trigger trig, const std::function<int()> &amount_func )
{
    if( type->has_anger_trigger( trig ) ) {
        anger += amount_func();
    }
    if( type->has_fear_trigger( trig ) ) {
        morale -= amount_func();
    }
    if( type->has_placate_trigger( trig ) ) {
        anger -= amount_func();
    }
}

void monster::make_friendly()
{
    unset_dest();
    friendly = ccb::sim::random::range( world(),  5, 30 ) + ccb::sim::random::range( world(),  0, 20 );
}

void ccb::domains::creatures::make_ally( monster &mon,  const monster &z )
{
    mon.friendly = z.friendly;
    mon.faction = z.faction;
}

void monster::make_pet()
{
    friendly = -1;
    add_effect( effect_pet, 1_turns, true );
}

void monster::make_pet( Character &actor )
{
    make_pet();
    if( world() != nullptr && world()->overmaps() != nullptr ) {
        world()->overmaps()->update_tracked_pet( *this, actor, true );
    }
    const ccb::sim::scripting::DomainCallbackArgs payload = {
        { "character", static_cast<const Character *>( &actor ) },
        { "monster", static_cast<const Creature *>( this ) }
    };
    ccb::sim::scripting::domain_script_port( world() )
    .dispatch_native_hook( "on_monster_tame", payload );
}

void monster::add_msg_if_npc( const std::string &msg ) const
{
    add_msg_if_player_sees( *this, replace_with_npc_name( msg ) );
}

void monster::add_msg_player_or_npc( const std::string &/*player_msg*/,
                                     const std::string &npc_msg ) const
{
    add_msg_if_player_sees( *this, replace_with_npc_name( npc_msg ) );
}

void monster::add_msg_if_npc( const game_message_params &params, const std::string &msg ) const
{
    add_msg_if_player_sees( *this, params, replace_with_npc_name( msg ) );
}

void monster::add_msg_player_or_npc( const game_message_params &params,
                                     const std::string &/*player_msg*/, const std::string &npc_msg ) const
{
    add_msg_if_player_sees( *this, params, replace_with_npc_name( npc_msg ) );
}

void monster::hear_sound( const tripoint_bub_ms &source, const int vol, const int dist,
                          bool provocative )
{
    if( ccb::domains::creatures::is_weather_frozen( *this ) || !can_hear() ||
        get_effect_int( effect_weather_torpor ) >= 2 ) {
        return;
    }

    map &here = target_map( *this );
    const ccb::sim::WorldRuntime *const rt = world();
    const bool goodhearing = has_flag( mon_flag_GOODHEARING );
    int volume = goodhearing ? 2 * vol - dist : vol - dist;
    if( rt != nullptr && rt->weather() != nullptr && !is_likely_underwater( here ) &&
        here.is_outside( pos_bub() ) &&
        ( in_species( species_ZOMBIE ) || has_flag( mon_flag_ANIMAL ) ) ) {
        volume -= std::max( 0, rt->weather()->windspeed - 15 ) / 5;
    }
    if( has_effect( effect_hibernating ) ) {
        if( volume < 30 ) {
            return;
        }
        ccb::domains::creatures::disturb_hibernation( *this );
    }
    // Error is based on volume, louder sound = less error
    if( volume <= 0 ) {
        return;
    }
    wake_ai_tier( calendar::now( world() ) + 10_turns );

    int tmp_provocative = provocative || volume >= normal_roll( world(),  30, 5 );
    // already following a more interesting sound,
    // so 50% will try to stick to it, and 50% will move in direction of a new sound
    if( provocative_sound && wandf > 0 && ccb::sim::random::range( world(),  0, 1 ) ) {
        return;
    }

    int max_error = 0;
    if( volume < 2 ) {
        max_error = 10;
    } else if( volume < 5 ) {
        max_error = 5;
    } else if( volume < 10 ) {
        max_error = 3;
    } else if( volume < 20 ) {
        max_error = 1;
    }

    tripoint_abs_ms target = here.get_abs( source ) + point( ccb::sim::random::range( here.world(),
                             -max_error, max_error ),
                             ccb::sim::random::range( here.world(),  -max_error, max_error ) );
    // target_z will require some special check due to soil muffling sounds

    const int wander_turns = volume * ( goodhearing ? 6 : 1 );
    // The sound was interesting, but not interesting enough to *want* to follow it.
    if( wander_turns < wandf ) {
        return;
    }
    // only trigger this if the monster is not friendly or the source isn't the player
    if( friendly == 0 ||
        ( rt != nullptr && rt->primary_character() != nullptr &&
          source != rt->player().pos_bub() ) ) {
        process_trigger( mon_trigger::SOUND, volume );
    }
    provocative_sound = tmp_provocative;
    if( morale >= 0 && anger >= 10 ) {
        // TODO: Add a proper check for fleeing attitude
        // but cache it nicely, because this part is called a lot
        wander_to( target, wander_turns );
    } else if( morale < 0 ) {
        // Monsters afraid of sound should not go towards sound.
        // Move towards a point on the opposite side of us from the target.
        // TODO: make the destination scale with the sound and handle
        // the case when (x,y) is the same by picking a random direction
        tripoint_abs_ms away = pos_abs() + ( pos_abs() - target );
        // Aloft fliers descend, grounded fliers take off; non-fliers stay at
        // current z. Mirror in monster::plan.
        int chosen_z = posz();
        if( flies() ) {
            const tripoint_bub_ms here_bub = pos_bub();
            const bool grounded = ccb::domains::maps::has_floor_or_water( here,  here_bub );
            if( !grounded &&
                ccb::domains::maps::valid_move( here,  here_bub, here_bub + tripoint::below, false, true ) ) {
                chosen_z = posz() - 1;
            } else if( grounded &&
                       ccb::domains::maps::valid_move( here,  here_bub, here_bub + tripoint::above, false, true ) ) {
                chosen_z = posz() + 1;
            }
        }
        away.z() = chosen_z;
        wander_to( away, wander_turns );
    }
}

monster_horde_attraction monster::get_horde_attraction()
{
    if( horde_attraction == MHA_NULL ) {
        horde_attraction = static_cast<monster_horde_attraction>( ccb::sim::random::range( world(),  1,
                           5 ) );
    }
    return horde_attraction;
}

void monster::set_horde_attraction( monster_horde_attraction mha )
{
    horde_attraction = mha;
}

bool monster::will_join_horde( int size )
{
    const monster_horde_attraction mha = get_horde_attraction();
    if( this->has_flag( mon_flag_IMMOBILE ) || this->has_flag( mon_flag_NEVER_WANDER ) ||
        this->has_flag( json_flag_CANNOT_MOVE ) ) {
        return false; //immobile monsters should never join a horde. Same with Never Wander monsters.
    }
    if( mha == MHA_NEVER ) {
        return false;
    }
    if( mha == MHA_ALWAYS ) {
        return true;
    }
    if( target_map( *this ).has_flag( ter_furn_flag::TFLAG_INDOORS, pos_bub() ) &&
        ( mha == MHA_OUTDOORS || mha == MHA_OUTDOORS_AND_LARGE ) ) {
        return false;
    }
    if( size < 3 && ( mha == MHA_LARGE || mha == MHA_OUTDOORS_AND_LARGE ) ) {
        return false;
    }
    return true;
}
