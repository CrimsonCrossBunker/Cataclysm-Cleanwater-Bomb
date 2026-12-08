

#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/debug.h"
#include "domains/items/itype.h" // IWYU pragma: keep
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h" // IWYU pragma: keep

#if defined(SDL_SOUND)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include "activities/activity_type.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/systems/output_text.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/systems/sounds_split_internal.h"
namespace
{
void set_sfx_volume_multiplier( const ccb::sim::WorldRuntime *const world,
                                const float val ) noexcept
{
    if( world != nullptr && world->sim_world() != nullptr ) {
        const_cast<ccb::sim::SimWorld *>( world->sim_world() )->sfx_volume_multiplier = val;
    }
}
} // namespace

    static const material_id material_bone( "bone" );
    static const material_id material_flesh( "flesh" );
    static const material_id material_hflesh( "hflesh" );
    static const material_id material_iflesh( "iflesh" );
    static const material_id material_steel( "steel" );
    static const material_id material_stone( "stone" );
    static const material_id material_veggy( "veggy" );

    static const skill_id skill_bashing( "bashing" );
    static const skill_id skill_cutting( "cutting" );
    static const skill_id skill_stabbing( "stabbing" );
    static const skill_id skill_unarmed( "unarmed" );

    static const ter_str_id ter_t_bridge( "t_bridge" );
    static const ter_str_id ter_t_chainfence( "t_chainfence" );
    static const ter_str_id ter_t_clay( "t_clay" );
    static const ter_str_id ter_t_claymound( "t_claymound" );
    static const ter_str_id ter_t_conveyor( "t_conveyor" );
    static const ter_str_id ter_t_dirt( "t_dirt" );
    static const ter_str_id ter_t_dirtfloor( "t_dirtfloor" );
    static const ter_str_id ter_t_dirtmound( "t_dirtmound" );
    static const ter_str_id ter_t_dirtmoundfloor( "t_dirtmoundfloor" );
    static const ter_str_id ter_t_elevator( "t_elevator" );
    static const ter_str_id ter_t_forestfloor( "t_forestfloor" );
    static const ter_str_id ter_t_golf_hole( "t_golf_hole" );
    static const ter_str_id ter_t_grass( "t_grass" );
    static const ter_str_id ter_t_grass_dead( "t_grass_dead" );
    static const ter_str_id ter_t_grass_golf( "t_grass_golf" );
    static const ter_str_id ter_t_grass_long( "t_grass_long" );
    static const ter_str_id ter_t_grass_tall( "t_grass_tall" );
    static const ter_str_id ter_t_grass_white( "t_grass_white" );
    static const ter_str_id ter_t_grate( "t_grate" );
    static const ter_str_id ter_t_guardrail_bg_dp( "t_guardrail_bg_dp" );
    static const ter_str_id ter_t_metal_floor( "t_metal_floor" );
    static const ter_str_id ter_t_moss( "t_moss" );
    static const ter_str_id ter_t_ov_smreb_cage( "t_ov_smreb_cage" );
    static const ter_str_id ter_t_palisade_gate_o( "t_palisade_gate_o" );
    static const ter_str_id ter_t_railroad_rubble( "t_railroad_rubble" );
    static const ter_str_id ter_t_railroad_tie( "t_railroad_tie" );
    static const ter_str_id ter_t_railroad_tie_d( "t_railroad_tie_d" );
    static const ter_str_id ter_t_railroad_tie_d1( "t_railroad_tie_d1" );
    static const ter_str_id ter_t_railroad_tie_d2( "t_railroad_tie_d2" );
    static const ter_str_id ter_t_railroad_tie_h( "t_railroad_tie_h" );
    static const ter_str_id ter_t_railroad_tie_v( "t_railroad_tie_v" );
    static const ter_str_id ter_t_railroad_track( "t_railroad_track" );
    static const ter_str_id ter_t_railroad_track_d( "t_railroad_track_d" );
    static const ter_str_id ter_t_railroad_track_d1( "t_railroad_track_d1" );
    static const ter_str_id ter_t_railroad_track_d2( "t_railroad_track_d2" );
    static const ter_str_id ter_t_railroad_track_d_on_tie( "t_railroad_track_d_on_tie" );
    static const ter_str_id ter_t_railroad_track_h( "t_railroad_track_h" );
    static const ter_str_id ter_t_railroad_track_h_on_tie( "t_railroad_track_h_on_tie" );
    static const ter_str_id ter_t_railroad_track_on_tie( "t_railroad_track_on_tie" );
    static const ter_str_id ter_t_railroad_track_v( "t_railroad_track_v" );
    static const ter_str_id ter_t_railroad_track_v_on_tie( "t_railroad_track_v_on_tie" );
    static const ter_str_id ter_t_rootcellar( "t_rootcellar" );
    static const ter_str_id ter_t_sand( "t_sand" );
    static const ter_str_id ter_t_sandbox( "t_sandbox" );
    static const ter_str_id ter_t_sandmound( "t_sandmound" );
    static const ter_str_id ter_t_shrub( "t_shrub" );
    static const ter_str_id ter_t_shrub_blackberry( "t_shrub_blackberry" );
    static const ter_str_id ter_t_shrub_blackberry_harvested( "t_shrub_blackberry_harvested" );
    static const ter_str_id ter_t_shrub_blueberry( "t_shrub_blueberry" );
    static const ter_str_id ter_t_shrub_blueberry_harvested( "t_shrub_blueberry_harvested" );
    static const ter_str_id ter_t_shrub_grape( "t_shrub_grape" );
    static const ter_str_id ter_t_shrub_grape_harvested( "t_shrub_grape_harvested" );
    static const ter_str_id ter_t_shrub_huckleberry( "t_shrub_huckleberry" );
    static const ter_str_id ter_t_shrub_huckleberry_harvested( "t_shrub_huckleberry_harvested" );
    static const ter_str_id ter_t_shrub_hydrangea( "t_shrub_hydrangea" );
    static const ter_str_id ter_t_shrub_hydrangea_harvested( "t_shrub_hydrangea_harvested" );
    static const ter_str_id ter_t_shrub_lilac( "t_shrub_lilac" );
    static const ter_str_id ter_t_shrub_lilac_harvested( "t_shrub_lilac_harvested" );
    static const ter_str_id ter_t_shrub_peanut( "t_shrub_peanut" );
    static const ter_str_id ter_t_shrub_peanut_harvested( "t_shrub_peanut_harvested" );
    static const ter_str_id ter_t_shrub_raspberry( "t_shrub_raspberry" );
    static const ter_str_id ter_t_shrub_raspberry_harvested( "t_shrub_raspberry_harvested" );
    static const ter_str_id ter_t_shrub_rose( "t_shrub_rose" );
    static const ter_str_id ter_t_shrub_rose_harvested( "t_shrub_rose_harvested" );
    static const ter_str_id ter_t_shrub_strawberry( "t_shrub_strawberry" );
    static const ter_str_id ter_t_shrub_strawberry_harvested( "t_shrub_strawberry_harvested" );
    static const ter_str_id ter_t_slide( "t_slide" );
    static const ter_str_id ter_t_stump( "t_stump" );
    static const ter_str_id ter_t_trunk( "t_trunk" );
    static const ter_str_id ter_t_underbrush( "t_underbrush" );
    static const ter_str_id ter_t_underbrush_harvested( "t_underbrush_harvested" );

using ccb::internal::sounds_split::ensure_sound_state;
using ccb::internal::sounds_split::mark_sfx_timestamp;
using ccb::internal::sounds_split::sample_sfx_elapsed;
using ccb::internal::sounds_split::season_str;
using ccb::internal::sounds_split::SoundWorldState;

void sfx::generate_melee_sound( const ccb::sim::WorldRuntime *const world, const item &weapon,
                                const tripoint_bub_ms &source, const tripoint_bub_ms &target,
                                const bool hit, const bool targ_mon, std::string_view material )
{
    if( test_mode || world == nullptr ) {
        return;
    }
    ccb::sim::session::process_queued_sounds();
    const int heard_volume = get_heard_volume( world, source );
    const ccb::sim::WorldRuntime &rt = *world;
    const npc *np = ( *rt.creatures() ).creature_at<npc>( source );
    const bool from_npc = np != nullptr;
    const int weapon_volume = weapon.is_null() ? 0 : weapon.volume() / 250_ml;
    const skill_id weapon_skill = weapon.is_null() ? skill_unarmed : ccb::domains::items::melee_skill( weapon );
    std::string skill_variant;
    if( weapon_skill == skill_bashing ) {
        skill_variant = weapon_volume > 8 ? "big_bash" : "small_bash";
    } else if( weapon_skill == skill_cutting ) {
        skill_variant = weapon_volume > 6 ? "big_cutting" : "small_cutting";
    } else if( weapon_skill == skill_stabbing ) {
        skill_variant = weapon_volume > 4 ? "big_stabbing" : "small_stabbing";
    } else if( weapon_skill == skill_unarmed ) {
        skill_variant = "unarmed";
    } else {
        skill_variant = "default";
    }

    // Capture all world context at the authoritative action, before scheduling.
    const time_point now = calendar::now( rt );
    const std::string season = season_str( season_of_year( rt, now ) );
    const bool indoors = !is_creature_outside( rt.player() );
    const bool night = is_night( rt, now );
    const std::string weapon_variant = weapon.typeId().str();
    ccb::sim::session::MeleeSoundSequenceSpec sequence;
    sequence.weapon_volume = weapon_volume;
    sequence.target_monster = targ_mon;
    sequence.swing = { "melee_swing", weapon_variant, season, indoors, night,
                       from_npc ? std::max( heard_volume - 30, 0 ) : heard_volume,
                       from_npc ? units::to_degrees( get_heard_angle( world, source ) ) : 0.0,
                       0U
                     };
    if( !has_exact_variant_sound( sequence.swing.id, weapon_variant, season, indoors, night ) ) {
        sequence.swing.variant = skill_variant;
    }
    if( hit ) {
        sequence.hit = sequence.swing;
        sequence.hit->id = targ_mon && material == "steel" ? "melee_hit_metal" : "melee_hit_flesh";
        sequence.hit->variant = has_exact_variant_sound( sequence.hit->id, weapon_variant,
                                season, indoors, night ) ? weapon_variant : skill_variant;
        sequence.hit->volume = from_npc ? std::max( heard_volume - 20, 0 ) : heard_volume;
        sequence.hit->angle_degrees = units::to_degrees( get_heard_angle( world, target ) );
    }
    ccb::sim::session::queue_melee_sound( std::move( sequence ) );
}

void sfx::do_projectile_hit( const Creature &target )
{
    if( test_mode || target.world() == nullptr ) {
        return;
    }

    const ccb::sim::WorldRuntime &rt = *target.world();
    const int heard_volume = sfx::get_heard_volume( &rt, target.pos_bub() );
    const units::angle angle = get_heard_angle( &rt, target.pos_bub() );
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const Character &player_character = rt.player();
    const bool indoors = !is_creature_outside( player_character );
    const bool night = is_night( rt, now );
    if( const monster *mon_ptr = target.as_monster() ) {
        const monster &mon = *mon_ptr;
        static const std::set<material_id> fleshy = {
            material_flesh,
            material_hflesh,
            material_iflesh,
            material_veggy,
            material_bone,
        };
        const bool is_fleshy = std::any_of( fleshy.begin(), fleshy.end(), [&mon]( const material_id & m ) {
            return mon.made_of( m );
        } );

        if( !is_fleshy && mon.made_of( material_stone ) ) {
            play_variant_sound( "bullet_hit", "hit_wall", seas_str, indoors, night,
                                heard_volume, angle, 0.8, 1.2 );
            return;
        } else if( !is_fleshy && mon.made_of( material_steel ) ) {
            play_variant_sound( "bullet_hit", "hit_metal", seas_str, indoors, night,
                                heard_volume, angle, 0.8, 1.2 );
            return;
        } else {
            play_variant_sound( "bullet_hit", "hit_flesh", seas_str, indoors, night,
                                heard_volume, angle, 0.8, 1.2 );
            return;
        }
    }
    play_variant_sound( "bullet_hit", "hit_flesh", seas_str, indoors, night,
                        heard_volume, angle, 0.8, 1.2 );
}

void sfx::do_player_death_hurt( const Character &target, bool death )
{
    if( test_mode || target.world() == nullptr ) {
        return;
    }

    const ccb::sim::WorldRuntime &rt = *target.world();
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const Character &player_character = rt.player();
    const bool indoors = !is_creature_outside( player_character );
    const bool night = is_night( rt, now );
    int heard_volume = get_heard_volume( &rt, target.pos_bub() );
    const bool male = target.identity().male;
    if( !male && !death ) {
        play_variant_sound( "deal_damage", "hurt_f", seas_str, indoors, night, heard_volume );
    } else if( male && !death ) {
        play_variant_sound( "deal_damage", "hurt_m", seas_str, indoors, night, heard_volume );
    } else if( !male && death ) {
        play_variant_sound( "clean_up_at_end", "death_f", seas_str, indoors, night, heard_volume );
    } else if( male && death ) {
        play_variant_sound( "clean_up_at_end", "death_m", seas_str, indoors, night, heard_volume );
    }
}

void sfx::do_danger_music( const ccb::sim::WorldRuntime *const world )
{
    if( test_mode || world == nullptr ) {
        return;
    }

    const ccb::sim::WorldRuntime &rt = *world;
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    Character &player_character = rt.player();
    const bool indoors = !is_creature_outside( player_character );
    const bool night = is_night( rt, now );
    SoundWorldState &state = ensure_sound_state( rt );
    if( player_character.in_sleep_state() && !state.audio_muted ) {
        fade_audio_channel( channel::any, 100 );
        state.audio_muted = true;
        return;
    } else if( ( player_character.in_sleep_state() && state.audio_muted ) ||
               is_channel_playing( channel::chainsaw_theme ) ) {
        fade_audio_group( group::context_themes, 1000 );
        return;
    }
    state.audio_muted = false;
    int hostiles = 0;
    for( Creature *&critter : ccb::domains::character::get_visible_creatures( player_character,  40 ) ) {
        if( player_character.attitude_to( *critter ) == Creature::Attitude::HOSTILE ) {
            hostiles++;
        }
    }
    if( hostiles == state.prev_hostiles ) {
        return;
    }
    if( hostiles <= 4 ) {
        fade_audio_group( group::context_themes, 1000 );
        state.prev_hostiles = hostiles;
        return;
    } else if( hostiles >= 5 && hostiles <= 9 && !is_channel_playing( channel::danger_low_theme ) ) {
        fade_audio_group( group::context_themes, 1000 );
        play_ambient_variant_sound( "danger_low", "default", seas_str, indoors,
                                    night, 100, channel::danger_low_theme, 1000 );
        state.prev_hostiles = hostiles;
        return;
    } else if( hostiles >= 10 && hostiles <= 14 &&
               !is_channel_playing( channel::danger_medium_theme ) ) {
        fade_audio_group( group::context_themes, 1000 );
        play_ambient_variant_sound( "danger_medium", "default", seas_str, indoors,
                                    night, 100, channel::danger_medium_theme, 1000 );
        state.prev_hostiles = hostiles;
        return;
    } else if( hostiles >= 15 && hostiles <= 19 && !is_channel_playing( channel::danger_high_theme ) ) {
        fade_audio_group( group::context_themes, 1000 );
        play_ambient_variant_sound( "danger_high", "default", seas_str, indoors,
                                    night, 100, channel::danger_high_theme, 1000 );
        state.prev_hostiles = hostiles;
        return;
    } else if( hostiles >= 20 && !is_channel_playing( channel::danger_extreme_theme ) ) {
        fade_audio_group( group::context_themes, 1000 );
        play_ambient_variant_sound( "danger_extreme", "default", seas_str, indoors,
                                    night, 100, channel::danger_extreme_theme, 1000 );
        state.prev_hostiles = hostiles;
        return;
    }
    state.prev_hostiles = hostiles;
}


void sfx::do_low_stamina_sfx( const ccb::sim::WorldRuntime *const world )
{
    if( test_mode || world == nullptr ) {
        return;
    }

    const ccb::sim::WorldRuntime &rt = *world;
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    Character &player_character = rt.player();
    const bool indoors = !is_creature_outside( player_character );
    const bool night = is_night( rt, now );
    /*15: Stamina 75%
    16: Stamina 50%
    17: Stamina 25%*/
    if( player_character.get_stamina() >= player_character.get_stamina_max() * .75 ) {
        fade_audio_group( group::low_stamina, 2000 );
        return;
    } else if( player_character.get_stamina() <= player_character.get_stamina_max() * .74 &&
               player_character.get_stamina() >= player_character.get_stamina_max() * .5 &&
               player_character.identity().male && !is_channel_playing( channel::stamina_75 ) ) {
        fade_audio_group( group::low_stamina, 1000 );
        play_ambient_variant_sound( "plmove", "fatigue_m_low", seas_str, indoors,
                                    night, 100, channel::stamina_75, 1000 );
        return;
    } else if( player_character.get_stamina() <= player_character.get_stamina_max() * .49 &&
               player_character.get_stamina() >= player_character.get_stamina_max() * .25 &&
               player_character.identity().male && !is_channel_playing( channel::stamina_50 ) ) {
        fade_audio_group( group::low_stamina, 1000 );
        play_ambient_variant_sound( "plmove", "fatigue_m_med", seas_str, indoors,
                                    night, 100, channel::stamina_50, 1000 );
        return;
    } else if( player_character.get_stamina() <= player_character.get_stamina_max() * .24 &&
               player_character.get_stamina() >= 0 && player_character.identity().male &&
               !is_channel_playing( channel::stamina_35 ) ) {
        fade_audio_group( group::low_stamina, 1000 );
        play_ambient_variant_sound( "plmove", "fatigue_m_high", seas_str, indoors,
                                    night, 100, channel::stamina_35, 1000 );
        return;
    } else if( player_character.get_stamina() <= player_character.get_stamina_max() * .74 &&
               player_character.get_stamina() >= player_character.get_stamina_max() * .5 &&
               !player_character.identity().male && !is_channel_playing( channel::stamina_75 ) ) {
        fade_audio_group( group::low_stamina, 1000 );
        play_ambient_variant_sound( "plmove", "fatigue_f_low", seas_str, indoors,
                                    night, 100, channel::stamina_75, 1000 );
        return;
    } else if( player_character.get_stamina() <= player_character.get_stamina_max() * .49 &&
               player_character.get_stamina() >= player_character.get_stamina_max() * .25 &&
               !player_character.identity().male && !is_channel_playing( channel::stamina_50 ) ) {
        fade_audio_group( group::low_stamina, 1000 );
        play_ambient_variant_sound( "plmove", "fatigue_f_med", seas_str, indoors,
                                    night, 100, channel::stamina_50, 1000 );
        return;
    } else if( player_character.get_stamina() <= player_character.get_stamina_max() * .24 &&
               player_character.get_stamina() >= 0 && !player_character.identity().male &&
               !is_channel_playing( channel::stamina_35 ) ) {
        fade_audio_group( group::low_stamina, 1000 );
        play_ambient_variant_sound( "plmove", "fatigue_f_high", seas_str, indoors,
                                    night, 100, channel::stamina_35, 1000 );
        return;
    }
}


void sfx::do_hearing_loss( int turns, const ccb::sim::WorldRuntime *const world )
{
    if( test_mode || world == nullptr ) {
        return;
    }

    const ccb::sim::WorldRuntime &rt = *world;
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( rt.player() );
    const bool night = is_night( rt, now );
    set_sfx_volume_multiplier( &rt, 0.1f );
    fade_audio_group( group::weather, 50 );
    fade_audio_group( group::time_of_day, 50 );
    // Negative duration is just insuring we stay in sync with player condition,
    // don't play any of the sound effects for going deaf.
    if( turns == -1 ) {
        return;
    }
    play_variant_sound( "environment", "deafness_shock", seas_str, indoors, night, 100 );
    play_variant_sound( "environment", "deafness_tone_start", seas_str, indoors, night, 100 );
    if( turns <= 35 ) {
        play_ambient_variant_sound( "environment", "deafness_tone_light", seas_str,
                                    indoors, night, 90, channel::deafness_tone, 100 );
    } else if( turns <= 90 ) {
        play_ambient_variant_sound( "environment", "deafness_tone_medium", seas_str,
                                    indoors, night, 90, channel::deafness_tone, 100 );
    } else if( turns >= 91 ) {
        play_ambient_variant_sound( "environment", "deafness_tone_heavy", seas_str,
                                    indoors, night, 90, channel::deafness_tone, 100 );
    }
}


void sfx::remove_hearing_loss( const ccb::sim::WorldRuntime *const world )
{
    if( test_mode ) {
        return;
    }
    stop_sound_effect_fade( channel::deafness_tone, 300 );
    set_sfx_volume_multiplier( world, 1.0f );
    do_ambient( world );
}

namespace
{

std::string_view classify_footstep_terrain_variant( const ter_str_id &terrain )
{
    static const std::set<ter_str_id> grass = {
        ter_t_grass,
        ter_t_shrub,
        ter_t_shrub_peanut,
        ter_t_shrub_peanut_harvested,
        ter_t_shrub_blueberry,
        ter_t_shrub_blueberry_harvested,
        ter_t_shrub_strawberry,
        ter_t_shrub_strawberry_harvested,
        ter_t_shrub_blackberry,
        ter_t_shrub_blackberry_harvested,
        ter_t_shrub_huckleberry,
        ter_t_shrub_huckleberry_harvested,
        ter_t_shrub_raspberry,
        ter_t_shrub_raspberry_harvested,
        ter_t_shrub_grape,
        ter_t_shrub_grape_harvested,
        ter_t_shrub_rose,
        ter_t_shrub_rose_harvested,
        ter_t_shrub_hydrangea,
        ter_t_shrub_hydrangea_harvested,
        ter_t_shrub_lilac,
        ter_t_shrub_lilac_harvested,
        ter_t_underbrush,
        ter_t_underbrush_harvested,
        ter_t_moss,
        ter_t_grass_white,
        ter_t_grass_long,
        ter_t_grass_tall,
        ter_t_grass_dead,
        ter_t_grass_golf,
        ter_t_golf_hole,
        ter_t_trunk,
        ter_t_stump,
    };
    static const std::set<ter_str_id> dirt = {
        ter_t_dirt,
        ter_t_dirtmound,
        ter_t_dirtmoundfloor,
        ter_t_sand,
        ter_t_clay,
        ter_t_dirtfloor,
        ter_t_palisade_gate_o,
        ter_t_sandbox,
        ter_t_claymound,
        ter_t_sandmound,
        ter_t_rootcellar,
        ter_t_railroad_rubble,
        ter_t_railroad_track,
        ter_t_railroad_track_h,
        ter_t_railroad_track_v,
        ter_t_railroad_track_d,
        ter_t_railroad_track_d1,
        ter_t_railroad_track_d2,
        ter_t_railroad_tie,
        ter_t_railroad_tie_d,
        ter_t_railroad_tie_h,
        ter_t_railroad_tie_v,
        ter_t_railroad_track_on_tie,
        ter_t_railroad_track_h_on_tie,
        ter_t_railroad_track_v_on_tie,
        ter_t_railroad_track_d_on_tie,
        ter_t_railroad_tie_d1,
        ter_t_railroad_tie_d2,
        ter_t_forestfloor,
    };
    static const std::set<ter_str_id> metal = {
        ter_t_ov_smreb_cage,
        ter_t_metal_floor,
        ter_t_grate,
        ter_t_bridge,
        ter_t_elevator,
        ter_t_guardrail_bg_dp,
        ter_t_slide,
        ter_t_conveyor,
    };
    static const std::set<ter_str_id> chain_fence = {
        ter_t_chainfence,
    };

    const ter_str_id canonical = north_america::canonical_soil( terrain.id() ).id();
    if( grass.count( canonical ) > 0 ) {
        return "walk_grass";
    }
    if( dirt.count( canonical ) > 0 ) {
        return "walk_dirt";
    }
    if( metal.count( terrain ) > 0 ) {
        return "walk_metal";
    }
    if( chain_fence.count( terrain ) > 0 ) {
        return "clear_obstacle";
    }
    return "walk_tarmac";
}

} // namespace

void sfx::do_footstep( const Character &ch )
{
    const ccb::sim::WorldRuntime *const rt = ch.world();
    if( test_mode || rt == nullptr || rt->active_map_context() == nullptr ) {
        return;
    }
    const map &here = rt->current_map();

    const auto sfx_time = sample_sfx_elapsed( *rt );
    if( std::chrono::duration_cast<std::chrono::milliseconds> ( sfx_time ).count() > 400 ) {
        int heard_volume = sfx::get_heard_volume( rt, ch.pos_bub() );

        if( heard_volume <= 0 ) {
            return;
        }

        units::angle heard_angle = &ch != rt->primary_character() ?
                                   sfx::get_heard_angle( rt, ch.pos_bub() ) : 0_degrees;
        const auto terrain = here.ter( ch.pos_bub() ).id();

        const auto play_plmove_sound_variant = [&]( std::string_view variant,
                                               std::string_view season,
                                               const std::optional<bool> &indoors,
        const std::optional<bool> &night ) {
            play_variant_sound( "plmove", variant, season, indoors, night,
                                heard_volume, heard_angle, 0.8, 1.2 );
            mark_sfx_timestamp( *rt );
        };

        auto veh_displayed_part = here.veh_at( ch.pos_bub() ).part_displayed();

        const time_point now = calendar::now( rt );
        const season_type seas = season_of_year( rt, now );
        const std::string seas_str = season_str( seas );
        const bool indoors = !is_creature_outside( ch );
        const bool night = is_night( rt, now );
        if( !veh_displayed_part && ( terrain->has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ||
                                     terrain->has_flag( ter_furn_flag::TFLAG_SHALLOW_WATER ) ) ) {
            play_plmove_sound_variant( "walk_water", seas_str, indoors, night );
            return;
        }
        if( ccb::domains::character::is_barefoot( ch ) ) {
            play_plmove_sound_variant( "walk_barefoot", seas_str, indoors, night );
            return;
        }
        if( veh_displayed_part ) {
            const std::string &part_id = veh_displayed_part->part().info().id.str();
            if( has_variant_sound( "plmove", part_id, seas_str, indoors, night ) ) {
                play_plmove_sound_variant( part_id, seas_str, indoors, night );
            } else if( veh_displayed_part->has_feature( VPFLAG_AISLE ) ) {
                play_plmove_sound_variant( "walk_tarmac", seas_str, indoors, night );
            } else {
                play_plmove_sound_variant( "clear_obstacle", seas_str, indoors, night );
            }
            return;
        }
        if( sfx::has_variant_sound( "plmove", terrain.str(), seas_str, indoors, night ) ) {
            play_plmove_sound_variant( terrain.str(), seas_str, indoors, night );
            return;
        }

        play_plmove_sound_variant( classify_footstep_terrain_variant( terrain ), seas_str, indoors, night );
    }
}

void sfx::do_obstacle( const ccb::sim::WorldRuntime *const world, std::string_view obst )
{
    if( test_mode || world == nullptr ) {
        return;
    }

    const auto sfx_time = sample_sfx_elapsed( *world );
    if( std::chrono::duration_cast<std::chrono::milliseconds> ( sfx_time ).count() > 400 ) {
        const ccb::sim::WorldRuntime &rt = *world;
        const Character &player_character = rt.player();
        const time_point now = calendar::now( rt );
        const season_type seas = season_of_year( rt, now );
        const std::string seas_str = season_str( seas );
        const bool indoors = !is_creature_outside( player_character );
        const bool night = is_night( rt, now );
        int heard_volume = sfx::get_heard_volume( &rt, player_character.pos_bub() );
        if( sfx::has_variant_sound( "plmove", obst, seas_str, indoors, night ) ) {
            play_variant_sound( "plmove", obst, seas_str, indoors, night,
                                heard_volume, 0_degrees, 0.8, 1.2 );
        } else if( const ter_str_id obst_id( obst ); obst_id.is_valid() &&
                   ( obst_id->has_flag( ter_furn_flag::TFLAG_SHALLOW_WATER ) ||
                     obst_id->has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) ) {
            play_variant_sound( "plmove", "walk_water", seas_str, indoors, night,
                                heard_volume, 0_degrees, 0.8, 1.2 );
        } else {
            play_variant_sound( "plmove", "clear_obstacle", seas_str, indoors,
                                night, heard_volume, 0_degrees, 0.8, 1.2 );
        }
        // prevent footsteps from triggering
        mark_sfx_timestamp( *world );
    }
}

#endif // defined(SDL_SOUND)
