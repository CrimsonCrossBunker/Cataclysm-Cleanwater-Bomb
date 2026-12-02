#include "mon_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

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
    dialogue d( get_talker_for( this ), get_talker_for( get_avatar() ) );
    set_special( special_name, type->special_attacks.at( special_name )->cooldown.evaluate( d ) );
}

void monster::reset_special_rng( const std::string &special_name )
{
    dialogue d( get_talker_for( this ), get_talker_for( get_avatar() ) );
    set_special( special_name, rng( 0,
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
    blocks_left = type->block.count;

    map &here = get_map();
    if( !is_hallucination() ) {
        for( const std::pair<const emit_id, time_duration> &e : type->emit_fields ) {
            if( !calendar::once_every( e.second ) ) {
                continue;
            }
            const emit_id emid = e.first;
            if( emid == emit_emit_shock_cloud ) {
                if( has_effect( effect_emp ) ) {
                    continue; // don't emit electricity while EMPed
                } else if( has_effect( effect_supercharged ) ) {
                    here.emit_field( pos_bub(), emit_emit_shock_cloud_big );
                    continue;
                }
            }
            here.emit_field( pos_bub(), emid );
        }
    }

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
    creature_tracker &creatures = get_creature_tracker();
    // Persist grabs as long as there's an adjacent target.
    if( has_effect_with_flag( json_flag_GRAB_FILTER ) ) {
        bool remove = true;
        for( const tripoint_bub_ms &dest : here.points_in_radius( pos_bub(), 1, 0 ) ) {
            const Creature *const you = creatures.creature_at<Creature>( dest );
            if( you && you->has_effect_with_flag( json_flag_GRAB ) ) {
                add_msg_debug( debugmode::DF_MATTACK, "Grabbed creature %s found, persisting grab.",
                               you->get_name() );
                remove = false;
            }
        }
        if( remove ) {
            for( const effect &eff : get_effects_with_flag( json_flag_GRAB_FILTER ) ) {
                const efftype_id effid = eff.get_id();
                remove_effect( effid );
                add_msg_debug( debugmode::DF_MATTACK, "Grab filter effect %s removed.", effid.c_str() );
            }
        }
    }
    // We update electrical fields here since they act every turn.
    if( has_flag( mon_flag_ELECTRIC_FIELD ) && !is_hallucination() ) {
        if( has_effect( effect_emp ) ) {
            if( calendar::once_every( 10_turns ) ) {
                sounds::sound( pos_bub(), 5, sounds::sound_t::combat, _( "hummmmm." ), false, "humming",
                               "electric" );
            }
        } else {
            weather_manager &weather = get_weather();
            for( const tripoint_bub_ms &zap : here.points_in_radius( pos_bub(), 1 ) ) {
                const map_stack items = here.i_at( zap );
                for( const item &item : items ) {
                    if( item.made_of( phase_id::LIQUID ) && ccb::domains::items::flammable( item ) ) { // start a fire!
                        here.add_field( zap, fd_fire, 2, 1_minutes );
                        sounds::sound( pos_bub(), 30, sounds::sound_t::combat,  _( "fwoosh!" ), false, "fire", "ignition" );
                        break;
                    }
                }
                if( zap != pos_bub() ) {
                    explosion_handler::emp_blast( zap ); // Fries electronics due to the intensity of the field
                }
                const ter_id &t = here.ter( zap );
                if( t == ter_t_gas_pump || t == ter_t_gas_pump_a ) {
                    if( one_in( 4 ) ) {
                        explosion_handler::explosion( this, pos_bub(), 40, 0.8, true );
                        add_msg_if_player_sees( zap, m_warning, _( "The %s explodes in a fiery inferno!" ),
                                                here.tername( zap ) );
                    } else {
                        add_msg_if_player_sees( zap, m_warning, _( "Lightning from %1$s engulfs the %2$s!" ),
                                                name(), here.tername( zap ) );
                        here.add_field( zap, fd_fire, 1, 2_turns );
                    }
                }
            }
            if( weather.lightning_active && !has_effect( effect_supercharged ) &&
                here.is_outside( pos_bub() ) ) {
                weather.lightning_active = false; // only one supercharge per strike
                sounds::sound( pos_bub(), 300, sounds::sound_t::combat, _( "BOOOOOOOM!!!" ), false, "environment",
                               "thunder_near" );
                sounds::sound( pos_bub(), 20, sounds::sound_t::combat, _( "vrrrRRRUUMMMMMMMM!" ), false,
                               "explosion",
                               "default" );
                Character &player_character = get_player_character();
                if( player_character.sees( here, pos_bub( here ) ) ) {
                    add_msg( m_bad, _( "Lightning strikes the %s!" ), name() );
                    add_msg( m_bad, _( "Your vision goes white!" ) );
                    player_character.add_effect( effect_blind, rng( 1_minutes, 2_minutes ) );
                }
                add_effect( effect_supercharged, 12_hours );
            } else if( has_effect( effect_supercharged ) && calendar::once_every( 5_turns ) ) {
                sounds::sound( pos_bub(), 20, sounds::sound_t::combat, _( "VMMMMMMMMM!" ), false, "humming",
                               "electric" );
            }
        }
    }

    Creature::process_turn();
}

void monster::die( map *here, Creature *nkiller )
{
    if( dead ) {
        // We are already dead, don't die again, note that monster::dead is
        // *only* set to true in this function!
        return;
    }
    // We were carrying a creature, deposit the rider
    if( has_effect( effect_ridden ) && mounted_player ) {
        ccb::domains::character::forced_dismount( *(mounted_player) );
    }
    g->set_critter_died();
    dead = true;
    set_killer( nkiller );
    if( Creature *killer = get_killer(); killer != nullptr && !is_hallucination() ) {
        killer->credit_monster_kill_event( *this, compute_kill_xp( type->id ) );
    }
    creature_tracker &creatures = get_creature_tracker();
    if( has_effect_with_flag( json_flag_GRAB_FILTER ) ) {
        // Need to filter out which limb we were grabbing before death
        for( const tripoint_bub_ms &player_pos : here->points_in_radius( pos_bub( *here ), 1,
                0 ) ) {
            Creature *you = creatures.creature_at( here->get_abs( player_pos ) );
            if( !you || !you->has_effect_with_flag( json_flag_GRAB ) ) {
                continue;
            }
            // ...but if there are no grabbers around we can just skip to the end
            bool grabbed = false;
            for( const tripoint_bub_ms &mon_pos : here->points_in_radius( player_pos, 1, 0 ) ) {
                const monster *const mon = creatures.creature_at<monster>( here->get_abs( mon_pos ) );
                // No persisting our grabs from beyond the grave, but we also don't get to remove the effect early
                if( mon && mon->has_effect_with_flag( json_flag_GRAB_FILTER ) && mon != this ) {
                    grabbed = true;
                    break;
                }
            }
            if( !grabbed ) {
                you->add_msg_player_or_npc( m_good, _( "The last enemy holding you collapses!" ),
                                            _( "The last enemy holding <npcname> collapses!" ) );
                // A loop for safety
                for( const effect &grab : you->get_effects_with_flag( json_flag_GRAB ) ) {
                    you->remove_effect( grab.get_id() );
                }
                continue;
            }
            // Iterate through all your grabs to figure out which one this critter held
            for( const effect &grab : you->get_effects_with_flag( json_flag_GRAB ) ) {
                if( is_grabbing( grab.get_bp().id() ) ) {
                    const effect_type effid = *grab.get_effect_type();
                    you->remove_effect( effid.id, grab.get_bp() );
                }
            }
        }
    }

    // If we're a queen, make nearby groups of our type start to die out
    if( !is_hallucination() && has_flag( mon_flag_QUEEN ) ) {
        // The submap coordinates of this monster, monster groups coordinates are
        // submap coordinates.
        const tripoint_abs_sm abssub = coords::project_to<coords::sm>( pos_abs() );
        // Do it for overmap above/below too
        for( const tripoint_abs_sm &p : points_in_radius( abssub, HALF_MAPSIZE, 1 ) ) {
            for( mongroup *&mgp : overmap_buffer.groups_at( p ) ) {
                if( MonsterGroupManager::IsMonsterInGroup( mgp->type, type->id ) ) {
                    mgp->dying = true;
                }
            }
        }
    }
    mission::on_creature_death( *this );

    // Hallucinations always just disappear
    if( is_hallucination() ) {
        mdeath::disappear( *this );
        return;
    }

    add_msg_if_player_sees( *this, m_good, type->mdeath_effect.death_message.translated(), name() );

    if( type->mdeath_effect.has_effect ) {
        //Not a hallucination, go process the death effects.
        spell death_spell = type->mdeath_effect.sp.get_spell( *this );
        if( killer != nullptr && !type->mdeath_effect.sp.self &&
            // TODO: Get the death_spell stuff to work on any map.
            death_spell.is_target_in_range( *this,
                                            killer->pos_bub() ) ) { // The operation called uses reality bubble internally
            death_spell.cast_all_effects( *this,
                                          killer->pos_bub() );      // ditto, so we should feed them pos_bub().
        } else if( type->mdeath_effect.sp.self ) {
            death_spell.cast_all_effects( *this, pos_bub() );              // ditto.
        }
    }

    cata::lua_platform::invoke_monster_death_handler(
        type->id.str(), type->mdeath_effect.lua_platform_mod,
        type->mdeath_effect.lua_platform_handler, *this, killer, pos_abs() );

    // scale overkill damage by enchantments
    if( nkiller ) {
        set_hp( nkiller->modify_overkill_damage( get_hp() ) );
    }

    item_location corpse;

    // If this monster dies underwater in swim-under terrain and is aquatic (fish),
    // do not create a corpse on the tile (prevent corpse drop).
    bool suppress_corpse = false;
    if( here != nullptr ) {
        const tripoint_bub_ms death_pos = pos_bub( *here );
        if( here->has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, death_pos ) && is_underwater() &&
            ( swims() || has_flag( mon_flag_AQUATIC ) ) ) {
            suppress_corpse = true;
        }
    }
    // drop a corpse, or not - this needs to happen after the spell, for e.g. revivification effects
    if( !suppress_corpse ) {
        switch( type->mdeath_effect.corpse_type ) {
            case mdeath_type::NORMAL:
                corpse =  mdeath::normal( here, *this );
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

    if( death_drops ) {
        // Drop items stored in optionals
        move_special_item_to_inv( tack_item );
        move_special_item_to_inv( armor_item );
        move_special_item_to_inv( storage_item );
        move_special_item_to_inv( tied_item );
        for( auto &[slot, equipment] : custom_pet_equipment ) {
            move_special_item_to_inv( equipment );
        }
        custom_pet_equipment.clear();

        if( has_effect( effect_heavysnare ) ) {
            add_item( item( itype_rope_6, calendar::turn_zero ) );
            add_item( item( itype_snare_trigger, calendar::turn_zero ) );
        }
        if( has_effect( effect_beartrap ) ) {
            add_item( item( itype_beartrap, calendar::turn_zero ) );
        }
    }

    if( death_drops ) {
        if( !no_extra_death_drops ) {
            drop_items_on_death( here, corpse.get_item() );
        }
        spawn_dissectables_on_death( corpse.get_item() );
    }
    if( death_drops && !is_hallucination() ) {
        for( const item &it : inv ) {
            if( it.has_var( "DESTROY_ITEM_ON_MON_DEATH" ) ) {
                continue;
            }
            if( corpse ) {
                ccb::domains::items::force_insert_item( *(corpse),  it, pocket_type::CONTAINER );
            } else {
                here->add_item_or_charges( pos_bub( *here ), it );
            }
        }
        for( const item &it : dissectable_inv ) {
            if( corpse ) {
                corpse->put_in( it, pocket_type::CORPSE );
            } else {
                here->add_item( pos_bub( *here ), it );
            }
        }
    }
    if( corpse ) {
        ccb::domains::items::process( *(corpse),  *here, nullptr, corpse.pos_bub( *here ) );
        if( reality_bubble().inbounds( pos_abs() ) ) {
            corpse.make_active();
        }
    }

    // Adjust anger/morale of nearby monsters, if they have the appropriate trigger and are friendly
    // Keep filtering on the dying monsters' triggers to preserve current functionality
    bool trigger = type->has_anger_trigger( mon_trigger::FRIEND_DIED ) ||
                   type->has_fear_trigger( mon_trigger::FRIEND_DIED ) ||
                   type->has_placate_trigger( mon_trigger::FRIEND_DIED );

    if( trigger ) {
        int light = g->light_level( posz() );
        map &here = get_map();
        for( monster &critter : g->all_monsters() ) {
            // Do we actually care about this faction?
            if( critter.faction->attitude( faction ) != MFA_FRIENDLY ) {
                continue;
            }

            if( here.sees( critter.pos_bub(), pos_bub(), light ) ) {
                // Anger trumps fear trumps ennui
                if( critter.type->has_anger_trigger( mon_trigger::FRIEND_DIED ) ) {
                    critter.anger += 15;
                    if( nkiller != nullptr && nkiller->triggers_monster_character_aggro() ) {
                        // A character killed our friend
                        add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by killing a friendly %s",
                                       critter.name(), name() );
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

    cata::lua_platform::dispatch_native_hook(
    "on_mon_death", {
        { "monster", static_cast<const Creature *>( this ) },
        {
            "killer",
            static_cast<const Creature *>( get_killer() )
        }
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

    const north_america::scoped_regional_loot loot( pos_abs().xy() );
    std::vector<item> new_items = item_group::items_from( type->death_drops,
        calendar::start_of_cataclysm,
        spawn_flags::use_spawn_rate );

    for( item &e : new_items ) {
        ccb::domains::items::randomize_rot( e );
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
            calendar::turn,
            spawn_flags::use_spawn_rate );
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
    get_event_bus().send_with_talker( this, &victim, e );
}

int Character::modify_overkill_damage( const int current_hp ) const
{
    return enchantment_cache->modify_value( enchant_vals::mod::OVERKILL_DAMAGE, current_hp );
}

bool Character::triggers_monster_character_aggro() const
{
    return !is_fake();
}
