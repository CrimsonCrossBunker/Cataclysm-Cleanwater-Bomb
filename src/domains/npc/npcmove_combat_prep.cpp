#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

static const bionic_id bio_ads( "bio_ads" );
static const bionic_id bio_blade( "bio_blade" );
static const bionic_id bio_chain_lightning( "bio_chain_lightning" );
static const bionic_id bio_claws( "bio_claws" );
static const bionic_id bio_faraday( "bio_faraday" );
static const bionic_id bio_heat_absorb( "bio_heat_absorb" );
static const bionic_id bio_heatsink( "bio_heatsink" );
static const bionic_id bio_hydraulics( "bio_hydraulics" );
static const bionic_id bio_laser( "bio_laser" );
static const bionic_id bio_ods( "bio_ods" );
static const bionic_id bio_shock( "bio_shock" );

const std::vector<bionic_id> defense_cbms = { {
        bio_ads,
        bio_faraday,
        bio_heat_absorb,
        bio_heatsink,
        bio_ods,
        bio_shock
    }
};
// lightning, laser, blade, claws in order of use priority
const std::vector<bionic_id> weapon_cbms = { {
        bio_chain_lightning,
        bio_laser,
        bio_blade,
        bio_claws
    }
};

// TODO(multimag): NPC reload desirability still consults legacy scalar
// helpers and may misclassify multimag weapons.
static bool wants_to_reload( const npc &guy, const item &candidate )
{
    if( !ccb::domains::items::is_reloadable( candidate ) ) {
        if( !candidate.is_magazine() || !candidate.is_gun() ) {
            add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s considered reloading %s, but decided it was silly.",
                           guy.identity().name, candidate.tname() );
        } else {
            add_msg_debug( debugmode::DF_NPC_ITEMAI,
                           "%s considered reloading %s, but feels it is inappropriate.", guy.identity().name,
                           candidate.tname() );
        }

        return false;
    }

    if( !ccb::domains::character::can_reload( guy,  candidate ) ) {
        add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s doesn't think they can reload %s.",
                       guy.identity().name,
                       candidate.tname() );
        return false;
    }

    const int required = ccb::domains::items::ammo_required( candidate );
    // TODO: Add bandolier check here, once they can be reloaded
    if( required < 1 && !candidate.is_magazine() ) {
        add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s couldn't find requirements to reload %s.",
                       guy.identity().name,
                       candidate.tname() );
        return false;
    }
    add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s might try reloading %s.", guy.identity().name,
                   candidate.tname() );
    return true;
}

static bool wants_to_reload_with( const item &weap, const item &ammo )
{
    return !ammo.is_magazine() || ammo.ammo_remaining( ) > weap.ammo_remaining( );
}

item_location npc::find_reloadable()
{
    auto cached_value = mind_.cached_info.find( "reloadables" );
    if( cached_value != mind_.cached_info.end() ) {
        return item_location();
    }
    // Check wielded gun, non-wielded guns, mags and tools
    // TODO: Build a proper gun->mag->ammo DAG (Directed Acyclic Graph)
    // to avoid checking same properties over and over
    // TODO: Make this understand bandoliers, pouches etc.
    // TODO: Cache items checked for reloading to avoid re-checking same items every turn
    // TODO: Make it understand smaller and bigger magazines
    item_location reloadable;
    visit_items( [this, &reloadable]( item * node, item * ) {
        if( !craft_reservation::usable_by_automation( world(), *node ) ||
            !wants_to_reload( *this, *node ) ) {
            return VisitResponse::NEXT;
        }

        item_location node_loc = form_loc_recursive( *this, *node );

        const item_location it_loc = select_ammo( node_loc ).ammo;
        if( it_loc && wants_to_reload_with( *node, *it_loc ) ) {
            reloadable = node_loc;
            add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s has decided to reload %s!", identity_.name,
                           node->tname() );
            return VisitResponse::ABORT;
        }

        return VisitResponse::NEXT;
    } );

    if( reloadable ) {
        return reloadable;
    }

    mind_.cached_info.emplace( "reloadables", 0.0 );
    return item_location();
}

bool npc::can_reload_current()
{
    const item_location weapon = get_wielded_item();
    if( !weapon || !weapon->is_gun() || !wants_to_reload( *this, *weapon ) ) {
        return false;
    }

    return static_cast<bool>( find_usable_ammo( weapon ) );
}

item_location npc::find_usable_ammo( const item_location &weap )
{
    if( !ccb::domains::character::can_reload( *this,  *weap ) ) {
        return item_location();
    }

    item_location loc = select_ammo( weap ).ammo;
    if( !loc || !wants_to_reload_with( *weap, *loc ) ) {
        return item_location();
    }

    return loc;
}

item_location npc::find_usable_ammo( const item_location &weap ) const
{
    return const_cast<npc *>( this )->find_usable_ammo( weap );
}

item::reload_option npc::select_ammo( const item_location &base, bool, bool empty )
{
    if( !base ) {
        return item::reload_option();
    }

    std::vector<item::reload_option> ammo_list;
    list_ammo( base, ammo_list, empty );
    // Ammunition can be a bound provider on its own, and chambering it just consumes
    // the round, not a subtree. The avatar has its own override, so no manual reload
    // is touched here.
    ammo_list.erase( std::remove_if( ammo_list.begin(), ammo_list.end(),
    [this]( const item::reload_option & opt ) {
        return !opt || !craft_reservation::usable_by_automation( world(), *opt.ammo ) ||
               ( is_player_ally() && !opt.ammo->is_owned_by( *this, true ) ) ||
               ( opt.ammo->is_magazine() &&
                 opt.ammo->ammo_remaining() <= opt.target->ammo_remaining() );
    } ), ammo_list.end() );
    if( !is_safe() ) {
        for( item::reload_option &opt : ammo_list ) {
            if( opt.ammo->is_ammo() && opt.target->ammo_remaining() == 0 &&
                ( opt.target->is_magazine() || opt.target->has_flag( flag_RELOAD_ONE ) ) ) {
                opt.qty( std::min( opt.qty(), std::max( 1, ccb::domains::items::ammo_required( *( base ) ) ) ) );
            }
        }
    }

    if( ammo_list.empty() ) {
        return item::reload_option();
    }

    // Prefer ready magazines, then cheaper reloads and more ammunition.
    std::stable_sort( ammo_list.begin(), ammo_list.end(), []( const item::reload_option & lhs,
    const item::reload_option & rhs ) {
        if( lhs.ammo->ammo_remaining( ) == 0 || rhs.ammo->ammo_remaining( ) == 0 ) {
            return ( lhs.ammo->ammo_remaining( ) != 0 ) > ( rhs.ammo->ammo_remaining( ) != 0 );
        }

        // Prefer a ready magazine over filling the inserted one from loose rounds.
        const bool lhs_ready = lhs.target->is_gun() && lhs.ammo->is_magazine();
        const bool rhs_ready = rhs.target->is_gun() && rhs.ammo->is_magazine();
        if( lhs_ready != rhs_ready ) {
            return lhs_ready;
        }
        if( lhs.moves() != rhs.moves() ) {
            return lhs.moves() < rhs.moves();
        }

        return lhs.ammo->ammo_remaining( ) > rhs.ammo->ammo_remaining( );
    } );

    if( ammo_list[0].ammo.get_item()->ammo_remaining( ) > 0 ) {
        return ammo_list[0];
    } else {
        return item::reload_option();
    }
}

void npc::activate_combat_cbms()
{
    for( const bionic_id &cbm_id : defense_cbms ) {
        activate_bionic_by_id( cbm_id );
    }
    if( can_use_offensive_cbm() ) {
        for( const bionic_id &cbm_id : weapon_cbms ) {
            check_or_use_weapon_cbm( cbm_id );
        }
    }
}

void npc::deactivate_combat_cbms()
{
    for( const bionic_id &cbm_id : defense_cbms ) {
        deactivate_bionic_by_id( cbm_id );
    }
    deactivate_bionic_by_id( bio_hydraulics );
    for( const bionic_id &cbm_id : weapon_cbms ) {
        deactivate_bionic_by_id( cbm_id );
    }
    deactivate_or_discharge_bionic_weapon();
    body_state_.weapon_bionic_uid = 0;
}

bool npc::activate_bionic_by_id( const bionic_id &cbm_id, bool eff_only )
{
    for( bionic &i : *body_state_.my_bionics ) {
        if( i.id == cbm_id ) {
            if( !i.powered ) {
                return activate_bionic( i, eff_only );
            } else {
                return false;
            }
        }
    }
    return false;
}

bool npc::use_bionic_by_id( const bionic_id &cbm_id, bool eff_only )
{
    for( bionic &i : *body_state_.my_bionics ) {
        if( i.id == cbm_id ) {
            if( !i.powered ) {
                return activate_bionic( i, eff_only );
            } else {
                return true;
            }
        }
    }
    return false;
}

bool npc::deactivate_bionic_by_id( const bionic_id &cbm_id, bool eff_only )
{
    for( bionic &i : *body_state_.my_bionics ) {
        if( i.id == cbm_id ) {
            if( i.powered ) {
                return deactivate_bionic( i, eff_only );
            } else {
                return false;
            }
        }
    }
    return false;
}

bool npc::wants_to_recharge_cbm()
{
    const units::energy curr_power =  get_power_level();
    const bool automatic = rules.cbm_recharge == cbm_recharge_rule::CBM_RECHARGE_AUTO;
    const bool preparing = !is_safe() || is_travelling() ||
                           ( assigned_camp && rl_dist( pos_abs_omt(), *assigned_camp ) > 6 );
    const float allowed_ratio = automatic ? ( preparing ? 0.9f : 0.6f ) :
                                static_cast<int>( rules.cbm_recharge ) / 100.0f;
    const units::energy max_pow_allowed = get_max_power_level() * allowed_ratio;

    if( curr_power < max_pow_allowed ) {
        for( const bionic_id &bid : ccb::domains::character::get_fueled_bionics( *this ) ) {
            if( !ccb::domains::character::has_active_bionic( *this,  bid ) ) {
                return true;
            }
        }
        return ccb::domains::character::get_fueled_bionics(
                   *this ).empty(); //NPC might have power CBM that doesn't use the json fuel_opts entry
    }
    return false;
}

bool npc::can_use_offensive_cbm() const
{
    return available_offensive_cbm_power() > 0_mJ;
}

units::energy npc::available_offensive_cbm_power() const
{
    if( rules.cbm_reserve != cbm_reserve_rule::CBM_RESERVE_AUTO ) {
        const float allowed_ratio = static_cast<int>( rules.cbm_reserve ) / 100.0f;
        return get_power_level() - get_max_power_level() * allowed_ratio;
    }
    // Preserve enough energy to activate defenses and sustain a short emergency withdrawal.
    units::energy reserve = get_max_power_level() * 0.15;
    for( const bionic_id &id : defense_cbms ) {
        if( !has_bionic( id ) ) {
            continue;
        }
        reserve += id->power_activate + id->power_over_time *
                   ( 1 + to_turns<int>( 10_seconds ) / std::max( 1, to_turns<int>( id->charge_time ) ) );
    }
    const units::energy reserve_limit = get_max_power_level() * 0.8;
    return get_power_level() - std::min( reserve, reserve_limit );
}

bool npc::recharge_cbm()
{
    // non-allied NPCs don't consume resources to recharge
    if( !is_player_ally() ) {
        ccb::domains::character::mod_power_level( *this,  get_max_power_level() );
        return true;
    }

    for( bionic_id &bid : ccb::domains::character::get_fueled_bionics( *this ) ) {
        if( ccb::domains::character::has_active_bionic( *this,  bid ) ) {
            continue;
        }

        if( !ccb::domains::character::get_bionic_fuels( *this,  bid ).empty() ) {
            use_bionic_by_id( bid );
            return true;
        }
    }

    return false;
}

void outfit::activate_combat_items( npc &guy )
{
    for( item &candidate : worn ) {
        if( candidate.has_flag( flag_COMBAT_TOGGLEABLE ) &&
            ccb::domains::items::is_transformable( candidate ) &&
            !candidate.active ) {

            const iuse_actor *transform = candidate.type->get_use( "transform" )->get_actor_ptr();

            // Due to how UPS works, there can be no charges_needed for UPS items.
            // Energy consumption is thus not checked at activation.
            // To prevent "flickering", this is a hard check for UPS charges > 0.
            if( transform != nullptr && transform->transformation_uses_ups() &&
                ccb::domains::character::available_ups( guy ) == 0_kJ ) {
                continue;
            }
            if( transform != nullptr ) {
                const ccb::sim::WorldRuntime *const rt = guy.world();
                cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
                map &here = rt->current_map();
                if( transform->can_use( guy, candidate, &here, tripoint_bub_ms::zero ).success() ) {
                    transform->use( &guy, candidate, &here, tripoint_bub_ms::zero );
                    guy.add_msg_if_npc( _( "<npcname> activates their %s." ), candidate.display_name() );
                }
            }
        }
    }
}

void npc::activate_combat_items()
{
    inventory_.worn.activate_combat_items( *this );
}

void outfit::deactivate_combat_items( npc &guy )
{
    for( item &candidate : worn ) {
        if( candidate.has_flag( flag_COMBAT_TOGGLEABLE ) &&
            ccb::domains::items::is_transformable( candidate ) &&
            candidate.active ) {
            const iuse_actor *transform = candidate.type->get_use( "transform" )->get_actor_ptr();
            if( transform != nullptr ) {
                const ccb::sim::WorldRuntime *const rt = guy.world();
                cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
                map &here = rt->current_map();
                if( transform->can_use( guy, candidate, &here, tripoint_bub_ms::zero ).success() ) {
                    transform->use( &guy, candidate, &here, tripoint_bub_ms::zero );
                    guy.add_msg_if_npc( _( "<npcname> deactivates their %s." ), candidate.display_name() );
                }
            }
        }
    }
}

void npc::deactivate_combat_items()
{
    inventory_.worn.deactivate_combat_items( *this );
}

void npc::prepare_for_combat()
{
    activate_combat_cbms();
    activate_combat_items();
}

void npc::cleanup_on_no_danger()
{
    deactivate_combat_cbms();
    deactivate_combat_items();
}

double npc::confidence_mult() const
{
    if( !is_player_ally() ) {
        return 1.0f;
    }

    switch( rules.aim ) {
        case aim_rule::WHEN_CONVENIENT:
            return emergency() ? 1.5f : 1.0f;
        case aim_rule::SPRAY:
            return 2.0f;
        case aim_rule::PRECISE:
            return emergency() ? 1.0f : 0.75f;
        case aim_rule::STRICTLY_PRECISE:
            return 0.5f;
    }

    return 1.0f;
}

int npc::confident_shoot_range( const item &it, int recoil ) const
{
    int res = 0;
    if( !it.is_gun() ) {
        return res;
    }

    for( const auto &m : ccb::domains::items::gun_all_modes( it ) ) {
        res = std::max( res, confident_gun_mode_range( m.second, recoil ) );
    }
    return res;
}

static item_location resolve_held_gun_mode_location( npc &owner, item &mode_target )
{
    if( owner.has_item( mode_target ) ) {
        return form_loc_recursive( owner, mode_target );
    }
    item *host_gun = nullptr;
    owner.visit_items( [&mode_target, &host_gun]( item * node, item * ) {
        if( !node->is_gun() ) {
            return VisitResponse::NEXT;
        }
        for( const item *mod : ccb::domains::items::gunmods( *node ) ) {
            if( mod == &mode_target ) {
                host_gun = node;
                return VisitResponse::ABORT;
            }
        }
        return VisitResponse::NEXT;
    } );
    if( host_gun == nullptr ) {
        return item_location();
    }
    return item_location( form_loc_recursive( owner, *host_gun ), &mode_target );
}

int npc::confident_gun_mode_range( const gun_mode &gun, int at_recoil ) const
{
    if( !gun || gun.melee() ) {
        return 0;
    }

    // An unloaded gun can still engage after using ammunition actually available to this NPC.
    std::optional<item> prepared;
    const item *weapon = gun.target;
    if( !ccb::domains::items::ammo_sufficient( *( weapon ),  this ) ) {
        const item_location mode_loc = resolve_held_gun_mode_location(
                                           const_cast<npc &>( *this ), *gun.target );
        const item_location ammo = mode_loc ? find_usable_ammo( mode_loc ) : item_location();
        if( !ammo ) {
            return 0;
        }
        prepared.emplace( *weapon );
        prepared->ammo_set( ammo->ammo_current(), 1 );
        weapon = &*prepared;
    }
    // Same calculation as in @ref item::info
    // TODO: Extract into common method
    double max_dispersion = ccb::domains::character::get_weapon_dispersion( *this,
                            *weapon ).max() + at_recoil;
    double even_chance_range = range_with_even_chance_of_good_hit( max_dispersion );
    double confident_range = even_chance_range * confidence_mult();
    add_msg_debug( debugmode::DF_NPC, "%s: Even Chance Dist / Max Dispersion: %.1f / %.1f",
                   gun.tname(), even_chance_range, max_dispersion );
    return std::clamp( static_cast<int>( confident_range ), 1,
                       std::max( 1, ccb::domains::items::gun_range( *( weapon ),  this ) ) );
}

int npc::confident_throw_range( const item &thrown, Creature *target ) const
{
    double average_dispersion = ccb::domains::character::throwing_dispersion( *this,  thrown,
                                target ) / 2.0;
    double even_chance_range = ( target == nullptr ? 0.5 : target->ranged_target_size() ) /
                               average_dispersion;
    double confident_range = even_chance_range * confidence_mult();
    add_msg_debug( debugmode::DF_NPC, "confident_throw_range == %d",
                   static_cast<int>( confident_range ) );
    return static_cast<int>( confident_range );
}

// Index defaults to -1, i.e., wielded weapon
bool npc::wont_hit_friend( const tripoint_bub_ms &tar, const item &it, bool throwing ) const
{
    if( !throwing && it.is_gun() && it.empty() ) {
        return true;    // Prevent calling nullptr ammo_data
    }

    if( throwing && rl_dist( pos_bub(), tar ) == 1 ) {
        return true;    // If we're *really* sure that our aim is dead-on
    }

    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    std::vector<tripoint_bub_ms> trajectory = ccb::domains::maps::find_clear_path( here,  pos_bub(),
            tar );

    units::angle target_angle = coord_to_angle( pos_bub(), tar );
    double dispersion = throwing ? ccb::domains::character::throwing_dispersion( *this,  it,
                        nullptr ) : ccb::domains::character::total_gun_dispersion( *this,  it,
                                ccb::domains::character::recoil_total( *this ),
                                ccb::domains::items::ammo_data( it )->ammo->shot_spread ).max();
    units::angle safe_angle = units::from_arcmin( dispersion );

    for( const auto &fr : ai_cache.friends ) {
        const shared_ptr_fast<Creature> ally_p = fr.lock();
        if( !ally_p || !sees( here, *ally_p ) ) {
            continue;
        }
        const Creature &ally = *ally_p;

        // TODO: When lines are straight again, optimize for small distances
        for( tripoint_bub_ms &p : trajectory ) {
            if( ally.pos_bub() == p ) {
                return false;
            }
        }

        // TODO: Extract common functions with turret target selection
        units::angle safe_angle_ally = safe_angle;
        units::angle ally_angle = coord_to_angle( pos_bub(), ally.pos_bub() );
        units::angle angle_diff = units::abs( ally_angle - target_angle );
        angle_diff = std::min( 360_degrees - angle_diff, angle_diff );
        if( angle_diff < safe_angle_ally ) {
            // TODO: Disable NPC whining is it's other NPC who prevents aiming
            add_msg_debug( debugmode::DF_NPC_COMBATAI, "%s was in %s line of fire", ally.get_name(),
                           get_name() );
            return false;
        }
    }

    return true;
}

bool npc::enough_time_to_reload( const item &gun ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();

    const std::optional<ammotype> at = ccb::domains::items::ammotype_of( gun.ammo_default() );
    int rltime = ccb::domains::character::item_reload_cost( *this,  gun, item( gun.ammo_default() ),
                 at ? ccb::domains::items::ammo_capacity( gun, *at, false, rt ) : 0 );
    const float turns_til_reloaded = static_cast<float>( rltime ) / get_speed();

    const Creature *target = current_target();
    if( target == nullptr ) {
        add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s can't see anyone around: great time to reload.",
                       identity_.name );
        return true;
    }

    const int distance = rl_dist( pos_bub(), target->pos_bub() );
    const float target_speed = target->speed_rating();
    const float turns_til_reached = distance / target_speed;
    if( const Character *foe = target->as_character() ) {
        const item_location weapon = foe->get_wielded_item();
        // TODO: Allow reloading if the player has a low accuracy gun
        if( sees( here, *foe ) && weapon && weapon->is_gun() && rltime > 200 &&
            ccb::domains::items::gun_range( *( weapon ),
                                            true ) > distance + turns_til_reloaded / target_speed ) {
            // Don't take longer than 2 turns if player has a gun
            add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s is shy about reloading with &s standing right there.",
                           identity_.name, foe->identity().name );
            return false;
        }
    }

    // TODO: Handle monsters with ranged attacks and players with CBMs
    add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s turns to reload: %i./nTurns til reached: %i.",
                   identity_.name,
                   static_cast<int>( turns_til_reloaded ), static_cast<int>( turns_til_reached ) );
    return turns_til_reloaded < turns_til_reached;
}

void npc::aim( const Target_attributes &target_attributes )
{
    const item_location weapon = get_wielded_item();
    const aim_mods_cache aim_cache = ccb::domains::character::gen_aim_mods_cache( *this,  *weapon );
    int hold_moves = moves;
    double hold_recoil = body_state_.recoil;
    while( body_state_.recoil > 0 && moves > 0 ) {
        const double aim_amount = ccb::domains::character::aim_per_move( *this,  *weapon,
                                  body_state_.recoil, target_attributes, aim_cache );
        if( aim_amount <= MIN_RECOIL_IMPROVEMENT ) {
            break;
        }
        moves--;
        body_state_.recoil = std::max( 0.0, body_state_.recoil - aim_amount );
    }
    add_msg_debug( debugmode::debug_filter::DF_NPC_COMBATAI,
                   "%s reduced recoil from %f to %f in %d moves",
                   this->get_name(), hold_recoil, body_state_.recoil, hold_moves );
}

void npc::do_reload( const item_location &it )
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->player_view() != nullptr );
    const map &here = rt->current_map();

    if( !it ) {
        debugmsg( "do_reload failed: %s tried to reload a none", identity_.name );
        move_pause();
        return;
    }

    item::reload_option reload_opt = select_ammo( it );

    if( !reload_opt ) {
        debugmsg( "do_reload failed: no usable ammo for %s", it->tname() );
        move_pause();
        return;
    }

    // Note: we may be reloading the magazine inside, not the gun itself
    // Maybe TODO: allow reload functions to understand such reloads instead of const casts
    item &target = const_cast<item &>( *reload_opt.target );
    item_location &usable_ammo = reload_opt.ammo;

    int qty = reload_opt.qty();
    const int reload_time = std::max( 1, reload_opt.moves() );
    // TODO: Consider printing this info to player too
    const std::string ammo_name = usable_ammo->tname();
    autonomous_announce( "reload", _( "I'm reloading." ), !is_safe() );
    if( !ccb::domains::items::reload( target,  *this, std::move( usable_ammo ), qty,
                                      reload_opt.pocket_index ) ) {
        debugmsg( "do_reload failed: item %s could not be reloaded with %ld charge(s) of %s",
                  it->tname(), qty, ammo_name );
        move_pause();
        return;
    }

    mod_moves( -reload_time );
    body_state_.recoil = MAX_RECOIL;

    viewer &player_view = *rt->player_view();
    if( player_view.sees( here, *this ) ) {
        ccb::sim::messages::push( here.world(),  _( "%1$s reloads their %2$s." ), get_name(), it->tname() );
        sfx::play_variant_sound( rt, "reload", it->typeId().str(), sfx::get_heard_volume( rt, pos_bub() ),
                                 sfx::get_heard_angle( rt, pos_bub() ) );
    }

    invalidate_range_cache();
    mind_.cached_info.erase( "weapon_value" );
    mind_.cached_info.erase( "reloadables" );
    // Otherwise the NPC may not equip the weapon until they see danger
    has_new_items = true;
    if( is_player_ally() ) {
        refresh_autonomous_inventory( true );
    }
}
