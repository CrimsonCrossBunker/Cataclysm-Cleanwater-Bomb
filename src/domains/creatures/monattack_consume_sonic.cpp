#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_world_ops.h"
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

static const efftype_id effect_dazed( "dazed" );
static const efftype_id effect_deaf( "deaf" );
static const efftype_id effect_shrieking( "shrieking" );
static const material_id material_flesh( "flesh" );
static const material_id material_hflesh( "hflesh" );
static const material_id material_iflesh( "iflesh" );
static const material_id material_veggy( "veggy" );
static const material_id material_water( "water" );
static const mtype_id mon_devourer_daitya_clone( "mon_devourer_daitya_clone" );
static const mtype_id mon_zombie_skeltal_minion( "mon_zombie_skeltal_minion" );
static const ter_str_id ter_t_dirt( "t_dirt" );

bool mattack::eat_crop( monster *z )
{
    std::optional<tripoint_bub_ms> target;
    int num_targets = 1;
    map &here = target_map( z );
    for( const tripoint_bub_ms &p : here.points_in_radius( z->pos_bub(), 1 ) ) {
        // Synchronize before deciding whether this crop is edible.
        ccb::domains::maps::grow_plant( here,  p );
        if( here.has_flag( ter_furn_flag::TFLAG_PLANT, p ) &&
            ( iexamine::is_plant_harvestable( here, p ) ||
              iexamine::is_plant_mature( here, p ) ) && ccb::sim::random::chance( here.world(),  num_targets ) ) {
            num_targets++;
            target = p;
        }
        if( target ) {
            add_msg_if_player_sees( *z, _( "The %1s eats the %2s." ), z->name(), here.furnname( p ) );
            here.furn_set( *target, furn_str_id( here.furn( *target )->plant->base ) );
            here.i_clear( *target );
            return true;
        }
        map_stack items = here.i_at( p );
        for( item &item : items ) {
            //This prevents crop eaters from eating planted seeds
            if( here.has_flag( ter_furn_flag::TFLAG_PLANT, p ) ) {
                continue;
            }
            if( !item.is_food() || ccb::domains::items::get_comestible_fun( item ) < -20 || item.made_of( material_water ) ||
                !item.has_flag( flag_CATTLE ) ) {
                continue;
            }
            int consumed = 1;
            if( item.count_by_charges() ) {
                add_msg_if_player_sees( *z, _( "The %1s eats the %2s." ), z->name(), item.display_name() );
                here.use_charges( p, 1, item.type->get_id(), consumed );
            } else {
                add_msg_if_player_sees( *z, _( "The %1s gobbles up the %2s." ), z->name(), item.display_name() );
                here.use_amount( p, 1, item.type->get_id(), consumed );
            }
            return true;
        }
    }
    return true;
}

bool mattack::split( monster *z )
{
    bool split_performed = false;
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr );
    while( z->get_hp() / 2 > z->type->hp ) {
        monster *const spawn = ccb::domains::game::place_critter_around( *rt, z->type->id,
                               z->pos_bub(), 1 );
        if( !spawn ) {
            break;
        }
        split_performed = true;
        z->set_hp( z->get_hp() - z->type->hp );
        //this is a new copy of the monster. Ideally we should copy the stats/effects that affect the parent
        spawn->make_ally( *z );
        add_msg_if_player_sees( *z, _( "The %s splits in two!" ), z->name() );
        z->mod_moves( -z->type->split_move_cost );
        spawn->mod_moves( -z->type->split_move_cost );

        if( z->get_moves() <= 0 ) {
            break;
        }
    }

    return split_performed;
}

bool mattack::absorb_items( monster *z )
{
    map &here = target_map( z );

    static const units::quantity<int, units::volume_in_milliliter_tag> ml_per_hp =
        units::from_milliliter( z->type->absorb_ml_per_hp );

    std::vector<item *> consumed_items;
    std::vector<material_id> absorb_material = z->get_absorb_material();
    std::vector<material_id> no_absorb_material = z->get_no_absorb_material();

    for( item &elem : here.i_at( z->pos_bub() ) ) {
        bool any_materials_match = false;

        // there is no whitelist or blacklist so allow anything.
        if( absorb_material.empty() && no_absorb_material.empty() ) {
            any_materials_match = true;
            // there is a whitelist but no blacklist
        } else if( !absorb_material.empty() && no_absorb_material.empty() ) {
            for( const material_type *mat_type : ccb::domains::items::made_of_types( elem ) ) {
                if( std::find( absorb_material.begin(), absorb_material.end(),
                               mat_type->id ) != absorb_material.end() ) {
                    any_materials_match = true;
                }
            }
            // there is no whitelist but there is a blacklist
        } else if( absorb_material.empty() && !no_absorb_material.empty() ) {
            bool found = false;
            for( const material_type *mat_type : ccb::domains::items::made_of_types( elem ) ) {
                if( std::find( no_absorb_material.begin(), no_absorb_material.end(),
                               mat_type->id ) != no_absorb_material.end() ) {
                    found = true;
                }
            }
            // if the item wasn't on the blacklist, it's allowed
            if( !found ) {
                any_materials_match = true;
            }
            // there is a whitelist and a blacklist
        } else if( !absorb_material.empty() && !no_absorb_material.empty() ) {
            for( const material_type *mat_type : ccb::domains::items::made_of_types( elem ) ) {
                if( !( std::find( no_absorb_material.begin(), no_absorb_material.end(),
                                  mat_type->id ) != no_absorb_material.end() ) ) {
                    // the item wasn't found on the blacklist so check the whitelist
                    if( std::find( absorb_material.begin(), absorb_material.end(),
                                   mat_type->id ) != absorb_material.end() ) {
                        any_materials_match = true;
                    }
                }
            }
        }

        // make sure we don't absorb the wrong types of items
        if( !any_materials_match ) {
            continue;
        }

        add_msg_if_player_sees( *z,
                                _( "The %s flows around the %s and it is quickly dissolved!" ),
                                z->name(), elem.display_name() );

        int volume_in_ml = units::to_milliliter( elem.volume() );
        // Allows the monster to exceed normal max HP. Split occurs as normal max HP * 2.
        z->set_hp( z->get_hp() + std::max( volume_in_ml / ml_per_hp.value(), 1 ) );
        int absorb_move_cost = static_cast<int>( z->type->absorb_move_cost_per_ml * volume_in_ml );
        absorb_move_cost = std::max( absorb_move_cost, z->type->absorb_move_cost_min );
        if( z->type->absorb_move_cost_max != -1 ) {
            absorb_move_cost = clamp( absorb_move_cost, z->type->absorb_move_cost_min,
                                      z->type->absorb_move_cost_max );
        }
        z->mod_moves( -absorb_move_cost );
        consumed_items.push_back( &elem );
        // stop consuming once we're out of moves
        if( z->get_moves() <= 0 ) {
            break;
        }
    }
    for( item *it : consumed_items ) {
        // check if the item being removed is a corpse so that the items are dropped.
        // only do this if the monster is selectively eating flesh
        if( it->is_container() && !absorb_material.empty() ) {
            ccb::domains::items::spill_contents( *(it), &here, z->pos_bub() );
        }
        here.i_rem( z->pos_bub(), it );
    }

    return !consumed_items.empty();
}

bool mattack::eat_food( monster *z )
{
    map &here = target_map( z );
    for( const tripoint_bub_ms &p : here.points_in_radius( z->pos_bub(), 1 ) ) {
        //Protect crop seeds from carnivores, give omnivores eat_crop special also
        if( here.has_flag( ter_furn_flag::TFLAG_PLANT, p ) ) {
            continue;
        }
        // Don't snap up food RIGHT under the player's nose.
        const ccb::sim::WorldRuntime *const rt = z->world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        if( z->friendly &&
            rl_dist( rt->player().pos_bub(), p ) <= 2 ) {
            continue;
        }
        map_stack items = here.i_at( p );
        for( item &item : items ) {
            //Fun limit prevents scavengers from eating feces
            if( !item.is_food() || ccb::domains::items::get_comestible_fun( item ) < -20 || item.has_flag( flag_INEDIBLE ) ||
                item.made_of( material_water ) ) {
                continue;
            }
            //Don't eat own eggs
            if( z->type->baby_type.baby_egg != item.type->get_id() ) {
                int consumed = 1;
                if( item.count_by_charges() ) {
                    add_msg_if_player_sees( *z, _( "The %1s eats the %2s." ), z->name(), item.display_name() );
                    here.use_charges( p, 1, item.type->get_id(), consumed );
                } else {
                    add_msg_if_player_sees( *z, _( "The %1s gobbles up the %2s." ), z->name(), item.display_name() );
                    here.use_amount( p, 1, item.type->get_id(), consumed );
                }
                return true;
            }
        }
    }
    return true;
}

bool mattack::eat_carrion( monster *z )
{
    map &here = target_map( z );
    for( const tripoint_bub_ms &p : here.points_in_radius( z->pos_bub(), 1 ) ) {
        // Don't snap up food RIGHT under the player's nose.
        const ccb::sim::WorldRuntime *const rt = z->world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        if( rl_dist( rt->player().pos_bub(), p ) <= 2 ) {
            continue;
        }
        map_stack items = here.i_at( p );
        for( item &item : items ) {
            //TODO: Completely eaten corpses should leave bones and other inedibles.
            if( item.has_flag( flag_CORPSE ) && item.damage() < item.max_damage() &&
                ( item.made_of( material_flesh ) || item.made_of( material_iflesh ) ||
                  item.made_of( material_hflesh ) || item.made_of( material_veggy ) ) ) {
                ccb::domains::items::mod_damage( item,  700 );
                if( item.damage() >= item.max_damage() && ccb::domains::items::can_revive( item ) ) {
                    item.set_flag( flag_PULPED );
                }
                add_msg_if_player_sees( *z, _( "The %1s gnaws on the %2s." ), z->name(), item.display_name() );
                return true;
            }
        }
    }
    return true;
}

bool mattack::graze( monster *z )
{
    map &here = target_map( z );
    //Grazers eat grass and entire plants or bushes. Toxic/inedible plants can be blacklisted with GRAZER_INEDIBLE.
    for( const tripoint_bub_ms &p : here.points_in_radius( z->pos_bub(), 1 ) ) {
        //Don't eat grass right next to the player.
        const ccb::sim::WorldRuntime *const rt = z->world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        if( z->friendly &&
            rl_dist( rt->player().pos_bub(), p ) <= 2 ) {
            continue;
        }
        if( here.has_flag( ter_furn_flag::TFLAG_FLOWER, p ) &&
            !here.has_flag( ter_furn_flag::TFLAG_GRAZER_INEDIBLE, p ) ) {
            here.furn_set( p, furn_str_id::NULL_ID() );
            //Calorie amount is based on the "small_plant" dummy item, as with the grazer mutation.
            return true;
        }
        if( here.has_flag( ter_furn_flag::TFLAG_SHRUB, p ) &&
            !here.has_flag( ter_furn_flag::TFLAG_GRAZER_INEDIBLE, p ) ) {
            add_msg_if_player_sees( *z, _( "The %1s eats the %2s." ), z->name(), here.tername( p ) );
            here.ter_set( p, ter_t_dirt );
            //Calorie amount is based on the "underbrush" dummy item, as with the grazer mutation.
            return true;
        }
        if( here.has_flag( ter_furn_flag::TFLAG_GRAZABLE, p ) ) {
            here.ter_set( p, ccb::domains::maps::get_ter_transforms_into( here,  p ) );
            //Calorie amount is based on the "grass" dummy item, as with the grazer mutation.
            return true;
        }
    }
    return true;
}

bool mattack::browse( monster *z )
{
    map &here = target_map( z );
    //Browsers eat fruit/nuts/etc off of seasonally harvestable plants and trees.
    for( const tripoint_bub_ms &p : here.points_in_radius( z->pos_bub(), 1 ) ) {
        // Don't forage for food if the player is right there.
        const ccb::sim::WorldRuntime *const rt = z->world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        if( z->friendly &&
            rl_dist( rt->player().pos_bub(), p ) <= 2 ) {
            continue;
        }
        if( here.has_flag( ter_furn_flag::TFLAG_BROWSABLE, p ) ) {
            const harvest_id harvest = ccb::domains::maps::get_harvest( here,  p );
            if( !harvest.is_null() || !harvest->empty() ) {
                add_msg_if_player_sees( *z, _( "The %1s eats from the %2s." ), z->name(), here.tername( p ) );
                here.ter_set( p, ccb::domains::maps::get_ter_transforms_into( here,  p ) );
                //Calorie amount is based on the "underbrush" dummy item, as with the grazer mutation.
                return true;
            }
        }
    }
    return true;
}

bool mattack::shriek( monster *z )
{
    const map &here = target_map( z );

    Creature *target = z->attack_target();
    if( target == nullptr ||
        rl_dist( z->pos_abs(), target->pos_abs() ) > 4 ||
        !z->sees( here, *target ) ) {
        return false;
    }

    // It takes a while
    z->mod_moves( -to_moves<int>( 1_seconds ) * 2.4 );
    sounds::sound( z->world(), z->pos_bub(), 50, sounds::sound_t::alert, _( "a terrible shriek!" ),
                   false, "shout", "shriek" );
    return true;
}

bool mattack::shriek_alert( monster *z )
{
    const map &here = target_map( z );

    if( !z->can_act() || z->has_effect( effect_shrieking ) ) {
        return false;
    }

    Creature *target = z->attack_target();

    if( target == nullptr || rl_dist( z->pos_bub(), target->pos_bub() ) > 15 ||
        !z->sees( here, *target ) ) {
        return false;
    }
    add_msg_if_player_sees( *z, _( "The %s begins shrieking!" ), z->name() );
    z->mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );
    sounds::sound( here.world(), z->pos_bub(), 120, sounds::sound_t::alert, _( "a piercing wail!" ),
                   false, "shout", "wail" );
    z->add_effect( effect_shrieking, 1_minutes );

    return true;
}

bool mattack::shriek_stun( monster *z )
{
    map &here = target_map( z );

    if( !z->can_act() || !z->has_effect( effect_shrieking ) ) {
        return false;
    }

    Creature *target = z->attack_target();
    if( target == nullptr ) {
        return false;
    }

    int dist = rl_dist( z->pos_bub(), target->pos_bub() );
    // Currently the cone is 2D, so don't use it for 3D attacks
    if( dist > 7 ||
        z->posz() != target->posz() ||
        !z->sees( here, *target ) ) {
        return false;
    }

    units::angle target_angle = coord_to_angle( z->pos_bub(), target->pos_bub() );
    units::angle cone_angle = 20_degrees;
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &cone : here.points_in_radius( z->pos_bub(), 4 ) ) {
        units::angle tile_angle = coord_to_angle( z->pos_bub().raw(), cone.raw() );
        units::angle diff = units::abs( target_angle - tile_angle );
        // Skip the target, because it's outside cone or it's the source
        if( diff + cone_angle > 360_degrees || diff > cone_angle || cone == z->pos_bub() ) {
            continue;
        }
        // Affect the target
        // Small bash to every square, silent to not flood message box
        ccb::domains::maps::bash( here,  cone, 4, true );

        // If a monster is there, chance for stun
        Creature *target = creatures.creature_at( cone );
        if( target == nullptr ) {
            continue;
        }
        if( ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  dist / 2 ) &&
            !target->is_immune_effect( effect_deaf ) ) {
            target->add_effect( effect_dazed,
                                ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  1_minutes, 2_minutes ),
                                false, ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  1,
                                        ( 15 - dist ) / 3 ) );
        }

    }

    return true;
}

bool mattack::rattle( monster *z )
{
    const map &here = target_map( z );

    // TODO: Let it rattle at non-player friendlies
    const int min_dist = z->friendly != 0 ? 1 : 4;
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Creature *target = &rt->player();
    // Can't use attack_target - the snake has no target
    if( rl_dist( z->pos_abs(), target->pos_abs() ) > min_dist ||
        !z->sees( here, *target ) ) {
        return false;
    }

    // It takes a very short while
    z->mod_moves( -to_moves<int>( 1_seconds ) * 0.2 );
    sounds::sound( z->world(), z->pos_bub(), 10, sounds::sound_t::alarm,
                   _( "a sibilant rattling sound!" ), false, "misc", "rattling" );

    return true;
}

bool mattack::absorb_meat( monster *z )
{
    //Absorb no more than 1/10th monster's volume, times the volume of a meat chunk
    const int monster_volume = units::to_liter( z->get_volume() );
    const float average_meat_chunk_volume = 0.5f;
    // TODO: dynamically get volume of meat
    const int max_meat_absorbed = monster_volume / 10.0f * average_meat_chunk_volume;
    //For every milliliter of meat absorbed, heal this many HP
    const float meat_absorption_factor = 0.01f;
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    map &here = target_map( z );
    //Search surrounding tiles for meat
    for( const tripoint_bub_ms &p : here.points_in_radius( z->pos_bub(), 1 ) ) {
        map_stack items = here.i_at( p );
        for( item &current_item : items ) {
            const material_id current_item_material = ccb::domains::items::get_base_material( current_item ).ident();
            if( current_item_material == material_flesh ||
                current_item_material == material_hflesh ) {
                //We have something meaty! Calculate how much it will heal the monster
                const int ml_of_meat = units::to_milliliter<int>( current_item.volume() );
                const int total_charges = current_item.count();
                const int ml_per_charge = ml_of_meat / total_charges;
                //We have a max size of meat here to avoid absorbing whole corpses.
                if( ml_per_charge > max_meat_absorbed * 1000 ) {
                    ccb::sim::messages::push( player_character.world(),  m_info,
                                              _( "The %1$s quivers hungrily in the direction of the %2$s." ), z->name(),
                                              current_item.tname() );
                    return false;
                }
                if( current_item.count_by_charges() ) {
                    //Choose a random amount of meat charges to absorb
                    int meat_absorbed = std::min( max_meat_absorbed, ccb::sim::random::range( player_character.world(),
                                                  1, total_charges ) );
                    const int hp_to_heal = meat_absorbed * ml_per_charge * meat_absorption_factor;
                    z->heal( hp_to_heal, true );
                    here.use_charges( p, 0, current_item.type->get_id(), meat_absorbed );
                } else {
                    //Only absorb one meaty item
                    int meat_absorbed = 1;
                    const int hp_to_heal = meat_absorbed * ml_per_charge * meat_absorption_factor;
                    z->heal( hp_to_heal, true );
                    here.use_amount( p, 0, current_item.type->get_id(), meat_absorbed );
                }
                if( player_character.sees( here, *z ) ) {
                    ccb::sim::messages::push( player_character.world(),  m_warning,
                                              _( "The %1$s absorbs the %2$s, growing larger." ), z->name(),
                                              current_item.tname() );
                    add_msg_debug( debugmode::DF_MATTACK, "The %1$s now has %2$s out of %3$s hp", z->name(),
                                   z->get_hp(),
                                   z->get_hp_max() );
                }
                return true;
            }
        }
    }
    return false;
}

bool mattack::blow_whistle( monster *z )
{
    const map &here = target_map( z );

    if( z->friendly ) {
        // TODO: handle friendly monsters
        return false;
    }
    // Only blow whistle if we can see you!
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    if( !z->sees( here, rt->player() ) ) {
        return false;
    }
    add_msg_if_player_sees( *z, m_warning, _( "The %1$s loudly blows their whistle!" ), z->name() );
    // should match the loudness of whistle item
    sounds::sound( here.world(), z->pos_bub( here ), 100, sounds::sound_t::alarm, _( "FWEEEET!" ),
                   false, "misc", "whistle" );

    return true;
}

static void parrot_common( monster *parrot )
{
    // It takes a while
    parrot->mod_moves( -to_moves<int>( 1_seconds ) );
    const SpeechBubble &speech = get_speech( parrot->type->id.str(),
                                 ( parrot != nullptr ? parrot->world() : nullptr ) );
    sounds::sound( parrot != nullptr ? parrot->world() : nullptr, parrot->pos_bub(), speech.volume,
                   sounds::sound_t::speech, speech.text.translated(), false, "speech",
                   parrot->type->id.str() );
}

bool mattack::parrot( monster *z )
{
    if( z->has_effect( effect_shrieking ) ) {
        sounds::sound( z->world(), z->pos_bub(), 120, sounds::sound_t::alert,
                       _( "a piercing wail!" ), false, "shout", "wail" );
        z->mod_moves( -to_moves<int>( 1_seconds ) * 0.4 );
        return false;
    } else if( ccb::sim::random::chance( ( z != nullptr ? z->world() : nullptr ),  20 ) ) {
        parrot_common( z );
        return true;
    }

    return false;
}

bool mattack::parrot_at_danger( monster *parrot )
{
    const map &here = target_map( parrot );
    const ccb::sim::WorldRuntime *const rt = parrot->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );

    Creature *other = rt->creatures()->find_reachable(
                          *parrot, [parrot,
    &here]( Creature * creature ) {
        if( !creature->is_hallucination() && ccb::sim::random::chance( here.world(),  20 ) ) {
            if( creature->has_multi_part_anatomy() ) {
                return creature->attitude_to( *parrot ) == Creature::Attitude::HOSTILE &&
                       parrot->sees( here, *creature );
            } else {
                monster *monster = creature->as_monster();
                return ( monster->faction->attitude( parrot->faction ) == mf_attitude::MFA_HATE ||
                         ( monster->anger > 0 &&
                           monster->faction->attitude( parrot->faction ) == mf_attitude::MFA_BY_MOOD ) ) &&
                       parrot->sees( here, *monster );
            }
        }
        return false;
    } );

    if( other ) {
        parrot_common( parrot );
        return true;
    }

    return false;
}

bool mattack::eat_clone( monster *z )
{
    if( z->get_hp() >= 100 ) {
        return false;
    }

    map &here = target_map( z );

    const int search_range = 8;
    monster *nearest_clone = nullptr;
    int nearest_distance = search_range + 1;

    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &p : here.points_in_radius( z->pos_bub(), search_range ) ) {
        monster *critter = creatures.creature_at<monster>( p );
        if( critter != nullptr && critter->type->id == mon_devourer_daitya_clone ) {
            int distance = rl_dist( z->pos_bub(), critter->pos_bub() );
            if( distance < nearest_distance ) {
                nearest_distance = distance;
                nearest_clone = critter;
            }
        }
    }

    if( !nearest_clone ) {
        return false;
    }

    z->heal( 72, true );

    add_msg_if_player_sees( *z,
                            _( "An orifice on the side of %s swells and splits open, and a monstrous tongue reaches out grabbing the nearest Daitya clone and sucking it back inside the Daitya!" ),
                            z->name() );

    nearest_clone->quiet_death = true;
    nearest_clone->death_drops = false;
    nearest_clone->die( &here, z );

    return true;
}

bool mattack::doot( monster *z )
{
    z->mod_moves( -to_moves<int>( 3_seconds ) );
    add_msg_if_player_sees( *z, _( "The %s doots its trumpet!" ), z->name() );
    int spooks = 0;
    ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr );
    for( const tripoint_bub_ms &spookyscary : target_map( z ).points_in_radius( z->pos_bub(), 2 ) ) {
        if( !ccb::domains::game::is_empty( *rt, spookyscary ) ) {
            continue;
        }
        const int dist = rl_dist( z->pos_bub(), spookyscary );
        if( ( ccb::sim::random::chance( rt, dist + 3 ) ||
              spooks == 0 ) && spooks < 5 ) {
            add_msg_if_player_sees( rt, spookyscary, _( "A spooky skeleton rises from the ground!" ) );
            ccb::domains::game::place_critter_at( *rt, mon_zombie_skeltal_minion, spookyscary );
            spooks++;
            continue;
        }
    }
    sounds::sound( rt, z->pos_bub(), 200, sounds::sound_t::music, _( "DOOT." ), false,
                   "music_instrument", "trumpet" );
    return true;
}

bool mattack::speaker( monster *z )
{
    sounds::sound( z != nullptr ? z->world() : nullptr, z->pos_bub(), MAX_VIEW_DISTANCE,
                   sounds::sound_t::order,
                   SNIPPET.random_from_category( "speaker_warning",
                           ( z != nullptr ? z->world() : nullptr ) ).value_or( translation() ) );
    return true;
}
