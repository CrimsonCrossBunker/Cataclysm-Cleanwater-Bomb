#include <algorithm>
#include "sim/prompts/inventory_prompt_port.h"
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/items/game_inventory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "domains/combat/kill_tracker.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/spell_impact.h"
#include "domains/systems/magic_spell_effect_helpers.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/items/pickup.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/character/player_control.h"
#include "domains/systems/magic_spell_effect_split_internal.h"

static const efftype_id effect_pet( "pet" );
static const flag_id json_flag_FIT( "FIT" );
static const itype_id itype_fertilizer( "fertilizer" );
static const json_character_flag json_flag_INSENSITIVITY( "INSENSITIVITY" );
static const json_character_flag json_flag_NUMB( "NUMB" );
static const json_character_flag json_flag_PRED1( "PRED1" );
static const json_character_flag json_flag_PRED2( "PRED2" );
static const json_character_flag json_flag_PRED3( "PRED3" );
static const json_character_flag json_flag_PRED4( "PRED4" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const morale_type morale_killed_monster( "morale_killed_monster" );
static const mtype_id mon_blob( "mon_blob" );
static const mtype_id mon_blob_brain( "mon_blob_brain" );
static const mtype_id mon_blob_large( "mon_blob_large" );
static const mtype_id mon_blob_small( "mon_blob_small" );
static const species_id species_SLIME( "SLIME" );
static const trait_id trait_PACIFIST( "PACIFIST" );

void spell_effect::spawn_ethereal_item( const spell &sp, Creature &caster,
                                        const tripoint_bub_ms &center )
{
    Character *character_at_target = ( caster.world() != nullptr && caster.world()->creatures() != nullptr ) ?
                                     caster.world()->creatures()->creature_at<Character>( center ) :
                                     nullptr;

    std::vector<item> granted;

    int count = std::max( 1, sp.damage( caster ) );
    for( int i = 0; i < count; i++ ) {
        if( sp.has_flag( spell_flag::SPAWN_GROUP ) ) {
            std::vector<item> group_items = item_group::items_from( item_group_id( sp.effect_data() ),
                                            calendar::now( caster.world() ) );
            granted.insert( granted.end(), group_items.begin(), group_items.end() );
        } else {
            granted.emplace_back( itype_id( sp.effect_data() ), calendar::now( caster.world() ) );
        }
    }

    if( character_at_target != nullptr ) {
        for( item &it : granted ) {
            // Spawned items are ethereal unless permanent and max level. Comestibles are never ethereal.
            if( !it.is_comestible() && !sp.has_flag( spell_flag::PERMANENT_ALL_LEVELS ) &&
                !( sp.has_flag( spell_flag::PERMANENT ) && sp.is_max_level( caster ) ) ) {
                it.set_var( "ethereal", to_turns<int>( sp.duration_turns( caster ) ) );
                it.ethereal = true;
            }

            if( it.ethereal && character_at_target->is_wearing( it.typeId() ) ) {
                // Ethereal equipment already exists so just update its duration
                item *existing_item = ccb::domains::character::item_worn_with_id( *(character_at_target),  it.typeId() );
                existing_item->set_var( "ethereal", to_turns<int>( sp.duration_turns( caster ) ) );
            } else if( character_at_target->can_wear( it ).success() ) {
                it.set_flag( json_flag_FIT );
                character_at_target->wear_item( it, false );
            } else if( !character_at_target->has_wield_conflicts( it ) &&
                       !character_at_target->progression().martial_arts_data->keep_hands_free && //No wield if hands free
                       character_at_target->wield( it ) ) {
                // nothing to do
            } else {
                character_at_target->i_add( it );
            }
        }
    } else {
        for( item &it : granted ) {
            // Spawned items are ethereal unless permanent and max level. Comestibles are never ethereal.
            if( !it.is_comestible() && !sp.has_flag( spell_flag::PERMANENT_ALL_LEVELS ) &&
                !( sp.has_flag( spell_flag::PERMANENT ) && sp.is_max_level( caster ) ) ) {
                it.set_var( "ethereal", to_turns<int>( sp.duration_turns( caster ) ) );
                it.ethereal = true;
            }
            ccb::internal::magic_spell_effect_split::target_map( &caster ).add_item_or_charges( center, it );
        }
    }
    sp.make_sound( caster.pos_bub(), caster );
}

void spell_effect::recover_energy( const spell &sp, Creature &caster,
                                   const tripoint_bub_ms &target )
{
    // this spell is not appropriate for healing
    const int healing = sp.damage( caster );
    const std::string energy_source = sp.effect_data();
    // current limitation is that Character does not have stamina or power_level members
    Character *you = ( caster.world() != nullptr && caster.world()->creatures() != nullptr ) ?
                     caster.world()->creatures()->creature_at<Character>( target ) : nullptr;
    if( !you ) {
        return;
    }

    if( energy_source == "MANA" ) {
        you->progression().magic->mod_mana( *you, healing );
    } else if( energy_source == "STAMINA" ) {
        you->mod_stamina( healing );
    } else if( energy_source == "SLEEPINESS" ) {
        // sleepiness is backwards
        you->mod_sleepiness( -healing );
    } else if( energy_source == "BIONIC" ) {
        if( healing > 0 ) {
            ccb::domains::character::mod_power_level( *(you),  units::from_kilojoule( static_cast<std::int64_t>( healing ) ) );
        } else {
            you->mod_stamina( healing );
        }
    } else if( energy_source == "PAIN" ) {
        // pain is backwards
        if( sp.has_flag( spell_flag::PAIN_NORESIST ) ) {
            you->mod_pain_noresist( -healing );
        } else {
            you->mod_pain( -healing );
        }
    } else if( energy_source == "HEALTH" ) {
        you->mod_livestyle( healing );
    } else {
        debugmsg( "Invalid effect_str %s for spell %s", energy_source, sp.name() );
    }
    sp.make_sound( caster.pos_bub(), caster );
}

void spell_effect::timed_event( const spell &sp, Creature &caster, const tripoint_bub_ms & )
{
    const std::map<std::string, timed_event_type> timed_event_map{
        { "help", timed_event_type::HELP },
        { "spawn_wyrms", timed_event_type::SPAWN_WYRMS },
        { "amigara", timed_event_type::AMIGARA },
        { "roots_die", timed_event_type::ROOTS_DIE },
        { "temple_open", timed_event_type::TEMPLE_OPEN },
        { "temple_flood", timed_event_type::TEMPLE_FLOOD },
        { "temple_spawn", timed_event_type::TEMPLE_SPAWN },
        { "dim", timed_event_type::DIM },
        { "artifact_light", timed_event_type::ARTIFACT_LIGHT }
    };

    timed_event_type spell_event = timed_event_type::NONE;

    const auto iter = timed_event_map.find( sp.effect_data() );
    if( iter != timed_event_map.cend() ) {
        spell_event = iter->second;
    }

    sp.make_sound( caster.pos_bub(), caster );
    if( caster.world() != nullptr && caster.world()->timed_events() != nullptr ) {
        caster.world()->timed_events()->add( spell_event,
                                             calendar::now( caster.world() ) + sp.duration_turns( caster ) );
    }
}

static bool is_summon_friendly( const spell &sp, const ccb::sim::WorldRuntime *world )
{
    const bool hostile = sp.has_flag( spell_flag::HOSTILE_SUMMON );
    bool friendly = !hostile;
    if( sp.has_flag( spell_flag::HOSTILE_50 ) ) {
        friendly = friendly && ccb::sim::random::range( world,  0, 1000 ) < 500;
    }
    return friendly;
}

static bool add_summoned_mon( const tripoint_bub_ms &pos, const time_duration &time,
                              const spell &sp, Creature &caster )
{
    std::string monster_id = sp.effect_data();

    // Spawn a monster from a group, or a specific monster ID
    if( sp.has_flag( spell_flag::SPAWN_GROUP ) ) {
        const mongroup_id group_id( sp.effect_data() );
        monster_id = MonsterGroupManager::GetRandomMonsterFromGroup( group_id, caster.world() ).str();
    }

    const mtype_id mon_id( monster_id );
    monster *const mon_ptr = caster.world() != nullptr ?
                             ccb::domains::game::place_critter_at( *caster.world(), mon_id, pos ) : nullptr;

    if( !mon_ptr ) {
        return false;
    }
    const bool permanent = sp.has_flag( spell_flag::PERMANENT );
    monster &spawned_mon = *mon_ptr;
    if( is_summon_friendly( sp, spawned_mon.world() ) ) {
        spawned_mon.friendly = INT_MAX;
    } else {
        spawned_mon.friendly = 0;
    }
    if( !permanent ) {
        spawned_mon.set_summon_time( time );
    }
    spawned_mon.no_extra_death_drops = !sp.has_flag( spell_flag::SPAWN_WITH_DEATH_DROPS );
    spawned_mon.no_corpse_quiet = sp.has_flag( spell_flag::NO_CORPSE_QUIET );
    spawned_mon.set_summoner( &caster );
    return true;
}

void spell_effect::spawn_summoned_monster( const spell &sp, Creature &caster,
        const tripoint_bub_ms &target )
{
    std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    // this should never be negative, but this'll keep problems from happening
    size_t num_mons = std::abs( sp.damage( caster ) );
    const time_duration summon_time = sp.duration_turns( caster );
    while( num_mons > 0 && !area.empty() ) {
        const size_t mon_spot = ccb::sim::random::range( caster.world(),  0, area.size() - 1 );
        auto iter = area.begin();
        std::advance( iter, mon_spot );
        if( add_summoned_mon( *iter, summon_time, sp, caster ) ) {
            num_mons--;
            sp.make_sound( *iter, caster );
        }
        // whether or not we succeed in spawning a monster, we don't want to try this tripoint again
        area.erase( iter );
    }
}

void Character::claim_vehicle_ownership( vehicle &veh ) const
{
    veh.set_owner( *this );
}

void spell_effect::spawn_summoned_vehicle( const spell &sp, Creature &caster,
        const tripoint_bub_ms &target )
{
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    if( here.veh_at( target ) ) {
        caster.add_msg_if_player( m_bad, _( "There is already a vehicle there." ) );
        return;
    }
    if( vehicle *veh = here.add_vehicle( sp.summon_vehicle_id(), target, -90_degrees,
                                         100, veh_spawn_status::PRISTINE, false, true ) ) {
        ccb::domains::vehicles::interaction::unlock( *(veh) );
        veh->magic = true;
        if( !sp.has_flag( spell_flag::PERMANENT ) ) {
            veh->summon_time_limit = sp.duration_turns( caster );
        }
        caster.claim_vehicle_ownership( *veh );
    }
}

void spell_effect::recharge_vehicle( const spell &sp, Creature &caster,
                                     const tripoint_bub_ms &target )
{
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    optional_vpart_position v_part_pos = here.veh_at( target );
    if( !v_part_pos ) {
        caster.add_msg_if_player( m_bad, _( "There's no battery there." ) );
        return;
    }
    vehicle &veh = v_part_pos->vehicle();
    if( sp.damage( caster ) >= 0 ) {
        ccb::domains::vehicles::power_grid::charge_battery( veh,  here, sp.damage( caster ), false );
    } else {
        ccb::domains::vehicles::power_grid::discharge_battery( veh,  here, -sp.damage( caster ), false );
    }
}

void spell_effect::fertilize_plant( const spell &sp, Creature &caster,
                                    const tripoint_bub_ms &target )
{

    std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    Character *planter = caster.as_character();
    if( planter == nullptr ) {
        return;
    }
    for( const tripoint_bub_ms &tile : area ) {
        // Spell fertilization is a separate, repeatable growth-acceleration effect.
        // It only requires a plant with a seed; it does not share the normal
        // fertilization limits (maturity, already-fertilized, etc.).
        if( !here.has_flag_furn( ter_furn_flag::TFLAG_PLANT, tile ) ) {
            continue;
        }

        // Synchronize before reading / mutating the authoritative effective growth time.
        ccb::domains::maps::grow_plant( here,  tile );

        item *synced_seed = iexamine::get_seed_at( here, tile );
        if( synced_seed == nullptr ) {
            continue;
        }

        const furn_t &furn = here.furn( tile ).obj();
        if( furn.plant == nullptr || synced_seed->type == nullptr ||
            synced_seed->type->seed == nullptr ) {
            continue;
        }
        const float growth_multiplier = furn.plant->growth_multiplier;
        const float crop_growth_speed = ::options_manager::get_option<float>(
                                              caster.world() != nullptr ? caster.world()->options() :
                                              DynamicDataLoader::get_instance().options(),
                                              "CROP_GROWTH_SPEED" );
        const time_duration current_effective = iexamine::get_plant_effective_growth_time(
                *synced_seed, growth_multiplier, calendar::now( here.world() ) );

        // Spell fertilization advances the plant by a fixed percentage of its
        // total growth duration, independent of the world crop growth speed option.
        const std::vector<time_duration> &thresholds =
            synced_seed->type->seed->get_cumulative_stage_thresholds();
        const time_duration total_growth_time = thresholds.empty() ? 0_seconds : thresholds.back();
        const float advance_pct = static_cast<float>( sp.damage( caster ) ) / 100.0f;
        const time_duration advance = total_growth_time * advance_pct;
        const time_duration new_effective = current_effective + advance;

        iexamine::set_plant_effective_growth_time( *synced_seed, new_effective,
                growth_multiplier, crop_growth_speed );

        // Apply any stage advances immediately.
        ccb::domains::maps::grow_plant( here,  tile );

        // Re-fetch the seed in case grow_plant / EOCs moved or removed it.
        synced_seed = iexamine::get_seed_at( here, tile );
        if( synced_seed != nullptr ) {
            const furn_str_id furn_id = here.furn( tile ).id();
            if( caster.world() != nullptr && caster.world()->events() != nullptr ) {
                caster.world()->events()->send<event_type::character_fertilizes_plant>(
                    planter->getID(), here.get_abs( tile ).raw(), synced_seed->typeId(), furn_id,
                    itype_fertilizer, to_turns<int>( advance ) );
            }

            const int stage_idx = iexamine::get_plant_current_stage_idx_from_effective( here, tile );
            const std::string stage = stage_idx >= 0 ?
                                      synced_seed->type->seed->get_growth_stages()[stage_idx].first.str() : "";
            const std::map<std::string, std::string> string_ctx = {
                { "fertilizer_id", itype_fertilizer.str() }
            };
            const std::map<std::string, double> num_ctx = {
                { "reduction_turns", static_cast<double>( to_turns<int>( advance ) ) },
                { "actor_is_npc", !( planter->world() != nullptr && planter->world()->controls() != nullptr ? planter->world()->controls()->controlled( *planter ) : planter->has_native_player_control() ) ? 1.0 : 0.0 }
            };
            iexamine::run_plant_lifecycle_event(
                "fertilize", *planter, here, tile, *synced_seed,
                stage, stage, string_ctx, num_ctx );
        }

    }
}

void spell_effect::charm_monster( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &potential_target : area ) {
        if( !sp.is_valid_target( caster, potential_target ) ) {
            continue;
        }
        monster *mon = creatures.creature_at<monster>( potential_target );
        if( !mon ) {
            continue;
        }
        sp.make_sound( potential_target, caster );
        bool success = false;
        if( ( mon->friendly == 0 || ( mon->friendly != 0 && sp.has_flag( spell_flag::RECHARM ) ) ) &&
            mon->get_hp() <= sp.damage( caster ) ) {
            mon->unset_dest();
            mon->friendly += sp.duration( caster ) / 100;
            if( mon->friendly != -1 && sp.has_flag( spell_flag::CHARM_PET ) ) {
                mon->friendly = -1;
                mon->add_effect( effect_pet, 1_turns, true );
            }
            success = true;
        }
        if( success ) {
            add_msg_if_player_sees( wr, potential_target, m_good, _( "You charm the %s!" ),
                                    mon->name() );
        } else {
            add_msg_if_player_sees( wr, potential_target, m_bad,
                                    _( "The %s resists your charm attempt." ), mon->name() );
        }
    }
}

void spell_effect::add_trap( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    const trap_id tr_id( sp.effect_data() );
    if( here.tr_at( target ) == tr_null ) {
        here.trap_set( target, tr_id );
    }
}

void spell_effect::upgrade( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &aoe : area ) {
        monster *mon = creatures.creature_at<monster>( aoe );
        if( mon != nullptr && ccb::sim::random::range( caster.world(),  1, 10000 ) < sp.damage( caster ) ) {
            mon->allow_upgrade();
            mon->try_upgrade( false );
        }
    }
}

void spell_effect::guilt( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    const std::optional<mtype_id> caster_mtype_id = caster.monster_type_id();
    if( !caster_mtype_id ) {
        // only monsters cause the guilt morale effect
        return;
    }
    const mtype &caster_mtype = caster_mtype_id->obj();
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &aoe : area ) {
        Character *guilt_target = creatures.creature_at<Character>( aoe );
        if( guilt_target == nullptr ) {
            continue;
        }
        // there used to be a MAX_GUILT_DISTANCE here, but the spell's range will do this instead.
        const int kill_count = ccb::domains::character::get_kill_statistics( *
            ( guilt_target ) ).guilt_kill_count( *caster_mtype_id );
        // this is when the player stops caring altogether.
        const int max_kills = sp.damage( caster );
        // this determines how strong the morale penalty will be
        const int guilt_mult = sp.get_effective_level( caster.world() );

        // different message as we kill more of the same monster
        std::string msg;
        game_message_type msgtype = m_bad; // default guilt message type
        std::map<int, std::string> guilt_thresholds;
        guilt_thresholds[ ceil( max_kills * 0.25 ) ] = _( "You feel awful about killing %s." );
        guilt_thresholds[ ceil( max_kills * 0.5 ) ] = _( "You feel remorse for killing %s." );
        guilt_thresholds[ ceil( max_kills * 0.75 ) ] = _( "You feel guilty for killing %s." );
        guilt_thresholds[max_kills] = _( "You feel uneasy about killing %s." );

        Character &guy = *guilt_target;
        ccb::domains::character::record_mental_metric_guilt_kill( guy );
        if( guy.has_flag( json_flag_NUMB ) || guy.has_flag( json_flag_PSYCHOPATH ) ||
            guy.has_flag( json_flag_PRED3 ) || guy.has_flag( json_flag_PRED4 ) ||
            guy.has_flag( json_flag_INSENSITIVITY ) ) {
            // specially immune.
            return;
        }

        if( kill_count >= max_kills ) {
            // player no longer cares
            if( kill_count == max_kills ) {
                //~ Message after killing a lot of monsters which would normally affect the morale negatively. %s is the monster name, it most likely will be pluralized.
                guy.add_msg_if_player( m_good, _( "After killing so many bloody %s you no longer care "
                                                  "about their deaths anymore." ), caster_mtype.nname( max_kills ) );
            }
            return;
        } else if( guy.has_flag( json_flag_PRED1 ) ||
                   guy.has_flag( json_flag_PRED2 ) ) {
            msg = _( "Culling the weak is distasteful, but necessary." );
            msgtype = m_neutral;
        } else {
            for( const std::pair<const int, std::string> &guilt_threshold : guilt_thresholds ) {
                if( kill_count < guilt_threshold.first ) {
                    msg = guilt_threshold.second;
                    break;
                }
            }
        }

        guy.add_msg_if_player( msgtype, msg, caster.get_name() );

        float killRatio = static_cast<float>( kill_count ) / max_kills;
        int moraleMalus = -5 * guilt_mult * ( 1.0 - killRatio );
        const int maxMalus = -250 * ( 1.0 - killRatio );
        const time_duration duration = sp.duration_turns( caster ) * ( 1.0 - killRatio );
        const time_duration decayDelay = 3_hours * ( 1.0 - killRatio );

        bool shared_species = false;
        if( caster.is_dead_state() && caster.get_killer() != nullptr ) {
            for( const species_id &specie : caster_mtype.species ) {
                if( guy.in_species( specie ) ) {
                    shared_species = true;
                }
            }
        } else if( caster_mtype.in_species( species_id( sp.effect_data() ) ) ) {
            shared_species = true;
        }
        // killing your own kind hurts your soul more
        if( shared_species ) {
            moraleMalus *= 2;
        }
        if( guy.has_trait( trait_PACIFIST ) ) {
            moraleMalus *= 5;
        }
        // cullers feel less bad about killing
        else if( guy.has_flag( json_flag_PRED1 ) ) {
            moraleMalus /= 4;
        }
        // hunters feel less bad about killing
        else if( guy.has_flag( json_flag_PRED2 ) ) {
            moraleMalus /= 5;
        }
        guy.add_morale( morale_killed_monster, moraleMalus, maxMalus, duration, decayDelay );
    }
}

void spell_effect::fungalize( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    fungal_effects fe;
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    for( const tripoint_bub_ms &aoe : area ) {
        fe.fungalize( here, aoe, &caster, sp.damage( caster ) / 10000.0 );
    }
}

void spell_effect::mutate( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &potential_target : area ) {
        if( !sp.is_valid_target( caster, potential_target ) ) {
            continue;
        }
        Character *guy = creatures.creature_at<Character>( potential_target );
        if( !guy ) {
            continue;
        }
        // 10000 represents 100.00% to increase granularity without swapping everything to a float
        if( sp.damage( caster ) < ccb::sim::random::range( ( guy != nullptr ? guy->world() : nullptr ),  1,
                10000 ) ) {
            // chance failure! but keep trying for other targets
            continue;
        }
        if( sp.effect_data().empty() ) {
            guy->mutate();
        } else {
            if( sp.has_flag( spell_flag::MUTATE_TRAIT ) ) {
                guy->mutate_towards( trait_id( sp.effect_data() ) );
            } else {
                guy->mutate_category( mutation_category_id( sp.effect_data() ) );
            }
        }
        sp.make_sound( potential_target, caster );
    }
}

void spell_effect::bash( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    for( const tripoint_bub_ms &potential_target : area ) {
        if( !sp.is_valid_target( caster, potential_target ) ) {
            continue;
        }
        // the bash already makes noise, so no need for spell::make_sound()
        ccb::domains::maps::bash( here,  potential_target, sp.damage( caster ), sp.has_flag( spell_flag::SILENT ) );
    }
}

void spell_effect::slime_split_on_death( const spell &sp, Creature &caster,
        const tripoint_bub_ms &target )
{
    sp.make_sound( target, caster );
    int mass = caster.get_speed_base();
    if( caster.monster_type_id() == mon_blob_brain ) {
        mass += mass;
    }
    const int radius = sp.aoe( caster );
    std::vector<tripoint_bub_ms> pts = closest_points_first( caster.pos_bub(), radius );
    std::vector<monster *> summoned_slimes;
    const bool permanent = sp.has_flag( spell_flag::PERMANENT );
    // Make sure the creature has enough mass to create new slimes
    if( mass >= mon_blob_small->speed / 2 ) {
        for( const tripoint_bub_ms &dest : pts ) {
            // Fall back to small slimes if no bigger smile is chosen
            mtype_id slime_id = mon_blob_small;
            if( mass > mon_blob_large->speed + 20 && ccb::sim::random::chance( caster.world(),  3 ) ) {
                // 33% chance of spawning a big slime if enough mass
                slime_id = mon_blob_large;
            } else if( mass > mon_blob->speed + 20 && ccb::sim::random::chance( caster.world(),  2 ) ) {
                // 50% chance of spawning a slime if enough mass
                slime_id = mon_blob;
            }

            shared_ptr_fast<monster> mon = make_shared_fast<monster>( slime_id );
            mon->bind_world( caster.world() );
            mon->ammo = mon->type->starting_ammo;
            if( caster.world() != nullptr && mon->will_move_to( dest ) && mon->know_danger_at( dest ) ) {
                if( monster *const blob = ccb::domains::game::place_critter_around( *caster.world(), mon, dest,
                                          0 ) ) {
                    sp.make_sound( dest, caster );
                    if( !permanent ) {
                        blob->set_summon_time( sp.duration_turns( caster ) );
                    }
                    if( caster.script_actor_kind() == "monster" ) {
                        caster.bind_monster_as_ally( *blob );
                    }
                    const int used_mass = std::min( mass, slime_id->speed - 15 );
                    mass -= used_mass;
                    blob->set_speed_base( used_mass );
                    blob->no_extra_death_drops = !sp.has_flag( spell_flag::SPAWN_WITH_DEATH_DROPS );
                    summoned_slimes.push_back( mon.get() );
                    if( mass < mon_blob_small->speed / 2 ) {
                        break;
                    }
                }
            }
        }
    }

    // Divide remaining mass between summoned slimes
    if( mass > 0 && !summoned_slimes.empty() ) {
        const int mass_per_mob = mass / summoned_slimes.size();
        for( monster *slime : summoned_slimes ) {
            slime->set_speed_base( slime->get_speed_base() + mass_per_mob );
            mass -= mass_per_mob;
        }
    }

    // Last resort: Find a slime nearby that will absorb part of this mass
    if( mass > 3 && caster.world() != nullptr && caster.world()->creatures() != nullptr ) {
        for( const tripoint_bub_ms &dest : pts ) {
            if( monster *mon = caster.world()->creatures()->creature_at<monster>( dest ) ) {
                if( mon->type->in_species( species_SLIME ) ) {
                    // The mass discarded here should prevent issues when surrounded
                    // by big blobs that keep trading mass and spawning medium slimes
                    // over and over.
                    mon->set_speed_base( mon->get_speed_base() + mass - 3 );
                    return;
                }
            }
        }
    }
}
