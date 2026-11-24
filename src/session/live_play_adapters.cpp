#include "session/live_play_adapters.h"
#include "session/live_dialogue_session.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "character.h"
#include "character_id.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "creature.h"
#include "creature_tracker.h"
#include "game.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "lua_platform_runtime.h"
#include "map.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "monster.h"
#include "npc.h"
#include "overmapbuffer.h"
#include "pickup.h"
#include "projectile.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "ret_val.h"
#include "type_id.h"
#include "walking.h"

namespace ccb::session
{
namespace
{

using protocol::actor_handle;
using protocol::entity_handle;
using protocol::entity_kind;
using protocol::world_coord;
using sim::body::body_part_state;
using sim::body::body_part_tag;
using sim::body::damage_application_result;
using sim::combat::attack_resolution_info;

world_coord to_wc( const tripoint_abs_ms &p ) noexcept
{
    return { p.x(), p.y(), p.z() };
}
bool fail( std::string &err, const std::string &msg )
{
    err = msg;
    return false;
}
Character *fail_ptr( std::string &err, const char *msg )
{
    err = msg;
    return nullptr;
}

Character *resolve_actor( actor_handle actor, std::string &err )
{
    if( !g || !actor.is_valid() || actor.value > std::numeric_limits<int>::max() ) {
        return fail_ptr( err, g ? "Invalid actor handle" : "Game instance unavailable" );
    }
    const character_id cid( static_cast<int>( actor.value ) );
    if( !cid.is_valid() ) {
        return fail_ptr( err, "Invalid character id" );
    }
    avatar &you = get_avatar();
    if( you.getID() == cid ) {
        return you.is_dead_state() ? fail_ptr( err, "Actor is dead" ) : &you;
    }
    const shared_ptr_fast<npc> guy = overmap_buffer.find_npc( cid );
    return ( guy && !guy->is_dead_state() ) ? guy.get() : fail_ptr( err, "Actor not found" );
}

std::optional<world_coord> get_actor_pos( actor_handle actor )
{
    std::string ignored;
    const Character *who = resolve_actor( actor, ignored );
    return who ? std::optional<world_coord>( to_wc( who->pos_abs() ) ) : std::nullopt;
}

bool resolve_target( actor_handle actor, const world_coord &target, Character *&who,
                     tripoint_bub_ms &bub, std::string &err, bool require_adjacent = false )
{
    who = resolve_actor( actor, err );
    if( !who ) {
        return false;
    }
    map &here = get_map();
    bub = here.get_bub( tripoint_abs_ms( target.x, target.y, target.z ) );
    if( !here.inbounds( bub ) ) {
        return fail( err, "Target tile is out of bounds" );
    }
    return !require_adjacent || rl_dist( who->pos_bub( here ), bub ) <= 1 ||
           fail( err, "Target tile is out of reach" );
}

item_location find_carried( Character &who, const std::string &item_id )
{
    if( item_location w = who.get_wielded_item(); w && w->typeId().str() == item_id ) {
        return w;
    }
    for( const item_location &loc : who.all_items_loc() ) {
        if( loc && loc->typeId().str() == item_id ) {
            return loc;
        }
    }
    return item_location::nowhere;
}

item_location resolve_carried( actor_handle actor, const std::string &item_id, Character *&who,
                               std::string &err )
{
    who = resolve_actor( actor, err );
    item_location loc = who ? find_carried( *who, item_id ) : item_location::nowhere;
    if( who && !loc ) {
        err = "Item not found in inventory: " + item_id;
    }
    return loc;
}

item extract_item_or_charges( Character &who, item_location &loc, int max_count, int &taken )
{
    if( loc->count_by_charges() && loc->charges > max_count ) {
        item partial( *loc );
        partial.charges = max_count;
        loc->charges -= max_count;
        loc.on_contents_changed();
        taken = max_count;
        return partial;
    }
    taken = loc->count_by_charges() ? std::max( 1, loc->charges ) : 1;
    return who.i_rem( loc.get_item() );
}
body_part_tag map_bp_tag( const body_part_type &bpt ) noexcept
{
    const bp_type t = bpt.primary_limb_type();
    if( t == bp_type::leg || t == bp_type::foot || t == bp_type::wing ) {
        return body_part_tag::locomotion;
    }
    if( t == bp_type::arm || t == bp_type::hand || t == bp_type::tail ) {
        return body_part_tag::manipulator;
    }
    if( t == bp_type::sensor ) {
        return body_part_tag::sensor;
    }
    return ( t == bp_type::head || t == bp_type::torso || bpt.is_vital )
           ? body_part_tag::vital : body_part_tag::organ;
}

int total_hp( const Creature &target )
{
    if( const Character *ch = target.as_character() ) {
        int total = 0;
        for( const bodypart_id &bp : ch->get_all_body_parts() ) {
            total += std::max( 0, ch->get_part_hp_cur( bp ) );
        }
        return total;
    }
    return std::max( 0, target.get_hp() );
}
Creature *resolve_entity( const entity_handle &h, shared_ptr_fast<monster> &keep_mon )
{
    if( h.kind == entity_kind::character && h.id > 0 &&
        h.id <= static_cast<std::uint64_t>( std::numeric_limits<int>::max() ) ) {
        std::string ignored;
        return resolve_actor( actor_handle{ static_cast<std::int64_t>( h.id ) }, ignored );
    }
    if( h.kind == entity_kind::monster && h.id > 0 &&
        h.id <= static_cast<std::uint64_t>( std::numeric_limits<int64_t>::max() ) ) {
        keep_mon = get_creature_tracker().find_by_uid( static_cast<int64_t>( h.id ) );
        return keep_mon.get();
    }
    return nullptr;
}
struct pre_resolved_damage {
    entity_handle target;
    int damage = 0;
    bool killed = false;
    std::string hit_part;
};

class live_body_adapter final : public sim::body::creature_body_iface
{
    public:
        void record_native_damage( pre_resolved_damage hit ) {
            pending_ = std::move( hit );
        }
        std::vector<sim::body::body_part_state> read_parts( entity_handle target ) const override {
            std::vector<sim::body::body_part_state> out;
            shared_ptr_fast<monster> keep_mon;
            Creature *c = resolve_entity( target, keep_mon );
            if( const Character *ch = c ? c->as_character() : nullptr ) {
                for( const bodypart_id &bp : ch->get_all_body_parts() ) {
                    const body_part_type &bpt = bp.obj();
                    out.push_back( { bp.id().str(), map_bp_tag( bpt ), ch->get_part_hp_cur( bp ),
                                     ch->get_part_hp_max( bp ), std::max( 0.1f, bpt.hit_size ) } );
                }
            } else if( const monster *mon = c ? c->as_monster() : nullptr ) {
                out.push_back( { "torso", sim::body::body_part_tag::vital, mon->get_hp(), mon->get_hp_max(), 1.0f } );
            }
            return out;
        }
        damage_application_result apply_damage( entity_handle target, const std::string &part_id,
                                                int raw_damage ) override {
            if( pending_ && pending_->target == target ) {
                const pre_resolved_damage rec = *pending_;
                pending_.reset();
                return { true, rec.killed, rec.damage, rec.hit_part.empty() ? part_id : rec.hit_part };
            }
            damage_application_result res;
            shared_ptr_fast<monster> keep_mon;
            Creature *c = resolve_entity( target, keep_mon );
            if( !c || raw_damage <= 0 ) {
                res.target_found = ( c != nullptr );
                return res;
            }
            res.target_found = true;
            const bodypart_str_id cand( part_id );
            bodypart_id bp = ( !part_id.empty() && cand.is_valid() && c->has_part( cand.id() ) )
                             ? cand.id() : body_part_torso.id();
            const int hp_before = total_hp( *c );
            c->apply_damage( nullptr, bp, raw_damage );
            c->check_dead_state( &get_map() );
            res.total_damage_applied = std::max( 0, hp_before - total_hp( *c ) );
            res.target_killed = c->is_dead_state();
            res.hit_part_id = bp.id().str();
            return res;
        }

    private:
        std::optional<pre_resolved_damage> pending_;
};

void record_hit( Creature &victim, int dealt, sim::combat::attack_resolution_info &info,
                 live_body_adapter &body )
{
    if( monster *mon = victim.as_monster() ) {
        mon->ensure_uid();
        info.defender = { entity_kind::monster, static_cast<std::uint64_t>( mon->uid().get_value() ), 0 };
    } else if( const Character *ch = victim.as_character(); ch && ch->getID().is_valid() ) {
        info.defender = { entity_kind::character, static_cast<std::uint64_t>( ch->getID().get_value() ), 0 };
    }
    info.defender_pos = to_wc( victim.pos_abs() );
    const bool killed = victim.is_dead_state();
    if( dealt > 0 || killed ) {
        info.hit = true;
        info.raw_damage = std::max( 1, dealt );
        info.preferred_part = "torso";
        body.record_native_damage( { info.defender, info.raw_damage, killed, info.preferred_part } );
    }
}

class live_map_adapter final : public sim::map_ops::map_world_iface
{
    public:
        std::optional<world_coord> actor_pos( actor_handle actor ) const override {
            return get_actor_pos( actor );
        }

        bool move_actor_rel( actor_handle actor, int dx, int dy, int dz, world_coord &out_pos,
                             std::string &err ) override {
            Character *who = resolve_actor( actor, err );
            if( !who || ( !dx && !dy && !dz ) || std::abs( dx ) > 1 || std::abs( dy ) > 1 ||
                std::abs( dz ) > 1 ) {
                return who ? fail( err, "Relative movement delta must be non-zero within [-1, 1]" ) : false;
            }
            map &here = get_map();
            const tripoint_bub_ms dest = who->pos_bub( here ) + tripoint( dx, dy, dz );
            walk_move_choices choices{ true, false, true, false, here.get_abs( dest ), {} };
            if( !here.inbounds( dest ) || !g->walk_move( *who, dest, dz != 0, false, &choices ) ) {
                return fail( err, "Movement blocked or out of bounds" );
            }
            out_pos = to_wc( who->pos_abs() );
            return true;
        }
        bool interact_tile( actor_handle actor, const world_coord &target, std::string &out_desc,
                            std::string &err ) override {
            Character *who = nullptr;
            tripoint_bub_ms bub;
            map &here = get_map();
            if( !resolve_target( actor, target, who, bub, err, true ) ) {
                return false;
            }
            const bool inside = !here.is_outside( who->pos_bub( here ) );
            if( here.open_door( *who, bub, inside, true ) && here.open_door( *who, bub, inside, false ) ) {
                out_desc = "opened door";
            } else if( here.close_door( bub, inside, true ) && here.close_door( bub, inside, false ) ) {
                out_desc = "closed door";
            } else {
                out_desc = here.has_furn( bub ) ? here.furn( bub ).obj().name() : here.ter( bub ).obj().name();
            }
            return true;
        }
};

class live_item_adapter final : public sim::items::item_world_iface
{
    public:
        std::optional<world_coord> actor_pos( actor_handle actor ) const override {
            return get_actor_pos( actor );
        }

        bool pickup_item( actor_handle actor, const world_coord &source, const std::string &item_id,
                          int count, std::string &err ) override {
            Character *who = nullptr;
            tripoint_bub_ms bub;
            map &here = get_map();
            if( !resolve_target( actor, source, who, bub, err, true ) ) {
                return false;
            }
            const int saved = who->get_moves();
            if( saved < 0 ) {
                who->set_moves( 0 );
            }
            int picked = 0;
            bool stash_ok = true;
            bool ok = true;
            for( int rem = std::max( 1, count ); rem > 0; ) {
                item_location loc;
                for( item &it : here.i_at( bub ) ) {
                    if( it.typeId().str() == item_id ) {
                        loc = item_location( map_cursor( here.get_abs( bub ) ), &it );
                        break;
                    }
                }
                if( !loc ) {
                    break;
                }
                const bool charged = loc->count_by_charges();
                const int taken = charged ? std::min( rem, std::max( 1, loc->charges ) ) : 1;
                std::vector<item_location> targets{ loc };
                std::vector<int> quantities{ charged ? rem : 0 };
                Pickup::pick_info info;
                ok = Pickup::do_pickup( *who, targets, quantities, false, stash_ok, info,
                                        Pickup::interaction::unattended );
                if( !ok || !stash_ok ) {
                    break;
                }
                picked += taken;
                rem -= taken;
            }
            if( saved < 0 ) {
                who->set_moves( saved + who->get_moves() );
            }
            return picked > 0 || fail( err, ( !ok || !stash_ok ? "Unable to pick up item: "
                                              : "Item not found on tile: " ) + item_id );
        }

        bool drop_item( actor_handle actor, const std::string &item_id, int count,
                        std::string &err ) override {
            Character *who = resolve_actor( actor, err );
            map &here = get_map();
            if( !who || !here.can_put_items( who->pos_bub( here ) ) ) {
                return who ? fail( err, "Cannot place items on current tile" ) : false;
            }
            int dropped = 0;
            for( int rem = count; rem > 0; ) {
                item_location loc = find_carried( *who, item_id );
                if( loc && !who->can_drop( *loc ).success() ) {
                    return fail( err, "Cannot drop item: " + item_id );
                }
                int taken = 0;
                item removed = loc ? extract_item_or_charges( *who, loc, rem, taken ) : item();
                if( removed.is_null() ) {
                    break;
                }
                here.add_item_or_charges( who->pos_bub( here ), std::move( removed ) );
                dropped += taken;
                rem -= taken;
            }
            if( dropped == 0 ) {
                return fail( err, "Item not found in inventory: " + item_id );
            }
            who->invalidate_inventory_validity_cache();
            who->invalidate_weight_carried_cache();
            return true;
        }

        bool wear_item( actor_handle actor, const std::string &item_id, bool wear,
                        std::string &err ) override {
            Character *who = nullptr;
            item_location loc = resolve_carried( actor, item_id, who, err );
            if( !loc ) {
                return false;
            }
            const bool ok = wear ? ( !who->is_worn( *loc ) && who->wear( loc, false, true, 0 ).has_value() )
                            : ( who->is_worn( *loc ) && who->can_takeoff( *loc ).success() && who->takeoff( loc ) );
            return ok || fail( err, ( wear ? "Cannot wear item: " : "Cannot take off item: " ) + item_id );
        }

        bool wield_item( actor_handle actor, const std::string &item_id, std::string &err ) override {
            Character *who = nullptr;
            item_location loc = resolve_carried( actor, item_id, who, err );
            if( !loc || who->is_wielding( *loc ) ) {
                return static_cast<bool>( loc );
            }
            if( !who->can_wield( *loc ).success() ) {
                return fail( err, "Cannot wield item: " + item_id );
            }
            if( item_location cur = who->get_wielded_item(); cur && who->has_wield_conflicts( *loc ) ) {
                if( !who->can_unwield( *cur ).success() ) {
                    return fail( err, "Cannot unwield current weapon" );
                }
                if( item prev = who->i_rem( cur.get_item() ); !prev.is_null() ) {
                    who->i_add( std::move( prev ), true, nullptr, nullptr, true, false );
                }
                loc = find_carried( *who, item_id );
            }
            return ( loc && who->wield( loc ) ) || fail( err, "Failed to wield item: " + item_id );
        }

        bool use_item( actor_handle actor, const std::string &item_id, const protocol::world_target &target,
                       std::string &err ) override {
            Character *who = nullptr;
            item_location loc = resolve_carried( actor, item_id, who, err );
            if( !loc || !who->can_use( *loc ) ) {
                return fail( err, err.empty() ? ( "Cannot use item: " + item_id ) : err );
            }
            const bool has_lua = cata::lua_platform::has_platform_item_use_handler( loc->typeId().str() );
            const bool has_native_use = loc->type->has_use() || loc->has_relic_activation();
            const bool is_consumable = loc->is_medication() || loc->is_food();
            if( !has_lua && !has_native_use && !is_consumable ) {
                return fail( err, "Item has no non-interactive activation handler: " + item_id );
            }
            map &here = get_map();
            tripoint_bub_ms pt = who->pos_bub( here );
            bool has_explicit_coord = false;
            if( const auto *c = std::get_if<world_coord>( &target ) ) {
                if( const tripoint_bub_ms tb = here.get_bub( tripoint_abs_ms( c->x, c->y, c->z ) );
                    here.inbounds( tb ) ) {
                    pt = tb;
                    has_explicit_coord = true;
                }
            }
            const int moves_before = who->get_moves();
            const std::uint64_t act_gen_before = who->activity.identity_generation();
            const int charges_before = loc->count_by_charges() ? loc->charges : 1;
            const auto ref = loc->get_safe_reference();
            const auto execution_progressed = [&]( const bool destroyed ) -> bool {
                item *ref_ptr = ref.get();
                return destroyed || !ref_ptr || who->get_moves() != moves_before ||
                who->activity.identity_generation() != act_gen_before ||
                             ( ref_ptr->count_by_charges() && ref_ptr->charges != charges_before );
            };
            if( has_native_use || has_lua || has_explicit_coord ) {
                const bool destroyed = who->invoke_item( loc.get_item(), pt );
                return execution_progressed( destroyed ) ||
                       fail( err, "Item activation did not execute or was cancelled: " + item_id );
            }
            who->use( loc );
            return execution_progressed( false ) ||
                   fail( err, "Item use did not execute or was cancelled: " + item_id );
        }
};

class live_combat_adapter final : public sim::combat::combat_world_iface
{
    public:
        explicit live_combat_adapter( live_body_adapter &body ) : body_( body ) {}
        std::optional<world_coord> actor_pos( actor_handle actor ) const override {
            return get_actor_pos( actor );
        }

        attack_resolution_info resolve_melee( actor_handle actor, const world_coord &target,
                                              const std::string &technique_id ) override {
            attack_resolution_info info;
            Character *who = nullptr;
            tripoint_bub_ms bub;
            if( !resolve_target( actor, target, who, bub, info.failure_reason ) ) {
                return info;
            }
            Creature *victim = get_creature_tracker().creature_at( bub, true );
            if( !victim || victim == who || victim->is_dead_state() ||
                ( !who->is_adjacent( victim, false ) && !get_map().on_matching_stairs( who->pos_bub(), bub ) ) ) {
                return fail_atk( "No reachable living target at melee coordinates" );
            }
            const matec_id tech( technique_id );
            if( !technique_id.empty() && !tech.is_valid() ) {
                return fail_atk( "Invalid melee technique: " + technique_id );
            }
            shared_ptr_fast<monster> keep_mon = pin_at_monster( victim );
            const int hp_before = total_hp( *victim );
            if( !who->melee_attack( *victim, true, tech ) ) {
                return fail_atk( "Melee attack could not be performed" );
            }
            record_hit( *victim, std::max( 0, hp_before - total_hp( *victim ) ), info, body_ );
            return info;
        }
        attack_resolution_info resolve_fire( actor_handle actor, const world_coord &target,
                                             int burst ) override {
            attack_resolution_info info;
            Character *who = nullptr;
            tripoint_bub_ms bub;
            if( !resolve_target( actor, target, who, bub, info.failure_reason ) ) {
                return info;
            }
            if( const item_location gun = who->get_wielded_item(); !gun || !gun->is_gun() ) {
                return fail_atk( "Actor is not wielding a firearm" );
            }
            Creature *victim = get_creature_tracker().creature_at( bub, true );
            shared_ptr_fast<monster> keep_mon = pin_at_monster( victim );
            const int hp_before = victim ? total_hp( *victim ) : 0;
            if( who->fire_gun( bub, std::max( 1, burst ) ) <= 0 ) {
                return fail_atk( "Weapon failed to fire" );
            }
            if( victim ) {
                record_hit( *victim, std::max( 0, hp_before - total_hp( *victim ) ), info, body_ );
            }
            return info;
        }
        attack_resolution_info resolve_throw( actor_handle actor, const std::string &item_id,
                                              const world_coord &target ) override {
            attack_resolution_info info;
            Character *who = nullptr;
            tripoint_bub_ms bub;
            if( !resolve_target( actor, target, who, bub, info.failure_reason ) ) {
                return info;
            }
            item_location loc = find_carried( *who, item_id );
            if( !loc ) {
                return fail_atk( "Item not found in inventory: " + item_id );
            }
            int taken = 0;
            const dealt_projectile_attack atk =
                who->throw_item( bub, extract_item_or_charges( *who, loc, 1, taken ) );
            if( atk.last_hit_critter ) {
                record_hit( *atk.last_hit_critter, std::max( 0, atk.dealt_dam.total_damage() ), info, body_ );
            }
            return info;
        }

    private:
        static attack_resolution_info fail_atk( std::string msg ) {
            attack_resolution_info info;
            info.failure_reason = std::move( msg );
            return info;
        }
        static shared_ptr_fast<monster> pin_at_monster( Creature *c ) {
            if( monster *m = c ? c->as_monster() : nullptr ) {
                m->ensure_uid();
                return get_creature_tracker().find_by_uid( m->uid().get_value() );
            }
            return nullptr;
        }
        live_body_adapter &body_;
};

class live_craft_adapter final : public sim::crafting::craft_world_iface
{
    public:
        std::vector<protocol::craft_recipe_view> list_recipes( actor_handle actor ) const override {
            std::vector<protocol::craft_recipe_view> out;
            std::string ignored;
            const Character *who = resolve_actor( actor, ignored );
            if( !who ) {
                return out;
            }
            const crafting_cost_context ctx = crafting_cost_context::for_proficiencies( *who );
            for( const recipe *rec : who->get_learned_recipes() ) {
                if( rec && !rec->is_null() && !rec->obsolete ) {
                    out.push_back( { rec->ident().str(), rec->result_name(), rec->category.str(),
                                     who->can_make( rec, 1 ),
                                     static_cast<int>( rec->time_to_craft_moves( *who, ctx ) ) } );
                    if( out.size() >= 64 ) {
                        break;
                    }
                }
            }
            return out;
        }
        bool start_or_run_craft( actor_handle actor, const std::string &id, int batch,
                                 std::string &err ) override {
            Character *who = resolve_actor( actor, err );
            const recipe_id rid( id );
            if( !who || !rid.is_valid() ) {
                return who ? fail( err, "Invalid recipe_id: " + id ) : false;
            }
            who->invalidate_crafting_inventory();
            const recipe &rec = *rid;
            const recipe_filter_flags f = recipe_filter_flags::no_rotten | recipe_filter_flags::no_favorite;
            if( !who->can_make( &rec, batch ) || !who->can_start_craft( &rec, f, batch ) ||
                !rec.character_has_required_proficiencies( *who ) ) {
                return fail( err, "Actor cannot start craft non-interactively: " + id );
            }
            std::optional<ccb::core::scripted_ui_prompt_handler> fallback_handler;
            std::optional<ccb::core::scoped_ui_prompt_hook> fallback_hook;
            if( !ccb::core::has_active_ui_prompt_hook() ) {
                fallback_handler.emplace( ccb::core::ui_prompt_fallback_policy::first_enabled );
                fallback_hook.emplace( &*fallback_handler );
            }
            who->make_craft( rid, batch );
            if( !who->activity ) {
                return fail( err, "Craft failed to start activity: " + id );
            }
            return true;
        }
};
class live_dialogue_adapter final : public sim::creatures::dialogue_world_iface
{
    public:
        std::optional<protocol::dialogue_view_model> advance_dialogue(
            actor_handle actor, std::uint64_t session_id, int response_index, std::string &err ) override {
            Character *who = resolve_actor( actor, err );
            if( !who ) {
                return std::nullopt;
            }
            if( session_id == 0 ) {
                return shared_live_dialogue_sessions().start_dialogue_nearest(
                           *who, response_index > 0 ? static_cast<std::int64_t>( response_index ) : 0, err );
            }
            return shared_live_dialogue_sessions().advance_dialogue( session_id, response_index, err );
        }
};

} // namespace

dispatch_result dispatch_live_play( const protocol::play_command_envelope &cmd,
                                    sim::prompt_queue &prompts )
{
    live_body_adapter body;
    live_item_adapter items;
    live_combat_adapter combat( body );
    live_map_adapter map_ops;
    live_craft_adapter crafting;
    live_dialogue_adapter dialogue;
    router_deps deps{ items, combat, body, map_ops, crafting, dialogue, prompts };
    return dispatch_play( cmd, deps );
}

} // namespace ccb::session
