#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/messages.h"
#include "domains/systems/rng.h"

static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_emp( "emp" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_supercharged( "supercharged" );
static const emit_id emit_emit_shock_cloud( "emit_shock_cloud" );
static const emit_id emit_emit_shock_cloud_big( "emit_shock_cloud_big" );
static const flag_id json_flag_FILTHY( "FILTHY" );
static const flag_id json_flag_GRAB( "GRAB" );
static const flag_id json_flag_GRAB_FILTER( "GRAB_FILTER" );
static const itype_id itype_beartrap( "beartrap" );
static const itype_id itype_rope_6( "rope_6" );
static const itype_id itype_snare_trigger( "snare_trigger" );
static const ter_str_id ter_t_gas_pump( "t_gas_pump" );
static const ter_str_id ter_t_gas_pump_a( "t_gas_pump_a" );

namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}

void process_monster_emit_fields( const monster &mon, map &here )
{
    if( mon.is_hallucination() ) {
        return;
    }
    const ccb::sim::WorldRuntime *const emit_world = mon.world() != nullptr ? mon.world() : here.world();
    for( const std::pair<const emit_id, time_duration> &e : mon.type->emit_fields ) {
        if( !calendar::once_every( emit_world, e.second ) ) {
            continue;
        }
        const emit_id emid = e.first;
        if( emid == emit_emit_shock_cloud ) {
            if( mon.has_effect( effect_emp ) ) {
                continue; // don't emit electricity while EMPed
            }
            if( mon.has_effect( effect_supercharged ) ) {
                here.emit_field( mon.pos_bub(), emit_emit_shock_cloud_big );
                continue;
            }
        }
        here.emit_field( mon.pos_bub(), emid );
    }
}

void persist_monster_grabs( monster &mon, map &here, creature_tracker &creatures )
{
    if( !mon.has_effect_with_flag( json_flag_GRAB_FILTER ) ) {
        return;
    }
    bool remove = true;
    for( const tripoint_bub_ms &dest : here.points_in_radius( mon.pos_bub(), 1, 0 ) ) {
        const Creature *const you = creatures.creature_at<Creature>( dest );
        if( you && you->has_effect_with_flag( json_flag_GRAB ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Grabbed creature %s found, persisting grab.",
                           you->get_name() );
            remove = false;
        }
    }
    if( remove ) {
        for( const effect &eff : mon.get_effects_with_flag( json_flag_GRAB_FILTER ) ) {
            const efftype_id effid = eff.get_id();
            mon.remove_effect( effid );
            add_msg_debug( debugmode::DF_MATTACK, "Grab filter effect %s removed.", effid.c_str() );
        }
    }
}

void process_monster_electric_field( monster &mon, map &here, ccb::sim::WorldRuntime *const rt )
{
    if( !mon.has_flag( mon_flag_ELECTRIC_FIELD ) || mon.is_hallucination() ) {
        return;
    }
    if( mon.has_effect( effect_emp ) ) {
        if( calendar::once_every( mon.world() != nullptr ? mon.world() : here.world(), 10_turns ) ) {
            sounds::sound( here.world(), mon.pos_bub(), 5, sounds::sound_t::combat, _( "hummmmm." ),
                           false, "humming", "electric" );
        }
        return;
    }
    cata_assert( rt->weather() != nullptr );
    weather_manager &weather = *rt->weather();
    for( const tripoint_bub_ms &zap : here.points_in_radius( mon.pos_bub(), 1 ) ) {
        for( const item &it : here.i_at( zap ) ) {
            if( it.made_of( phase_id::LIQUID ) && ccb::domains::items::flammable( it ) ) {
                here.add_field( zap, fd_fire, 2, 1_minutes );
                sounds::sound( here.world(), mon.pos_bub(), 30, sounds::sound_t::combat, _( "fwoosh!" ),
                               false, "fire", "ignition" );
                break;
            }
        }
        if( zap != mon.pos_bub() ) {
            explosion_handler::emp_blast( *rt, zap ); // Fries electronics due to the intensity of the field
        }
        const ter_id &t = here.ter( zap );
        if( t == ter_t_gas_pump || t == ter_t_gas_pump_a ) {
            if( ccb::sim::random::chance( here.world(), 4 ) ) {
                explosion_handler::explosion( &mon, &here, mon.pos_bub(), 40, 0.8, true );
                add_msg_if_player_sees( here.world(), zap, m_warning,
                                        _( "The %s explodes in a fiery inferno!" ), here.tername( zap ) );
            } else {
                add_msg_if_player_sees( here.world(), zap, m_warning,
                                        _( "Lightning from %1$s engulfs the %2$s!" ), mon.name(),
                                        here.tername( zap ) );
                here.add_field( zap, fd_fire, 1, 2_turns );
            }
        }
    }
    if( weather.lightning_active && !mon.has_effect( effect_supercharged ) &&
        here.is_outside( mon.pos_bub() ) ) {
        weather.lightning_active = false; // only one supercharge per strike
        sounds::sound( rt, mon.pos_bub(), 300, sounds::sound_t::combat, _( "BOOOOOOOM!!!" ),
                       false, "environment", "thunder_near" );
        sounds::sound( rt, mon.pos_bub(), 20, sounds::sound_t::combat, _( "vrrrRRRUUMMMMMMMM!" ),
                       false, "explosion", "default" );
        cata_assert( rt->primary_character() != nullptr );
        Character &player_character = rt->player();
        if( player_character.sees( here, mon.pos_bub( here ) ) ) {
            ccb::sim::messages::push( player_character.world(), m_bad, _( "Lightning strikes the %s!" ),
                                      mon.name() );
            ccb::sim::messages::push( player_character.world(), m_bad, _( "Your vision goes white!" ) );
            player_character.add_effect( effect_blind, ccb::sim::random::range( player_character.world(),
                                         1_minutes, 2_minutes ) );
        }
        mon.add_effect( effect_supercharged, 12_hours );
    } else if( mon.has_effect( effect_supercharged ) &&
               calendar::once_every( mon.world() != nullptr ? mon.world() : here.world(), 5_turns ) ) {
        sounds::sound( here.world(), mon.pos_bub(), 20, sounds::sound_t::combat, _( "VMMMMMMMMM!" ),
                       false, "humming", "electric" );
    }
}
} // namespace

static int compute_kill_xp( const mtype_id &mon_type )
{
    return mon_type->get_total_difficulty() + mon_type->get_difficulty_adjustment();
}

void monster::reset_bonuses()
{
    effect_cache.reset();

    Creature::reset_bonuses();
}

void monster::reset_stats()
{
    // Nothing here yet
}

void monster::reset_special( const std::string &special_name )
{
    const ccb::sim::WorldRuntime *const rt = world();
    dialogue d( talker::create( this ),
                ( rt != nullptr && rt->primary_character() != nullptr ) ?
                talker::create( rt->primary_character() ) : nullptr );
    d.bind_world( world() );
    set_special( special_name, type->special_attacks.at( special_name )->cooldown.evaluate( d ) );
}

void monster::reset_special_rng( const std::string &special_name )
{
    const ccb::sim::WorldRuntime *const rt = world();
    dialogue d( talker::create( this ),
                ( rt != nullptr && rt->primary_character() != nullptr ) ?
                talker::create( rt->primary_character() ) : nullptr );
    d.bind_world( world() );
    set_special( special_name, ccb::sim::random::range( world(), 0,
                                    type->special_attacks.at( special_name )->cooldown.evaluate( d ) ) );
}

void monster::set_special( const std::string &special_name, int time )
{
    special_attacks[ special_name ].cooldown = time;
}

void monster::disable_special( const std::string &special_name )
{
    special_attacks.at( special_name ).enabled = false;
}

bool monster::special_available( std::string_view special_name ) const
{
    std::map<std::string, mon_special_attack>::const_iterator iter = special_attacks.find(
            special_name );
    return iter != special_attacks.end() && iter->second.enabled && iter->second.cooldown == 0;
}

bool monster::has_special( const std::string &special_name ) const
{
    std::map<std::string, mon_special_attack>::const_iterator iter = special_attacks.find(
            special_name );
    return iter != special_attacks.end() && iter->second.enabled;
}

void monster::explode()
{
    // Handled in mondeath::normal
    // +1 to avoid overflow when evaluating -hp
    hp = INT_MIN + 1;
}

void monster::process_turn()
{
    update_weather_exposure();
    blocks_left = type->block.count;

    map &here = target_map( *this );
    process_monster_emit_fields( *this, here );

    // Special attack cooldowns are updated here.
    // Loop through the monster's special attacks, same as monster::move.
    for( const auto &sp_type : type->special_attacks ) {
        const std::string &special_name = sp_type.first;
        const auto local_iter = special_attacks.find( special_name );
        if( local_iter == special_attacks.end() ) {
            continue;
        }
        mon_special_attack &local_attack_data = local_iter->second;
        if( !local_attack_data.enabled ) {
            continue;
        }

        if( local_attack_data.cooldown > 0 ) {
            local_attack_data.cooldown--;
        }
    }
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    persist_monster_grabs( *this, here, *rt->creatures() );
    process_monster_electric_field( *this, here, rt );

    Creature::process_turn();
}

static void release_dying_monster_grabs( monster &mon, map *here )
{
    if( !mon.has_effect_with_flag( json_flag_GRAB_FILTER ) ) {
        return;
    }
    const ccb::sim::WorldRuntime *const rt = mon.world() != nullptr ? mon.world() :
            ( here != nullptr ? here->world() : nullptr );
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &player_pos : here->points_in_radius( mon.pos_bub( *here ), 1, 0 ) ) {
        Creature *you = creatures.creature_at( here->get_abs( player_pos ) );
        if( !you || !you->has_effect_with_flag( json_flag_GRAB ) ) {
            continue;
        }
        bool grabbed = false;
        for( const tripoint_bub_ms &mon_pos : here->points_in_radius( player_pos, 1, 0 ) ) {
            const monster *const other = creatures.creature_at<monster>( here->get_abs( mon_pos ) );
            if( other && other->has_effect_with_flag( json_flag_GRAB_FILTER ) && other != &mon ) {
                grabbed = true;
                break;
            }
        }
        if( !grabbed ) {
            you->add_msg_player_or_npc( m_good, _( "The last enemy holding you collapses!" ),
                                        _( "The last enemy holding <npcname> collapses!" ) );
            for( const effect &grab : you->get_effects_with_flag( json_flag_GRAB ) ) {
                you->remove_effect( grab.get_id() );
            }
            continue;
        }
        for( const effect &grab : you->get_effects_with_flag( json_flag_GRAB ) ) {
            if( mon.is_grabbing( grab.get_bp().id() ) ) {
                you->remove_effect( grab.get_effect_type()->id, grab.get_bp() );
            }
        }
    }
}

static void populate_monster_corpse_drops( monster &mon, map *here, item_location &corpse )
{
    if( mon.death_drops ) {
        mon.move_special_item_to_inv( mon.tack_item );
        mon.move_special_item_to_inv( mon.armor_item );
        mon.move_special_item_to_inv( mon.storage_item );
        mon.move_special_item_to_inv( mon.tied_item );
        for( auto &[slot, equipment] : mon.custom_pet_equipment ) {
            mon.move_special_item_to_inv( equipment );
        }
        mon.custom_pet_equipment.clear();
        if( mon.has_effect( effect_heavysnare ) ) {
            mon.add_item( item( itype_rope_6, calendar::turn_zero ) );
            mon.add_item( item( itype_snare_trigger, calendar::turn_zero ) );
        }
        if( mon.has_effect( effect_beartrap ) ) {
            mon.add_item( item( itype_beartrap, calendar::turn_zero ) );
        }
        if( !mon.no_extra_death_drops ) {
            mon.drop_items_on_death( here, corpse.get_item() );
        }
        mon.spawn_dissectables_on_death( corpse.get_item() );
    }
    if( mon.death_drops && !mon.is_hallucination() ) {
        for( const item &it : mon.inv ) {
            if( it.has_var( "DESTROY_ITEM_ON_MON_DEATH" ) ) {
                continue;
            }
            if( corpse ) {
                ccb::domains::items::force_insert_item( *( corpse ), it, pocket_type::CONTAINER );
            } else {
                here->add_item_or_charges( mon.pos_bub( *here ), it );
            }
        }
        for( const item &it : mon.dissectable_inv ) {
            if( corpse ) {
                corpse->put_in( it, pocket_type::CORPSE );
            } else {
                here->add_item( mon.pos_bub( *here ), it );
            }
        }
    }
    if( corpse ) {
        ccb::domains::items::process( *( corpse ), *here, nullptr, corpse.pos_bub( *here ) );
        const map *bubble_map = ( here && here->world() ) ? &here->bubble_map() :
                                ( mon.world() ? &mon.bubble_map() : nullptr );
        if( bubble_map != nullptr && bubble_map->inbounds( mon.pos_abs() ) ) {
            corpse.make_active();
        }
    }
}

static void notify_nearby_friends_of_monster_death( const monster &mon, const Creature *nkiller )
{
    const bool trigger = mon.type->has_anger_trigger( mon_trigger::FRIEND_DIED ) ||
                         mon.type->has_fear_trigger( mon_trigger::FRIEND_DIED ) ||
                         mon.type->has_placate_trigger( mon_trigger::FRIEND_DIED );
    if( !trigger ) {
        return;
    }
    const ccb::sim::WorldRuntime *const rt = mon.world();
    if( rt == nullptr || rt->creatures() == nullptr || rt->active_map_context() == nullptr ) {
        return;
    }
    const int light = ccb::domains::game::light_level( *rt, mon.posz() );
    map &here = target_map( mon );
    for( monster &critter : rt->creatures()->all_monsters() ) {
        if( critter.faction->attitude( mon.faction ) != MFA_FRIENDLY ) {
            continue;
        }
        if( here.sees( critter.pos_bub( here ), mon.pos_bub( here ), light ) ) {
            if( critter.type->has_anger_trigger( mon_trigger::FRIEND_DIED ) ) {
                critter.anger += 15;
                if( nkiller != nullptr && nkiller->triggers_monster_character_aggro() ) {
                    add_msg_debug( debugmode::DF_MONSTER,
                                   "%s's character aggro triggered by killing a friendly %s",
                                   critter.name(), mon.name() );
                    critter.aggro_character = true;
                }
            } else if( critter.type->has_fear_trigger( mon_trigger::FRIEND_DIED ) ) {
                critter.morale -= 15;
            } else if( critter.type->has_placate_trigger( mon_trigger::FRIEND_DIED ) ) {
                critter.anger -= 15;
            }
        }
    }
}

void monster::die( map *here, Creature *nkiller )
{
    if( dead ) {
        return;
    }
    if( has_effect( effect_ridden ) && mounted_player ) {
        ccb::domains::character::forced_dismount( *( mounted_player ) );
    }
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() :
                                       ( here != nullptr ? here->world() : nullptr );
    if( rt != nullptr ) {
        ccb::domains::game::set_critter_died( *rt );
        if( rt->overmaps() != nullptr ) {
            rt->overmaps()->remove_tracked_pet( uid().get_value() );
        }
    }
    dead = true;
    set_killer( nkiller );
    if( Creature *killer = get_killer(); killer != nullptr && !is_hallucination() ) {
        killer->credit_monster_kill_event( *this, compute_kill_xp( type->id ) );
    }
    release_dying_monster_grabs( *this, here );

    if( !is_hallucination() && has_flag( mon_flag_QUEEN ) ) {
        overmapbuffer *const omb = rt != nullptr ? rt->overmaps() : nullptr;
        const tripoint_abs_sm abssub = coords::project_to<coords::sm>( pos_abs() );
        for( const tripoint_abs_sm &p : points_in_radius( abssub, HALF_MAPSIZE, 1 ) ) {
            if( omb == nullptr ) {
                break;
            }
            for( mongroup *&mgp : omb->groups_at( p ) ) {
                if( MonsterGroupManager::IsMonsterInGroup( mgp->type, type->id ) ) {
                    mgp->dying = true;
                }
            }
        }
    }
    if( rt != nullptr && rt->missions() != nullptr ) {
        rt->missions()->on_creature_death( *this );
    }

    if( is_hallucination() ) {
        mdeath::disappear( *this );
        return;
    }

    add_msg_if_player_sees( *this, m_good, type->mdeath_effect.death_message.translated(), name() );
    if( type->mdeath_effect.has_effect && here != nullptr ) {
        spell death_spell = type->mdeath_effect.sp.get_spell( *this );
        if( killer != nullptr && !type->mdeath_effect.sp.self &&
            death_spell.is_target_in_range( *this, killer->pos_bub( *here ) ) ) {
            death_spell.cast_all_effects( *this, killer->pos_bub( *here ) );
        } else if( type->mdeath_effect.sp.self ) {
            death_spell.cast_all_effects( *this, pos_bub( *here ) );
        }
    }

    ccb::sim::scripting::domain_script_port( rt ).invoke_monster_death_handler(
        type->id.str(), type->mdeath_effect.lua_platform_mod,
        type->mdeath_effect.lua_platform_handler, *this, killer, ccb::sim::scripting::to_domain_point3( pos_abs() ) );

    if( nkiller ) {
        set_hp( nkiller->modify_overkill_damage( get_hp() ) );
    }

    item_location corpse;
    if( here != nullptr ) {
        const bool suppress_corpse =
            here->has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, pos_bub( *here ) ) &&
            is_underwater() && ( swims() || has_flag( mon_flag_AQUATIC ) );
        if( !suppress_corpse ) {
            switch( type->mdeath_effect.corpse_type ) {
                case mdeath_type::NORMAL:
                    corpse = mdeath::normal( here, *this );
                    break;
                case mdeath_type::BROKEN:
                    mdeath::broken( here, *this );
                    break;
                case mdeath_type::SPLATTER:
                    corpse = mdeath::splatter( here, *this );
                    break;
                default:
                    break;
            }
        }

        populate_monster_corpse_drops( *this, here, corpse );
    }
    notify_nearby_friends_of_monster_death( *this, nkiller );

    ccb::sim::scripting::domain_script_port( rt ).dispatch_native_hook(
    "on_mon_death", {
        { "monster", static_cast<const Creature *>( this ) },
        { "killer", static_cast<const Creature *>( get_killer() ) }
    } );
}


void monster::drop_items_on_death( map *here, item *corpse ) const
{
    if( is_hallucination() ) {
        return;
    }
    if( type->death_drops.is_empty() ) {
        return;
    }

    const ccb::sim::WorldRuntime *const drop_world = ( here != nullptr ? here->world() : world() );
    const north_america::scoped_regional_loot loot( drop_world, pos_abs().xy() );
    std::vector<item> new_items = item_group::items_from( type->death_drops,
                                  calendar::start_of_cataclysm_for( drop_world ),
                                  spawn_flags::use_spawn_rate, drop_world );

    for( item &e : new_items ) {
        ccb::domains::items::randomize_rot( e, calendar::now( drop_world ), drop_world );
        ccb::domains::items::preserve_location( e,  pos_abs() );
    }

    // for non corpses this is much simpler
    if( !corpse ) {
        for( item &it : new_items ) {
            here->add_item_or_charges( pos_bub( *here ), it );
        }
        return;
    }

    // first put "on" things that are wearable
    for( item &it : new_items ) {
        if( has_flag( mon_flag_FILTHY ) ) {
            if( ( it.is_armor() || ccb::domains::items::is_pet_armor( it ) ) && !it.is_gun() ) {
                // handle wearable guns as a special case
                it.set_flag( json_flag_FILTHY );
                for( item *pocket : it.get_contents().get_added_pockets_mutable() ) {
                    pocket->set_flag( json_flag_FILTHY );
                }
            }
        }

        // add stuff that could be worn or strapped to the creature
        if( it.is_armor() ) {
            ccb::domains::items::force_insert_item( *(corpse),  it, pocket_type::CONTAINER );
        }
    }

    // then nest the rest in those "worn" items if possible
    // TODO: disable the backup, only spawn items here that actually fit in something
    for( item &it : new_items ) {
        // add stuff that could be worn or strapped to the creature
        if( !it.is_armor() ) {
            std::pair<item_location, item_pocket *> current_best;
            for( item *worn_it : corpse->all_items_top() ) {
                item_location loc;
                std::pair<item_location, item_pocket *> internal_pocket =
                    ccb::domains::items::best_pocket( *(worn_it),  it, loc, nullptr, false, true );
                if( internal_pocket.second != nullptr &&
                    ( current_best.second == nullptr ||
                      current_best.second->better_pocket( *internal_pocket.second, it ) ) ) {
                    current_best = internal_pocket;
                }
            }
            if( current_best.second != nullptr ) {
                current_best.second->insert_item( it );
            } else {
                ccb::domains::items::force_insert_item( *(corpse),  it, pocket_type::CONTAINER );
            }
        }
    }
}

void monster::spawn_dissectables_on_death( item *corpse ) const
{
    if( is_hallucination() ) {
        return;
    }
    if( type->dissect.is_empty() ) {
        return;
    }
    if( !corpse ) {
        return;
    }

    for( const harvest_entry &entry : *type->dissect ) {
        std::vector<item> dissectables = item_group::items_from( item_group_id( entry.drop ),
                                         calendar::now( world() ),
                                         spawn_flags::use_spawn_rate, world() );
        for( item &dissectable : dissectables ) {
            if( !entry.type.is_null() || dissectable.runtime_state().corpse_data_ ) {
                dissectable.runtime_state().ensure_corpse_data().dropped_from = entry.type;
            }
            for( const flag_id &flg : entry.flags ) {
                dissectable.set_flag( flg );
            }
            for( const fault_id &flt : entry.faults ) {
                ccb::domains::items::set_fault( dissectable,  flt, false, nullptr, true );
            }
            if( corpse ) {
                corpse->put_in( dissectable, pocket_type::CORPSE );
            }
        }
    }
}

void Creature::credit_monster_kill_event( monster &victim, const int kill_xp )
{
    if( Creature *credit = get_summoner(); credit != nullptr && credit != this ) {
        credit->credit_monster_kill_event( victim, kill_xp );
    }
}

void Character::credit_monster_kill_event( monster &victim, const int kill_xp )
{
    cata::event e = cata::event::make<event_type::character_kills_monster>(
                        getID(), victim.type->id, kill_xp );
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt != nullptr && rt->events() != nullptr ) {
        rt->events()->send_with_talker( this, &victim, e );
    }
}

int Character::modify_overkill_damage( const int current_hp ) const
{
    return enchantment_cache->modify_value( enchant_vals::mod::OVERKILL_DAMAGE, current_hp );
}

bool Character::triggers_monster_character_aggro() const
{
    return !is_fake();
}
