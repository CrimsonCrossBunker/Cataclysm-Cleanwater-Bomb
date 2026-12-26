#include "domains/character/mutation.h"

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/combat/damage.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include <algorithm>
#include <functional>
#include <memory>
#include <unordered_map>

#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_combat_tech.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/relic.h"
#include "domains/systems/rng.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

static const flag_id json_flag_CANT_HEAL_EVERYONE( "CANT_HEAL_EVERYONE" );
static const flag_id json_flag_INTEGRATED( "INTEGRATED" );
static const flag_id json_flag_OVERSIZE( "OVERSIZE" );
static const flag_id json_flag_UNRESTRICTED( "UNRESTRICTED" );
static const itype_id itype_fake_burrowing( "fake_burrowing" );
static const json_character_flag json_flag_CHLOROMORPH( "CHLOROMORPH" );
static const json_character_flag json_flag_HUGE( "HUGE" );
static const json_character_flag json_flag_LARGE( "LARGE" );
static const json_character_flag json_flag_ROOTS2( "ROOTS2" );
static const json_character_flag json_flag_ROOTS3( "ROOTS3" );
static const json_character_flag json_flag_SHAPESHIFT_SIZE_HUGE( "SHAPESHIFT_SIZE_HUGE" );
static const json_character_flag json_flag_SHAPESHIFT_SIZE_LARGE( "SHAPESHIFT_SIZE_LARGE" );
static const json_character_flag json_flag_SHAPESHIFT_SIZE_SMALL( "SHAPESHIFT_SIZE_SMALL" );
static const json_character_flag json_flag_SHAPESHIFT_SIZE_TINY( "SHAPESHIFT_SIZE_TINY" );
static const json_character_flag json_flag_SMALL( "SMALL" );
static const json_character_flag json_flag_TEMPORARY_SHAPESHIFT( "TEMPORARY_SHAPESHIFT" );
static const json_character_flag json_flag_TINY( "TINY" );
static const json_character_flag json_flag_TREE_COMMUNION_PLUS( "TREE_COMMUNION_PLUS" );
static const move_mode_id move_mode_prone( "prone" );
static const mtype_id mon_player_blob( "mon_player_blob" );
static const trait_id trait_ACIDBLOOD( "ACIDBLOOD" );
static const trait_id trait_ARVORE_FOREST_MAPPING( "ARVORE_FOREST_MAPPING" );
static const trait_id trait_BURROW( "BURROW" );
static const trait_id trait_BURROWLARGE( "BURROWLARGE" );
static const trait_id trait_ECHOLOCATION( "ECHOLOCATION" );
static const trait_id trait_GASTROPOD_EXTREMITY2( "GASTROPOD_EXTREMITY2" );
static const trait_id trait_GASTROPOD_EXTREMITY3( "GASTROPOD_EXTREMITY3" );
static const trait_id trait_GLASSJAW( "GLASSJAW" );
static const trait_id trait_LONG_TONGUE2( "LONG_TONGUE2" );
static const trait_id trait_M_BLOOM( "M_BLOOM" );
static const trait_id trait_M_FERTILE( "M_FERTILE" );
static const trait_id trait_M_PROVENANCE( "M_PROVENANCE" );
static const trait_id trait_NAUSEA( "NAUSEA" );
static const trait_id trait_SLIMESPAWNER( "SLIMESPAWNER" );
static const trait_id trait_SNAIL_TRAIL( "SNAIL_TRAIL" );
static const trait_id trait_TREE_COMMUNION( "TREE_COMMUNION" );
static const trait_id trait_VOMITOUS( "VOMITOUS" );
static const trait_id trait_WEB_WEAVER( "WEB_WEAVER" );

void ccb::domains::character::recalculate_size( Character &char_self )
{
    if( char_self.has_flag( json_flag_TEMPORARY_SHAPESHIFT ) ) {
        if( char_self.has_flag( json_flag_SHAPESHIFT_SIZE_TINY ) ) {
            char_self.body_state().size_class = creature_size::tiny;
        } else if( char_self.has_flag( json_flag_SHAPESHIFT_SIZE_SMALL ) ) {
            char_self.body_state().size_class = creature_size::small;
        } else if( char_self.has_flag( json_flag_SHAPESHIFT_SIZE_LARGE ) ) {
            char_self.body_state().size_class = creature_size::large;
        } else if( char_self.has_flag( json_flag_SHAPESHIFT_SIZE_HUGE ) ) {
            char_self.body_state().size_class = creature_size::huge;
        } else {
            char_self.body_state().size_class = creature_size::medium;
        }
    } else {
        if( char_self.has_flag( json_flag_TINY ) ) {
            char_self.body_state().size_class = creature_size::tiny;
        } else if( char_self.has_flag( json_flag_SMALL ) ) {
            char_self.body_state().size_class = creature_size::small;
        } else if( char_self.has_flag( json_flag_LARGE ) ) {
            char_self.body_state().size_class = creature_size::large;
        } else if( char_self.has_flag( json_flag_HUGE ) ) {
            char_self.body_state().size_class = creature_size::huge;
        } else {
            char_self.body_state().size_class = creature_size::medium;
        }
    }
    char_self.mind().path_settings->size = char_self.body_state().size_class;
}

void ccb::domains::character::mutation_effect( Character &char_self,  const trait_id &mut,
        const bool worn_destroyed_override )
{
    map *const here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr )
                      ? &char_self.active_map()
                      : nullptr;

    if( mut.obj().vanity ) {
        return;
    }

    if( mut == trait_ACIDBLOOD ) {
        char_self.body_state().my_blood_type = blood_type::blood_acid;
    }

    if( mut == trait_GLASSJAW ) {
        ccb::domains::character::recalc_hp( char_self );
    }
    char_self.body_state().trait_flag_cache.clear();
    ccb::domains::character::recalculate_size( char_self );

    const mutation_branch &branch = mut.obj();

    for( const itype_id &armor : branch.integrated_armor ) {
        if( char_self.is_wearing( armor ) ) {
            continue;
        }
        item tmparmor( armor );
        char_self.wear_item( tmparmor, false, true, true, true );
    }

    ccb::domains::character::remove_worn_items_with( char_self,  [&]( item & armor ) {
        // Check for exceptions first
        if( armor.has_flag( json_flag_OVERSIZE ) ) {
            return false;
        }
        if( armor.has_flag( json_flag_INTEGRATED ) ) {
            return false;
        }
        if( armor.has_flag( json_flag_UNRESTRICTED ) ) {
            return false;
        }
        // initial check for rigid items to pull off, doesn't matter what else the item has you can only wear one rigid item
        if( branch.conflicts_with_item_rigid( armor ) ) {
            char_self.add_msg_player_or_npc( m_bad,
                                             _( "Your %s is pushed off!" ),
                                             _( "<npcname>'s %s is pushed off!" ),
                                             armor.tname() );
            if( here != nullptr ) {
                here->add_item_or_charges( char_self.pos_bub( *here ), armor );
            }
            return true;
        }
        if( !branch.conflicts_with_item( armor ) ) {
            return false;
        }
        // if an item gives an enchantment it shouldn't break or be shoved off
        for( const enchant_cache &ench : ccb::domains::items::get_proc_enchantments( armor ) ) {
            for( const trait_id &inner_mut : ench.get_mutations() ) {
                if( mut == inner_mut ) {
                    return false;
                }
            }
        }
        if( armor.type->relic_data ) {
            for( const enchantment &ench : armor.type->relic_data->get_defined_enchantments() ) {
                for( const trait_id &inner_mut : ench.get_mutations() ) {
                    if( mut == inner_mut ) {
                        return false;
                    }
                }
            }
        }
        if( !worn_destroyed_override && branch.destroys_gear ) {
            char_self.add_msg_player_or_npc( m_bad,
                                             _( "Your %s is destroyed!" ),
                                             _( "<npcname>'s %s is destroyed!" ),
                                             armor.tname() );
            if( here != nullptr ) {
                ccb::domains::items::spill_contents( armor, here, char_self.pos_bub( *here ) );
            }
        } else {
            char_self.add_msg_player_or_npc( m_bad,
                                             _( "Your %s is pushed off!" ),
                                             _( "<npcname>'s %s is pushed off!" ),
                                             armor.tname() );
            if( here != nullptr ) {
                here->add_item_or_charges( char_self.pos_bub( *here ), armor );
            }
        }
        return true;
    } );

    for( const std::pair<const mtype_id, int> &moncam : branch.moncams ) {
        ccb::domains::character::add_moncam( char_self,  moncam );
    }

    if( branch.starts_active ) {
        char_self.body_state().cached_mutations[mut].powered = true;
        if( char_self.body_state().my_mutations.count( mut ) ) {
            char_self.body_state().my_mutations[mut].powered = true;
        }
    }
    ccb::domains::character::on_mutation_gain( char_self,  mut );
}

void ccb::domains::character::mutation_loss_effect( Character &char_self,  const trait_id &mut )
{
    if( mut.obj().vanity ) {
        return;
    }

    // give the player a random new blood type, regardless of what it was before
    if( mut == trait_ACIDBLOOD ) {
        ccb::domains::character::randomize_blood( char_self );
    }

    if( mut == trait_GLASSJAW ) {
        ccb::domains::character::recalc_hp( char_self );
    }
    char_self.body_state().trait_flag_cache.clear();
    ccb::domains::character::recalculate_size( char_self );

    const mutation_branch &branch = mut.obj();

    for( const itype_id &popped_armor : branch.integrated_armor ) {
        ccb::domains::character::remove_worn_items_with( char_self,  [&]( item & armor ) {
            return armor.typeId() == popped_armor;
        } );
    }

    if( !branch.enchantments.empty() ) {
        char_self.recalculate_bodyparts();
    }

    for( const std::pair<const mtype_id, int> &moncam : branch.moncams ) {
        ccb::domains::character::remove_moncam( char_self,  moncam.first );
    }

    ccb::domains::character::on_mutation_loss( char_self,  mut );
}

bool Character::has_active_mutation( const trait_id &b ) const
{
    const auto iter = body_state_.cached_mutations.find( b );
    return iter != body_state_.cached_mutations.end() && iter->second.powered;
}

time_duration ccb::domains::character::get_cost_timer( const Character &char_self,
        const trait_id &mut )
{
    const auto iter = char_self.body_state().cached_mutations.find( mut );
    const std::vector<trait_id> &all_mut = ccb::domains::character::get_functioning_mutations(
            char_self );
    const auto all_iter = std::find( all_mut.begin(), all_mut.end(), mut );
    if( iter != char_self.body_state().cached_mutations.end() ) {
        return iter->second.charge;
    } else if( all_iter == all_mut.end() ) {
        // dont have the mutation personally and can't find it in enchantments (this shouldn't happen)
        debugmsg( "Tried to get cost timer of %s but doesn't have this mutation.", mut.c_str() );
    }
    // if we have the mutation from an item or something non character skip the warning and just process every turn
    return 0_turns;
}

void ccb::domains::character::set_cost_timer( Character &char_self,  const trait_id &mut,
        time_duration set )
{
    const auto iter = char_self.body_state().cached_mutations.find( mut );
    const std::vector<trait_id> &all_mut = ccb::domains::character::get_functioning_mutations(
            char_self );
    const auto all_iter = std::find( all_mut.begin(), all_mut.end(), mut );
    if( iter != char_self.body_state().cached_mutations.end() ) {
        iter->second.charge = set;
        char_self.body_state().trait_flag_cache.clear();
    } else if( all_iter == all_mut.end() ) {
        // don't have the mutation and don't have it from an item
        debugmsg( "Tried to set cost timer of %s but doesn't have this mutation.", mut.c_str() );
    }
}

void ccb::domains::character::mod_cost_timer( Character &char_self,  const trait_id &mut,
        time_duration mod )
{
    ccb::domains::character::set_cost_timer( char_self,  mut,
            ccb::domains::character::get_cost_timer( char_self,  mut ) + mod );
}

bool ccb::domains::character::is_category_allowed( const Character &char_self,
        const std::vector<mutation_category_id> &category )
{
    bool allowed = false;
    bool restricted = false;
    for( const trait_id &mut : char_self.get_mutations( true, true ) ) {
        if( !mut.obj().allowed_category.empty() ) {
            restricted = true;
        }
        for( const mutation_category_id &Mu_cat : category ) {
            if( mut.obj().allowed_category.count( Mu_cat ) ) {
                allowed = true;
                break;
            }
        }

    }
    if( !restricted ) {
        allowed = true;
    }
    return allowed;

}

bool ccb::domains::character::is_category_allowed( const Character &char_self,
        const mutation_category_id &category )
{
    bool allowed = false;
    bool restricted = false;
    for( const trait_id &mut : char_self.get_mutations( true, true ) ) {
        for( const mutation_category_id &Ch_cat : mut.obj().allowed_category ) {
            restricted = true;
            if( Ch_cat == category ) {
                allowed = true;
            }
        }
    }
    if( !restricted ) {
        allowed = true;
    }
    return allowed;
}

bool ccb::domains::character::can_use_heal_item( const Character &char_self,  const item &med )
{
    const itype_id heal_id = med.typeId();

    bool can_use = false;
    bool got_restriction = false;

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        if( !mut.obj().can_only_heal_with.empty() ) {
            got_restriction = true;
        }
        if( mut.obj().can_only_heal_with.count( heal_id ) ) {
            can_use = true;
            break;
        }
    }
    if( !got_restriction ) {
        can_use = !med.has_flag( json_flag_CANT_HEAL_EVERYONE );
    }

    if( !can_use ) {
        for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
            if( mut.obj().can_heal_with.count( heal_id ) ) {
                can_use = true;
                break;
            }
        }
    }

    return can_use;
}

bool ccb::domains::character::can_install_cbm_on_bp( const Character &char_self,
        const std::vector<bodypart_id> &bps )
{
    bool can_install = true;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        for( const bodypart_id &bp : bps ) {
            if( mut.obj().no_cbm_on_bp.count( bp.id() ) ) {
                can_install = false;
                break;
            }
        }
    }
    return can_install;
}

void Character::activate_mutation( const trait_id &mut )
{
    ccb::domains::character::activate_cached_mutation( *this,  mut );
    if( body_state_.my_mutations.count( mut ) ) {
        body_state_.my_mutations[mut] = body_state_.cached_mutations[mut];
    }
}

namespace
{

void activate_tree_communion_mutation( Character &char_self, map &here,
                                       Character::trait_data &tdata )
{
    tdata.powered = false;
    if( char_self.world() == nullptr || char_self.world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *char_self.world()->overmaps();
    if( !omb.ter( char_self.pos_abs_omt() ).obj().is_wooded() ) {
        char_self.add_msg_if_player( m_info, _( "You can only do that in a wooded area." ) );
        return;
    }        // Check for adjacent trees.
    bool adjacent_tree = false;
    for( const tripoint_bub_ms &p2 : here.points_in_radius( char_self.pos_bub( here ), 1 ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_TREE, p2 ) ) {
            adjacent_tree = true;
        }
    }

    if( !adjacent_tree ) {
        char_self.add_msg_if_player( m_info, _( "You can only do that next to a tree." ) );
        return;
    }

    if( char_self.has_flag( json_flag_TREE_COMMUNION_PLUS ) ) {
        char_self.add_msg_if_player(
            _( "You close your eyes and reach out to the spirits of the forest." ) );
    } else if( char_self.has_flag( json_flag_ROOTS2 ) || char_self.has_flag( json_flag_ROOTS3 ) ||
               char_self.has_flag( json_flag_CHLOROMORPH ) ) {
        char_self.add_msg_if_player( _( "You reach out to the trees with your roots." ) );
    } else {
        char_self.set_movement_mode( move_mode_prone );
        char_self.add_msg_if_player(
            _( "You lay next to the trees letting your hair roots tangle with the trees." ) );
    }

    time_duration startup_time;
    if( char_self.has_flag( json_flag_TREE_COMMUNION_PLUS ) ) {
        startup_time = ccb::sim::random::range( char_self.world(),  10_minutes, 20_minutes );
    } else if( char_self.has_flag( json_flag_ROOTS2 ) || char_self.has_flag( json_flag_ROOTS3 ) ||
               char_self.has_flag( json_flag_CHLOROMORPH ) ) {
        startup_time = ( char_self.has_flag( json_flag_ROOTS3 ) ||
                         char_self.has_flag( json_flag_CHLOROMORPH ) ) ? ccb::sim::random::range( char_self.world(),
                                 15_minutes,
                                 30_minutes ) : ccb::sim::random::range( char_self.world(),  60_minutes, 90_minutes );
    } else {
        startup_time = ccb::sim::random::range( char_self.world(),  120_minutes, 180_minutes );
    }
    char_self.assign_activity( tree_communion_activity_actor( to_turns<int>( startup_time ) ) );
}

bool mutation_has_pending_choice( const ccb::sim::WorldRuntime *const rt ) noexcept
{
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( rt );
    return cs != nullptr && cs->has_pending_choice();
}

struct mutation_cost_snapshot {
    bool paid_cost = false;
    bool prev_powered = false;
    time_duration prev_charge = 0_turns;
    int cost = 0;
};

void restore_mutation_activation_cost( Character &char_self, const trait_id &mut,
                                       const mutation_branch &mdata,
                                       const mutation_cost_snapshot &snap )
{
    const auto it = char_self.body_state().cached_mutations.find( mut );
    if( it != char_self.body_state().cached_mutations.end() ) {
        it->second.powered = snap.prev_powered;
        it->second.charge = snap.prev_charge;
    }
    if( !snap.paid_cost ) {
        return;
    }
    if( mdata.hunger ) {
        char_self.mod_stored_kcal( snap.cost );
    }
    if( mdata.thirst ) {
        char_self.mod_thirst( -snap.cost );
    }
    if( mdata.sleepiness ) {
        char_self.mod_sleepiness( -snap.cost );
    }
    if( mdata.mana ) {
        char_self.progression().magic->mod_mana( char_self, snap.cost );
    }
    if( mdata.stamina ) {
        char_self.mod_stamina( snap.cost );
    }
    char_self.body_state().trait_flag_cache.clear();
    ccb::domains::character::recalc_sight_limits( char_self );
    if( !mut->enchantments.empty() ) {
        char_self.recalculate_enchantment_cache();
    }
}

bool trigger_activated_mutation_effect( Character &char_self, map *here, const trait_id &mut,
                                        const mutation_branch &mdata, Character::trait_data &tdata )
{
    if( mut == trait_WEB_WEAVER ) {
        if( here != nullptr ) {
            here->add_field( char_self.pos_bub( *here ), fd_web, 1 );
        }
        char_self.add_msg_if_player( _( "You start spinning web with your spinnerets!" ) );
    } else if( mut == trait_LONG_TONGUE2 ||
               mut == trait_GASTROPOD_EXTREMITY2 ||
               mut == trait_GASTROPOD_EXTREMITY3 ) {
        tdata.powered = false;
        char_self.assign_activity( pull_creature_activity_actor( 1_seconds, mut ) );
    } else if( mut == trait_SNAIL_TRAIL ) {
        if( here != nullptr ) {
            here->add_field( char_self.pos_bub( *here ), fd_sludge, 1 );
        }
        char_self.add_msg_if_player( _( "You start leaving a trail of sludge as you go." ) );
    } else if( mut == trait_BURROW || mut == trait_BURROWLARGE ) {
        tdata.powered = false;
        const std::uint64_t act_gen = char_self.mind().activity.identity_generation();
        const bool had_act = static_cast<bool>( char_self.mind().activity );
        item burrowing_item( itype_fake_burrowing );
        char_self.invoke_item( &burrowing_item );
        const bool started = char_self.mind().activity &&
                             ( !had_act || char_self.mind().activity.identity_generation() != act_gen );
        return started;
    } else if( mut == trait_SLIMESPAWNER ) {
        monster *const slime =
            ( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr )
            ? ccb::domains::game::place_critter_around(
                *char_self.world(), mon_player_blob,
                char_self.pos_bub( char_self.world()->current_map() ), 1 )
            : nullptr;
        if( !slime ) {
            // Oops, no room to divide!
            char_self.add_msg_if_player( m_bad,
                                         _( "You focus, but are too hemmed in to birth a new slime microbian!" ) );
            tdata.powered = false;
            return false;
        }
        char_self.add_msg_if_player( m_good,
                                     _( "You focus, and with a pleasant splitting feeling, birth a new slime microbian!" ) );
        slime->friendly = -1;
        char_self.add_msg_if_player( m_good, SNIPPET.random_from_category( "slime_generate",
                                     char_self.world() ).value_or(
                                         translation() ).translated() );
        tdata.powered = false;
    } else if( mut == trait_NAUSEA || mut == trait_VOMITOUS ) {
        char_self.vomit();
        tdata.powered = false;
    } else if( mut == trait_M_FERTILE ) {
        ccb::domains::character::spores( char_self );
        tdata.powered = false;
    } else if( mut == trait_M_BLOOM ) {
        ccb::domains::character::blossoms( char_self );
        tdata.powered = false;
    } else if( mut == trait_M_PROVENANCE ) {
        ccb::domains::character::spores( char_self ); // double trouble!
        ccb::domains::character::blossoms( char_self );
        tdata.powered = false;
    } else if( mut == trait_ECHOLOCATION ) {
        ccb::domains::character::echo_pulse( char_self );
        char_self.deactivate_mutation( mut );
    } else if( mut == trait_TREE_COMMUNION || mut == trait_ARVORE_FOREST_MAPPING ) {
        if( here != nullptr ) {
            activate_tree_communion_mutation( char_self, *here, tdata );
        }
    } else if( !mdata.spawn_item.is_empty() ) {
        item tmpitem( mdata.spawn_item );
        char_self.i_add_or_drop( tmpitem );
        char_self.add_msg_if_player( mdata.spawn_item_message() );
        tdata.powered = false;
    } else if( !mdata.ranged_mutation.is_empty() ) {
        char_self.add_msg_if_player( mdata.ranged_mutation_message() );
        avatar_action::fire_ranged_mutation( char_self, item( mdata.ranged_mutation ) );
        tdata.powered = false;
    }
    return true;
}

} // namespace

void ccb::domains::character::activate_cached_mutation( Character &char_self,  const trait_id &mut )
{
    const mutation_branch &mdata = mut.obj();
    Character::trait_data &initial = char_self.body_state().cached_mutations[mut];
    int cost = mdata.cost;
    // You can take yourself halfway to Near Death levels of hunger/thirst.
    // Sleepiness can go to Exhausted.
    if( !ccb::domains::character::can_power_mutation( char_self,  mut ) ) {
        // Insufficient Foo to *maintain* operation is handled in player::suffer
        char_self.add_msg_if_player( m_warning, _( "You feel like using your %s would kill you!" ),
                                     char_self.mutation_name( mut ) );
        return;
    }

    mutation_cost_snapshot snap{ false, initial.powered, initial.charge, cost };
    char_self.body_state().trait_flag_cache.clear();
    if( initial.powered && initial.charge > 0_turns ) {
        // Already-on units just lose a bit of charge
        initial.charge -= 1_turns;
    } else {
        // Not-on units, or those with zero charge, have to pay the power cost
        snap.paid_cost = true;
        if( mdata.cooldown > 0_turns ) {
            initial.charge = mdata.cooldown - 1_turns;
        }
        if( mdata.hunger ) {
            // burn some energy
            char_self.mod_stored_kcal( -cost );
        }
        if( mdata.thirst ) {
            char_self.mod_thirst( cost );
        }
        if( mdata.sleepiness ) {
            char_self.mod_sleepiness( cost );
        }
        if( mdata.mana ) {
            char_self.progression().magic->mod_mana( char_self, -cost );
        }
        if( mdata.stamina ) {
            char_self.mod_stamina( -cost );
        }
        initial.powered = true;
        ccb::domains::character::recalc_sight_limits( char_self );
    }

    if( !mut->enchantments.empty() ) {
        char_self.recalculate_enchantment_cache();
    }

    if( mdata.platform_on_activate ) {
        mdata.platform_on_activate( char_self, mut );
        if( mutation_has_pending_choice( char_self.world() ) ) {
            restore_mutation_activation_cost( char_self, mut, mdata, snap );
            return;
        }
        const auto current = char_self.body_state().cached_mutations.find( mut );
        if( current == char_self.body_state().cached_mutations.end() ) {
            return;
        }
        current->second.powered = mdata.activated_is_setup;
    }
    ccb::sim::scripting::domain_script_port( char_self.world() ).dispatch_native_hook(
    "on_mutation_activated", {
        { "character", static_cast<const Character *>( ( &char_self ) ) },
        { "mutation", ccb::sim::scripting::DomainCallbackId{ "mutation", mut.str() } }
    } );
    const auto current = char_self.body_state().cached_mutations.find( mut );
    if( current == char_self.body_state().cached_mutations.end() ) {
        return;
    }
    Character::trait_data &tdata = current->second;

    if( mdata.transform ) {
        const cata::value_ptr<mut_transform> trans = mdata.transform;
        char_self.mod_moves( - trans->moves );
        ccb::domains::character::switch_mutations( char_self,  mut, trans->target, trans->active,
                trans->safe );

        if( !mdata.transform->msg_transform.empty() ) {
            char_self.add_msg_if_player( m_neutral, mdata.transform->msg_transform );
        }
        ccb::domains::character::notify_conditions_changed( char_self );
        return;
    }

    map *const here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr )
                      ? &char_self.active_map()
                      : nullptr;
    if( !trigger_activated_mutation_effect( char_self, here, mut, mdata, tdata ) ||
        mutation_has_pending_choice( char_self.world() ) ) {
        restore_mutation_activation_cost( char_self, mut, mdata, snap );
        return;
    }
    ccb::domains::character::notify_conditions_changed( char_self );
}

void Character::deactivate_mutation( const trait_id &mut )
{
    const bool was_powered = has_active_mutation( mut );
    body_state_.cached_mutations[mut].powered = false;
    body_state_.trait_flag_cache.clear();

    ccb::domains::character::recalc_sight_limits( *this );
    const mutation_branch &mdata = mut.obj();
    if( mdata.transform ) {
        const cata::value_ptr<mut_transform> trans = mdata.transform;
        mod_moves( -trans->moves );
        ccb::domains::character::switch_mutations( *this,  mut, trans->target, trans->active, trans->safe );
    }

    if( !mut->enchantments.empty() ) {
        recalculate_enchantment_cache();
    }

    if( mdata.platform_on_deactivate ) {
        mdata.platform_on_deactivate( *this, mut );
    }
    if( mdata.transform && !mdata.transform->msg_transform.empty() ) {
        add_msg_if_player( m_neutral, mdata.transform->msg_transform );
    }

    if( was_powered ) {
        ccb::sim::scripting::domain_script_port( world() ).dispatch_native_hook(
        "on_mutation_deactivated", {
            { "character", static_cast<const Character *>( this ) },
            { "mutation", ccb::sim::scripting::DomainCallbackId{ "mutation", mut.str() } }
        } );
    }
    ccb::domains::character::notify_conditions_changed( *this );
}

trait_id ccb::domains::character::trait_by_invlet( const Character &char_self,  const int ch )
{
    for( const std::pair<const trait_id, Character::trait_data> &mut :
         char_self.body_state().cached_mutations ) {
        if( mut.second.key == ch ) {
            return mut.first;
        }
    }
    return trait_id::NULL_ID();
}
