#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "dialogue_internal.h"
#include "domains/game/world_ops.h"
#include "sim/world/choice_session.h"
#include "domains/character/char_bionics_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"
#include "activities/actor_defs_zone_multi.h"
#include "activities/actor_defs_sort_mount.h"
#include "activities/actor_defs_wait_service.h"
#include "activities/actor_defs_vehicle_leisure.h"

static const efftype_id effect_asked_for_item( "asked_for_item" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_currently_busy( "currently_busy" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_pet( "pet" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_PARTIAL_BIONIC_LIMB( "PARTIAL_BIONIC_LIMB" );
static const morale_type morale_haircut( "morale_haircut" );
static const morale_type morale_shave( "morale_shave" );
static const mtype_id mon_chicken( "mon_chicken" );
static const mtype_id mon_cow( "mon_cow" );
static const mtype_id mon_horse( "mon_horse" );

using ccb::internal::dialogue_split::notify_or_popup_funcs;
using ccb::internal::dialogue_split::pick_follower_npc;

static void spawn_animal( npc &p, const mtype_id &mon );

void talk_function::buy_chicken( npc &p )
{
    spawn_animal( p, mon_chicken );
}
void talk_function::buy_horse( npc &p )
{
    spawn_animal( p, mon_horse );
}

void talk_function::buy_cow( npc &p )
{
    spawn_animal( p, mon_cow );
}

void spawn_animal( npc &p, const mtype_id &mon )
{
    ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr );
    if( monster *const mon_ptr = ccb::domains::game::place_critter_around( *rt, mon, p.pos_bub(),
                                 1 ) ) {
        mon_ptr->friendly = -1;
        mon_ptr->add_effect( effect_pet, 1_turns, true );
    } else {
        // TODO: handle this gracefully (return the money, proper in-character message from npc)
        add_msg_debug( debugmode::DF_NPC, "No space to spawn purchased pet" );
    }
}

void talk_function::start_trade( npc &p )
{
    npc_trading::trade( p.get_trade_delegate(), 0, _( "Trade" ) );
}

void talk_function::start_trade_for_dialogue( dialogue &d )
{
    Character *player = mission_dialogue::resolve_dialogue_character( d );
    npc *provider = mission_dialogue::resolve_dialogue_npc( d );
    ccb::sim::WorldRuntime *const rt =
        ( provider != nullptr && provider->world() != nullptr ) ? provider->world() : d.world();
    if( player != nullptr && rt != nullptr && rt->primary_avatar() != nullptr &&
        player == &rt->u() && provider ) {
        start_trade( *provider );
    } else if( player && provider && player->has_native_player_control() ) {
        d.request_remote_trade( { _( "Trade" ), true } );
    }
}

void talk_function::sort_loot( npc &p )
{
    p.assign_activity( zone_sort_activity_actor() );
}

void talk_function::do_construction( npc &p )
{
    p.assign_activity( multi_build_construction_activity_actor() );
}

void talk_function::do_mining( npc &p )
{
    p.assign_activity( multi_mine_activity_actor( false ) );
}

void talk_function::do_mopping( npc &p )
{
    p.assign_activity( multi_mop_activity_actor() );
}

void talk_function::do_read( npc &p )
{
    p.do_npc_read();
}

void talk_function::do_eread( npc &p )
{
    p.do_npc_read( true );
}

void talk_function::do_read_repeatedly( npc &p )
{
    p.assign_activity( multi_read_activity_actor() );
}

void talk_function::do_study( npc &p )
{
    p.assign_activity( multi_study_activity_actor() );
}

void talk_function::dismount( npc &p )
{
    p.npc_dismount();
}

void talk_function::find_mount( npc &p )
{
    ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    const shared_ptr_fast<npc> npc_lifetime = rt->creatures()->shared_from( p );
    // first find one nearby
    for( monster &critter : rt->creatures()->all_monsters() ) {
        if( p.can_mount( critter ) ) {
            // keep the horse still for some time, so that NPC can catch up to it and mount it.
            const shared_ptr_fast<monster> mount_lifetime =
                rt->creatures()->shared_from( critter );
            if( !npc_lifetime || !mount_lifetime ) {
                return;
            }
            p.chosen_mount = mount_lifetime;
            p.assign_activity(
                find_mount_activity_actor( mount_lifetime->uid().get_value() ) );
            // we found one, that's all we need.
            return;
        }
    }
    // if we got here and this was prompted by a renewal of the activity, and there are no valid monsters nearby, then cancel whole thing.
    if( p.has_player_activity() ) {
        p.revert_after_activity();
    }
}

void talk_function::do_butcher( npc &p )
{
    p.assign_activity( multi_butchery_activity_actor() );
}

void talk_function::do_chop_plank( npc &p )
{
    p.assign_activity( multi_chop_planks_activity_actor() );
}

void talk_function::do_vehicle_deconstruct( npc &p )
{
    p.assign_activity( multi_vehicle_deconstruct_activity_actor() );
}

void talk_function::do_vehicle_repair( npc &p )
{
    p.assign_activity( multi_vehicle_repair_activity_actor() );
}

void talk_function::do_chop_trees( npc &p )
{
    p.assign_activity( multi_chop_trees_activity_actor() );
}

void talk_function::do_farming( npc &p )
{
    p.assign_activity( multi_farm_activity_actor() );
}

void talk_function::do_fishing( npc &p )
{
    p.assign_activity( multi_fish_activity_actor() );
}

void talk_function::revert_activity( npc &p )
{
    p.revert_after_activity();
}

void talk_function::do_craft( npc &p )
{
    p.do_npc_craft();
}

void talk_function::do_disassembly( npc &p )
{
    p.assign_activity( multi_disassemble_activity_actor() );
}

static void bionic_install_common( npc &p, Character &patron, Character &patient )
{
    std::vector<item_location> candidates;
    std::unordered_set<const item *> seen;
    const auto collect_cbm = [&]( const item_location & loc ) {
        if( loc && loc->type != nullptr && loc->type->bionic && seen.insert( loc.get_item() ).second ) {
            candidates.push_back( loc );
        }
    };
    for( const item_location &loc : patron.all_items_loc() ) {
        collect_cbm( loc );
    }
    for( const item_location &loc : p.all_items_loc() ) {
        collect_cbm( loc );
    }
    ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    for( const tripoint_bub_ms &pos : here.points_in_radius( patron.pos_bub( here ), 5 ) ) {
        for( item &it : here.i_at( pos ) ) {
            collect_cbm( item_location( map_cursor( here, pos ), &it ) );
        }
    }
    if( candidates.empty() ) {
        return;
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( candidates.size() );
    for( std::size_t idx = 0; idx < candidates.size(); ++idx ) {
        const signed int price = npc_trading::bionic_install_price( p, patient, candidates[idx] );
        options.push_back( {
            std::to_string( idx ),
            candidates[idx]->tname() + " - " + format_money( price ),
            true
        } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                rt,
                ccb::protocol::ChoiceSpec::select_one(
                    "dialogue::install_bionic", _( "Install which bionic?" ), std::move( options ) ) );
    if( !ans || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<std::size_t>( *ans->selected_index ) >= candidates.size() ) {
        return;
    }
    item_location bionic = candidates[*ans->selected_index];

    if( !bionic ) {
        return;
    }

    const itype &it = *bionic.get_item()->type;
    //Makes the doctor awesome at installing but not perfect
    if( !ccb::domains::character::can_install_bionics( patient, it, p, false, 20 ) || !bionic ) {
        return;
    }

    item *tmp = bionic.get_item();
    tmp->set_var( VAR_TRADE_IGNORE, 1 );
    signed int price = npc_trading::bionic_install_price( p, patient, bionic );
    bool const ret = npc_trading::pay_npc( p, price );
    tmp->erase_var( VAR_TRADE_IGNORE );
    if( !ret ) {
        return;
    }

    std::optional<item> source_item = *bionic.get_item();
    // The patient paid the purchase price for this CBM (see bionic_install_price):
    // transfer ownership to the payer, otherwise the salvaged module dropped on
    // uninstall would still belong to the doctor's faction and picking it up would
    // be treated as theft.
    if( !source_item->is_owned_by( patient ) ) {
        source_item->set_owner( patron );
    }
    bionic.remove_item();
    ccb::domains::character::install_bionics( patient,  it, p, false, 20, source_item );
}

void talk_function::bionic_install( npc &p )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    Character &pc = p.world()->player();
    bionic_install( p, pc );
}

void talk_function::bionic_install( npc &p, Character &patient )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    bionic_install_common( p, p.world()->player(), patient );
}

void talk_function::bionic_install_allies( npc &p )
{
    npc *patient = pick_follower_npc( p.world() );
    if( !patient ) {
        return;
    }
    bionic_install( p, *patient );
}

void talk_function::give_equipment( npc &p )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    give_equipment( p, p.world()->player() );
}

void talk_function::give_equipment( npc &p, Character &u )
{
    give_equipment_allowance( p, u, 0 );
}

void talk_function::give_equipment_allowance( npc &p, int allowance )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    give_equipment_allowance( p, p.world()->player(), allowance );
}

void talk_function::give_equipment_allowance( npc &p, Character &player_character, int allowance )
{
    ccb::sim::WorldRuntime *const rt =
        player_character.world() != nullptr ? player_character.world() : p.world();
    const Character *const active_avatar =
        ( rt != nullptr && rt->primary_avatar() != nullptr ) ? &rt->u() : nullptr;
    npc_opinion &op = ( active_avatar != nullptr &&
                        &player_character == active_avatar &&
                        &p.opinion_of( player_character.getID() ) != &p.op_of_u &&
                        p.opinion_of( player_character.getID() ).owed == 0 &&
                        p.op_of_u.owed != 0 )
                      ? p.op_of_u
                      : p.opinion_of( player_character.getID() );
    std::vector<item_pricing> giving = npc_trading::init_selling( p );
    int chosen = -1;
    while( chosen == -1 && !giving.empty() ) {
        int index = ccb::sim::random::range( player_character.world(),  0, giving.size() - 1 );
        if( giving[index].price < op.owed + allowance ) {
            chosen = index;
        } else {
            giving.erase( giving.begin() + index );
        }
    }
    if( giving.empty() ) {
        if( active_avatar != nullptr && &player_character == active_avatar ) {
            notify_or_popup_funcs( player_character.world(), "npctalk_funcs::give_equipment",
                                   string_format( _( "%s has nothing to give!" ), p.get_name() ) );
        }
        return;
    }
    if( chosen < 0 || static_cast<size_t>( chosen ) >= giving.size() ) {
        debugmsg( "Chosen index is outside of available item range!" );
        chosen = 0;
    }
    item it = *giving[chosen].loc.get_item();
    giving[chosen].loc.remove_item();
    if( active_avatar != nullptr && &player_character == active_avatar ) {
        notify_or_popup_funcs( player_character.world(), "npctalk_funcs::give_equipment",
                               string_format( _( "%1$s gives you a %2$s." ), p.get_name(), it.tname() ) );
    }
    it.set_owner( player_character );
    player_character.i_add( it );
    allowance -= giving[chosen].price;
    if( allowance < 0 ) {
        op.owed += allowance;
    }
    p.add_effect( effect_asked_for_item, 3_hours );
}

void talk_function::lesser_give_aid( npc &p )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    lesser_give_aid( p, p.world()->player() );
}

void talk_function::lesser_give_aid( npc &p, Character &player_character )
{
    for( const bodypart_id &bp :
         player_character.get_all_body_parts( get_body_part_flags::only_main ) ) {
        player_character.heal( bp, ccb::sim::random::range( player_character.world(),  5, 15 ) );
        if( player_character.has_effect( effect_bleed, bp.id() ) ) {
            player_character.remove_effect( effect_bleed, bp );
        }
    }
    player_character.assign_activity( wait_npc_activity_actor( 15_minutes, p.get_name() ) );

    p.add_effect( effect_currently_busy, 60_minutes );
}

void talk_function::lesser_give_all_aid( npc &p )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    lesser_give_all_aid( p, p.world()->player() );
}

void talk_function::lesser_give_all_aid( npc &p, Character &player_character )
{
    lesser_give_aid( p, player_character ); // Provide lesser aid to the player first

    ccb::sim::WorldRuntime *const rt =
        p.world() != nullptr ? p.world() : player_character.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    for( npc &guy : rt->creatures()->all_npcs() ) {
        if( guy.is_walking_with() &&
            rl_dist( guy.pos_bub(), player_character.pos_bub() ) < pickup_range ) {
            for( const bodypart_id &bp :
                 guy.get_all_body_parts( get_body_part_flags::only_main ) ) {
                guy.heal( bp, ccb::sim::random::range( player_character.world(),  5, 15 ) );
                if( guy.has_effect( effect_bleed, bp.id() ) ) {
                    guy.remove_effect( effect_bleed, bp );
                }
            }
        }
    }
    player_character.assign_activity( wait_npc_activity_actor( 30_minutes, p.get_name() ) );
    p.add_effect( effect_currently_busy, 120_minutes );
}

void talk_function::give_aid( npc &p )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    give_aid( p, p.world()->player() );
}

void talk_function::give_aid( npc &p, Character &player_character )
{
    for( const bodypart_id &bp :
         player_character.get_all_body_parts( get_body_part_flags::only_main ) ) {
        player_character.heal( bp, 5 * ccb::sim::random::range( player_character.world(),  2, 5 ) );
        if( player_character.has_effect( effect_bite, bp.id() ) ) {
            player_character.remove_effect( effect_bite, bp );
        }
        if( player_character.has_effect( effect_bleed, bp.id() ) ) {
            player_character.remove_effect( effect_bleed, bp );
        }
        if( player_character.has_effect( effect_infected, bp.id() ) ) {
            player_character.remove_effect( effect_infected, bp );
        }
    }
    player_character.assign_activity( wait_npc_activity_actor( 30_minutes, p.get_name() ) );
    p.add_effect( effect_currently_busy, 120_minutes );
}

void talk_function::give_all_aid( npc &p )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    give_all_aid( p, p.world()->player() );
}

void talk_function::give_all_aid( npc &p, Character &player_character )
{
    give_aid( p, player_character ); // Provide aid to the player first

    ccb::sim::WorldRuntime *const rt =
        p.world() != nullptr ? p.world() : player_character.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    for( npc &guy : rt->creatures()->all_npcs() ) {
        if( guy.is_walking_with() &&
            rl_dist( guy.pos_bub(), player_character.pos_bub() ) < pickup_range ) {
            for( const bodypart_id &bp :
                 guy.get_all_body_parts( get_body_part_flags::only_main ) ) {
                guy.heal( bp, 5 * ccb::sim::random::range( player_character.world(),  2, 5 ) );
                if( guy.has_effect( effect_bite, bp.id() ) ) {
                    guy.remove_effect( effect_bite, bp );
                }
                if( guy.has_effect( effect_bleed, bp.id() ) ) {
                    guy.remove_effect( effect_bleed, bp );
                }
                if( guy.has_effect( effect_infected, bp.id() ) ) {
                    guy.remove_effect( effect_infected, bp );
                }
            }
        }
    }
    player_character.assign_activity( wait_npc_activity_actor( 60_minutes, p.get_name() ) );
    p.add_effect( effect_currently_busy, 240_minutes );
}

void talk_function::repair_bionic_limbs( npc &p )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    repair_bionic_limbs( p, p.world()->player() );
}

void talk_function::repair_bionic_limbs( npc &p, Character &player_character )
{
    signed int price = 0;

    for( const bodypart_id &bp : player_character.get_all_body_parts(
             get_body_part_flags::only_main ) ) {
        if( bp->has_flag( json_flag_BIONIC_LIMB ) || bp->has_flag( json_flag_PARTIAL_BIONIC_LIMB ) ) {
            price += ( player_character.get_part_hp_max( bp ) - player_character.get_part_hp_cur( bp ) ) * 20;
        }
    }
    if( price == 0 ) {
        ccb::sim::messages::push( player_character.world(),  m_good, _( "You don't need any repairs…" ) );
        return;
    }
    bool const ret = npc_trading::pay_npc( p, player_character, price );
    if( !ret ) {
        return;
    }

    for( const bodypart_id &bp :
         player_character.get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( bp->has_flag( json_flag_BIONIC_LIMB ) ||  bp->has_flag( json_flag_PARTIAL_BIONIC_LIMB ) ) {
            player_character.heal( bp, player_character.get_part_hp_max( bp ) -
                                   player_character.get_part_hp_cur( bp ) );
            if( player_character.has_effect( effect_bite, bp.id() ) ) {
                player_character.remove_effect( effect_bite, bp );
            }
            if( player_character.has_effect( effect_bleed, bp.id() ) ) {
                player_character.remove_effect( effect_bleed, bp );
            }
        }
    }
    player_character.assign_activity( wait_npc_activity_actor( 30_minutes, p.get_name() ) );
    p.add_effect( effect_currently_busy, 120_minutes );
}

void talk_function::buy_haircut( npc &p )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    buy_haircut( p, p.world()->player() );
}

void talk_function::buy_haircut( npc &p, Character &player_character )
{
    player_character.add_morale( morale_haircut, 5, 5, 720_minutes, 3_minutes );
    player_character.assign_activity( wait_npc_activity_actor( 20_minutes, p.get_name() ) );
    ccb::sim::messages::push( player_character.world(),  m_good,
                              _( "%s gives you a decent haircut…" ), p.get_name() );
}

void talk_function::buy_shave( npc &p )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    buy_shave( p, p.world()->player() );
}

void talk_function::buy_shave( npc &p, Character &player_character )
{
    player_character.add_morale( morale_shave, 10, 10, 360_minutes, 3_minutes );
    player_character.assign_activity( wait_npc_activity_actor( 5_minutes, p.get_name() ) );
    ccb::sim::messages::push( player_character.world(),  m_good, _( "%s gives you a decent shave…" ),
                              p.get_name() );
}

void talk_function::morale_chat_activity( npc &p )
{
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    morale_chat_activity( p, p.world()->player() );
}

void talk_function::morale_chat_activity( npc &p, Character &player_character )
{
    player_character.assign_activity( socialize_activity_actor( 10_minutes, p.getID() ) );
}

bool npc_trading::pay_npc( npc &np, Character &payer, int cost )
{
    npc_opinion &op = np.opinion_of( payer.getID() );
    if( op.owed >= cost ) {
        op.owed -= cost;
        return true;
    }
    ccb::sim::WorldRuntime *const rt = payer.world() != nullptr ? payer.world() : np.world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
    Character &active_avatar = rt->u();
    if( &payer == &active_avatar && &op != &np.op_of_u && np.op_of_u.owed >= cost ) {
        np.op_of_u.owed -= cost;
        return true;
    }
    if( cost <= 0 && np.will_exchange_items_freely() ) {
        return true;
    }
    if( &payer != &active_avatar ) {
        return false;
    }
    return npc_trading::trade( np, cost, _( "Pay:" ) );
}

bool npc_trading::pay_npc( npc &np, int cost )
{
    cata_assert( np.world() != nullptr && np.world()->primary_avatar() != nullptr );
    return pay_npc( np, np.world()->player(), cost );
}
