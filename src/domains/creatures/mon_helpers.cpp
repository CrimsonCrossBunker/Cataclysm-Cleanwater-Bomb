#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/monster.h"

namespace ccb::internal::mon_split
{

bool within_target_range( const monster *const z, const Creature *const target, int range )
{
    const Creature *const owner = z != nullptr ? static_cast<const Creature *>( z ) : target;
    cata_assert( owner != nullptr && owner->world() != nullptr &&
                 owner->world()->active_map_context() != nullptr );
    const map &here = owner->world()->current_map();

    return target != nullptr &&
           rl_dist( z->pos_abs(), target->pos_abs() ) <= range &&
           z->sees( here, *target );
}

bodypart_id body_part_hit_by_plant( const ccb::sim::WorldRuntime *world )
{
    bodypart_id hit;
    if( ccb::sim::random::chance( world,  2 ) ) {
        hit = bodypart_id( "leg_l" );
    } else {
        hit = bodypart_id( "leg_r" );
    }
    if( ccb::sim::random::chance( world,  4 ) ) {
        hit = bodypart_id( "torso" );
    } else if( ccb::sim::random::chance( world,  2 ) ) {
        if( ccb::sim::random::chance( world,  2 ) ) {
            hit = bodypart_id( "foot_l" );
        } else {
            hit = bodypart_id( "foot_r" );
        }
    }
    return hit;
}

} // namespace ccb::internal::mon_split

monster::monster( const monster &other )
    : Creature( other ),
      blocks_left( other.blocks_left ),
      grabbed_limbs( other.grabbed_limbs ),
      wander_pos( other.wander_pos ),
      provocative_sound( other.provocative_sound ),
      wandf( other.wandf ),
      inv( other.inv ),
      dissectable_inv( other.dissectable_inv ),
      mounted_player( other.mounted_player ),
      mounted_player_id( other.mounted_player_id ),
      dragged_foe_id( other.dragged_foe_id ),
      tied_item( other.tied_item ),
      tack_item( other.tack_item ),
      armor_item( other.armor_item ),
      storage_item( other.storage_item ),
      battery_item( other.battery_item ),
      custom_pet_equipment( other.custom_pet_equipment ),
      friendly( other.friendly ),
      anger( other.anger ),
      morale( other.morale ),
      uid_( generate_next_monster_uid( other.world() ) ),
      weather_body_temperature_c( other.weather_body_temperature_c ),
      weather_exposure_initialized( other.weather_exposure_initialized ),
      last_weather_update( other.last_weather_update ),
      last_shelter_search( other.last_shelter_search ),
      weather_shelter( other.weather_shelter ),
      amount_eaten( other.amount_eaten ),
      faction( other.faction ),
      mission_ids( other.mission_ids ),
      mission_fused( other.mission_fused ),
      type( other.type ),
      no_extra_death_drops( other.no_extra_death_drops ),
      no_corpse_quiet( other.no_corpse_quiet ),
      death_drops( other.death_drops ),
      quiet_death( other.quiet_death ),
      made_footstep( other.made_footstep ),
      unique_name( other.unique_name ),
      nickname( other.nickname ),
      hallucination( other.hallucination ),
      fish_population( other.fish_population ),
      ignoring( other.ignoring ),
      aggro_character( other.aggro_character ),
      lastseen_turn( other.lastseen_turn ),
      staircount( other.staircount ),
      ammo( other.ammo ),
      hp( other.hp ),
      special_attacks( other.special_attacks ),
      goal( other.goal ),
      dead( other.dead ),
      upgrades( other.upgrades ),
      upgrade_time( other.upgrade_time ),
      reproduces( other.reproduces ),
      baby_timer( other.baby_timer ),
      biosignatures( other.biosignatures ),
      biosig_timer( other.biosig_timer ),
      udder_timer( other.udder_timer ),
      horde_attraction( other.horde_attraction ),
      path( other.path ),
      pathfinding_cd( other.pathfinding_cd ),
      pathfinding_backoff( other.pathfinding_backoff ),
      patrol_route( other.patrol_route ),
      next_patrol_point( other.next_patrol_point ),
      effect_cache( other.effect_cache ),
      turns_since_target( other.turns_since_target )
{
}

monster::monster( monster && ) noexcept( map_is_noexcept ) = default;

monster &monster::operator=( const monster &other )
{
    if( this == &other ) {
        return *this;
    }
    Creature::operator=( other );
    blocks_left = other.blocks_left;
    grabbed_limbs = other.grabbed_limbs;
    wander_pos = other.wander_pos;
    provocative_sound = other.provocative_sound;
    wandf = other.wandf;
    inv = other.inv;
    dissectable_inv = other.dissectable_inv;
    mounted_player = other.mounted_player;
    mounted_player_id = other.mounted_player_id;
    dragged_foe_id = other.dragged_foe_id;
    tied_item = other.tied_item;
    tack_item = other.tack_item;
    armor_item = other.armor_item;
    storage_item = other.storage_item;
    battery_item = other.battery_item;
    custom_pet_equipment = other.custom_pet_equipment;
    friendly = other.friendly;
    anger = other.anger;
    morale = other.morale;
    uid_.deserialize( generate_next_monster_uid( world() ) );
    weather_body_temperature_c = other.weather_body_temperature_c;
    weather_exposure_initialized = other.weather_exposure_initialized;
    last_weather_update = other.last_weather_update;
    last_shelter_search = other.last_shelter_search;
    weather_shelter = other.weather_shelter;
    amount_eaten = other.amount_eaten;
    faction = other.faction;
    mission_ids = other.mission_ids;
    mission_fused = other.mission_fused;
    type = other.type;
    no_extra_death_drops = other.no_extra_death_drops;
    no_corpse_quiet = other.no_corpse_quiet;
    death_drops = other.death_drops;
    quiet_death = other.quiet_death;
    made_footstep = other.made_footstep;
    unique_name = other.unique_name;
    nickname = other.nickname;
    hallucination = other.hallucination;
    fish_population = other.fish_population;
    ignoring = other.ignoring;
    aggro_character = other.aggro_character;
    lastseen_turn = other.lastseen_turn;
    staircount = other.staircount;
    ammo = other.ammo;
    hp = other.hp;
    special_attacks = other.special_attacks;
    goal = other.goal;
    dead = other.dead;
    upgrades = other.upgrades;
    upgrade_time = other.upgrade_time;
    reproduces = other.reproduces;
    baby_timer = other.baby_timer;
    biosignatures = other.biosignatures;
    biosig_timer = other.biosig_timer;
    udder_timer = other.udder_timer;
    horde_attraction = other.horde_attraction;
    path = other.path;
    pathfinding_cd = other.pathfinding_cd;
    pathfinding_backoff = other.pathfinding_backoff;
    patrol_route = other.patrol_route;
    next_patrol_point = other.next_patrol_point;
    effect_cache = other.effect_cache;
    turns_since_target = other.turns_since_target;
    return *this;
}

monster &monster::operator=( monster && ) noexcept( string_is_noexcept ) = default;

void monster::bind_world( ccb::sim::WorldRuntime *const w ) noexcept
{
    Creature::bind_world( w );
    if( w != nullptr ) {
        ensure_uid();
    }
}

monster monster::copy_for_persistence() const
{
    monster result( *this );
    result.uid_.deserialize( uid_.get_value() );
    return result;
}

void monster::ensure_uid()
{
    if( !uid_.is_valid() ) {
        uid_.deserialize( generate_next_monster_uid( world() ) );
    }
}
