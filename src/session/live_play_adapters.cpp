#include "session/live_play_adapters.h"
#include "session/live_dialogue_session.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "protocol/command.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_crafting_ops.h"

int Character::sum_character_part_hp() const
{
    int total = 0;
    for( const bodypart_id &bp : get_all_body_parts() ) {
        total += std::max( 0, get_part_hp_cur( bp ) );
    }
    return total;
}

namespace ccb::session
{
namespace
{

using protocol::actor_handle;
using protocol::entity_kind;
using protocol::entity_ref;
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

Character *resolve_actor( sim::WorldRuntime &runtime, actor_handle actor, std::string &err )
{
    if( !actor.is_valid() || actor.value > std::numeric_limits<int>::max() ) {
        return fail_ptr( err, "Invalid actor handle" );
    }
    const character_id cid( static_cast<int>( actor.value ) );
    if( !cid.is_valid() ) {
        return fail_ptr( err, "Invalid character id" );
    }
    Character &you = runtime.u();
    if( you.getID() == cid ) {
        return you.is_dead_state() ? fail_ptr( err, "Actor is dead" ) : &you;
    }
    const shared_ptr_fast<npc> guy = runtime.overmaps()->find_npc( cid );
    return ( guy && !guy->is_dead_state() ) ? guy.get() : fail_ptr( err, "Actor not found" );
}

std::optional<world_coord> get_actor_pos( sim::WorldRuntime &runtime, actor_handle actor )
{
    std::string ignored;
    const Character *who = resolve_actor( runtime, actor, ignored );
    return who ? std::optional<world_coord>( to_wc( who->pos_abs() ) ) : std::nullopt;
}

bool resolve_target( sim::WorldRuntime &runtime, actor_handle actor, const world_coord &target,
                     Character *&who, tripoint_bub_ms &bub, std::string &err,
                     bool require_adjacent = false )
{
    who = resolve_actor( runtime, actor, err );
    if( !who ) {
        return false;
    }
    map &here = ( who->world() != nullptr &&
                  who->world()->active_map_context() != nullptr ) ? who->world()->current_map() :
                runtime.current_map();
    bub = here.get_bub( tripoint_abs_ms( target.x, target.y, target.z ) );
    if( !here.inbounds( bub ) ) {
        return fail( err, "Target tile is out of bounds" );
    }
    return !require_adjacent || rl_dist( who->pos_bub( here ), bub ) <= 1 ||
           fail( err, "Target tile is out of reach" );
}

int total_hp( const Creature &target )
{
    if( target.has_multi_part_anatomy() ) {
        return target.sum_character_part_hp();
    }
    return std::max( 0, target.get_hp() );
}
Creature *resolve_entity( sim::WorldRuntime &runtime, const entity_ref &h,
                          shared_ptr_fast<monster> &keep_mon )
{
    if( const std::optional<int> cid = h.as_character_id() ) {
        std::string ignored;
        return resolve_actor( runtime, actor_handle{ static_cast<std::int64_t>( *cid ) }, ignored );
    }
    if( const std::optional<std::uint64_t> mon_uid = h.as_monster_uid();
        mon_uid.has_value() &&
        *mon_uid <= static_cast<std::uint64_t>( std::numeric_limits<int64_t>::max() ) ) {
        keep_mon = ( *runtime.creatures() ).find_by_uid( static_cast<int64_t>( *mon_uid ) );
        return keep_mon.get();
    }
    return nullptr;
}
struct pre_resolved_damage {
    entity_ref target;
    int damage = 0;
    bool killed = false;
    std::string hit_part;
};

class live_body_adapter final : public sim::body::creature_body_iface
{
    public:
        explicit live_body_adapter( sim::WorldRuntime &runtime ) : runtime_( runtime ) {}
        void record_native_damage( pre_resolved_damage hit ) {
            pending_ = std::move( hit );
        }
        std::vector<sim::body::body_part_state> read_parts( entity_ref target ) const override {
            std::vector<sim::body::body_part_state> out;
            shared_ptr_fast<monster> keep_mon;
            Creature *c = resolve_entity( runtime_, target, keep_mon );
            if( const Character *ch = c ? c->as_character() : nullptr ) {
                return ch->body_state().read_sim_parts( *ch );
            } else if( c != nullptr ) {
                out.push_back( { "torso", sim::body::body_part_tag::vital, c->get_hp(), c->get_hp_max(), 1.0f } );
            }
            return out;
        }
        damage_application_result apply_damage( entity_ref target, const std::string &part_id,
                                                int raw_damage ) override {
            if( pending_ && pending_->target == target ) {
                const pre_resolved_damage rec = *pending_;
                pending_.reset();
                return { true, rec.killed, rec.damage, rec.hit_part.empty() ? part_id : rec.hit_part };
            }
            damage_application_result res;
            shared_ptr_fast<monster> keep_mon;
            Creature *c = resolve_entity( runtime_, target, keep_mon );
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
            map &here = ( c->world() != nullptr &&
                          c->world()->active_map_context() != nullptr ) ? c->world()->current_map() :
                        runtime_.current_map();
            c->check_dead_state( &here );
            res.total_damage_applied = std::max( 0, hp_before - total_hp( *c ) );
            res.target_killed = c->is_dead_state();
            res.hit_part_id = bp.id().str();
            return res;
        }

    private:
        sim::WorldRuntime &runtime_;
        std::optional<pre_resolved_damage> pending_;
};

void record_hit( Creature &victim, int dealt, sim::combat::attack_resolution_info &info,
                 live_body_adapter &body )
{
    if( const std::optional<std::uint64_t> mon_uid = victim.ensure_monster_uid() ) {
        info.defender = entity_ref::from_monster( *mon_uid );
    } else if( const std::optional<int> char_id = victim.character_stable_id() ) {
        info.defender = entity_ref::from_character( *char_id );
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

protocol::WorldCommand make_world_cmd( const actor_handle actor,
                                       protocol::WorldCommandPayload payload )
{
    return protocol::WorldCommand{
        0,
        protocol::ActorRef::from_actor_handle( actor ),
        protocol::command_authority::dev_mcp,
        std::move( payload )
    };
}

struct live_adapter_base {
    sim::WorldRuntime &runtime;
    sim::CommandDispatcher &commands;
    choice_resolver_fn choice_resolver;

    bool apply( const actor_handle actor, protocol::WorldCommandPayload payload,
                std::string &err, std::string *detail_out = nullptr ) const {
        protocol::WorldCommand cmd = make_world_cmd( actor, std::move( payload ) );
        for( int attempt = 0; attempt < 16; ++attempt ) {
            sim::WorldMutationLog log;
            const protocol::CommandResult res = commands.dispatch( runtime, log, cmd );
            if( res.status == protocol::CommandStatus::applied ) {
                if( detail_out != nullptr ) {
                    *detail_out = res.detail;
                }
                return true;
            }
            if( res.status == protocol::CommandStatus::need_choice && res.choice &&
                choice_resolver ) {
                std::optional<protocol::ChoiceAnswer> ans = choice_resolver( *res.choice );
                if( ans ) {
                    if( ans->choice_id.empty() ) {
                        ans->choice_id = res.choice->choice_id;
                    }
                    cmd.choices.push_back( std::move( *ans ) );
                    continue;
                }
            }
            err = !res.detail.empty() ? res.detail
                  : ( !res.reason_code.empty() ? res.reason_code : "Command rejected" );
            return false;
        }
        err = "Exceeded choice resolution attempts";
        return false;
    }
};

class live_map_adapter final : public sim::map_ops::map_world_iface
{
    public:
        explicit live_map_adapter( const live_adapter_base &base ) : base_( base ) {}

        std::optional<world_coord> actor_pos( actor_handle actor ) const override {
            return get_actor_pos( base_.runtime, actor );
        }

        bool move_actor_rel( actor_handle actor, int dx, int dy, int dz, world_coord &out_pos,
                             std::string &err ) override {
            protocol::WalkMoveCmd walk;
            walk.dx = dx;
            walk.dy = dy;
            walk.dz = dz;
            walk.allow_danger = true;
            walk.allow_swimming = true;
            if( !base_.apply( actor, std::move( walk ), err ) ) {
                return false;
            }
            if( const std::optional<world_coord> pos = get_actor_pos( base_.runtime, actor ) ) {
                out_pos = *pos;
            }
            return true;
        }
        bool interact_tile( actor_handle actor, const world_coord &target, std::string &out_desc,
                            std::string &err ) override {
            protocol::InteractTileCmd interact{ target, {} };
            return base_.apply( actor, std::move( interact ), err, &out_desc );
        }

    private:
        live_adapter_base base_;
};

class live_item_adapter final : public sim::items::item_world_iface
{
    public:
        explicit live_item_adapter( const live_adapter_base &base ) : base_( base ) {}

        std::optional<world_coord> actor_pos( actor_handle actor ) const override {
            return get_actor_pos( base_.runtime, actor );
        }

        bool pickup_item( actor_handle actor, const world_coord &source, const std::string &item_id,
                          int count, std::string &err ) override {
            protocol::PickupCmd pickup;
            pickup.item_id = item_id;
            pickup.source_pos = source;
            pickup.count = count;
            return base_.apply( actor, std::move( pickup ), err );
        }

        bool drop_item( actor_handle actor, const std::string &item_id, int count,
                        std::string &err ) override {
            protocol::DropItemCmd drop;
            drop.item_id = item_id;
            drop.count = count;
            return base_.apply( actor, std::move( drop ), err );
        }

        bool wear_item( actor_handle actor, const std::string &item_id, bool wear,
                        std::string &err ) override {
            protocol::EquipItemCmd eq;
            eq.item_id = item_id;
            eq.wear = wear;
            return base_.apply( actor, std::move( eq ), err );
        }

        bool wield_item( actor_handle actor, const std::string &item_id, std::string &err ) override {
            protocol::WieldItemCmd wield;
            wield.item_id = item_id;
            return base_.apply( actor, std::move( wield ), err );
        }

        bool use_item( actor_handle actor, const std::string &item_id, const protocol::world_target &target,
                       std::string &err ) override {
            protocol::UseItemCmd use;
            use.item_id = item_id;
            if( const auto *c = std::get_if<world_coord>( &target ) ) {
                use.target = *c;
            }
            return base_.apply( actor, std::move( use ), err );
        }

    private:
        live_adapter_base base_;
};

class live_combat_adapter final : public sim::combat::combat_world_iface
{
    public:
        live_combat_adapter( live_body_adapter &body, const live_adapter_base &base )
            : body_( body ), base_( base ) {}

        std::optional<world_coord> actor_pos( actor_handle actor ) const override {
            return get_actor_pos( base_.runtime, actor );
        }

        attack_resolution_info resolve_melee( actor_handle actor, const world_coord &target,
                                              const std::string &technique_id ) override {
            attack_resolution_info info;
            Character *who = nullptr;
            tripoint_bub_ms bub;
            if( !resolve_target( base_.runtime, actor, target, who, bub, info.failure_reason ) ) {
                return info;
            }
            Creature *victim = ( *base_.runtime.creatures() ).creature_at( bub, true );
            shared_ptr_fast<monster> keep_mon = pin_at_monster( base_.runtime, victim );
            const int hp_before = victim ? total_hp( *victim ) : 0;
            protocol::MeleeAttackCmd melee;
            melee.action = protocol::MeleeActionKind::strike;
            melee.origin = to_wc( who->pos_abs() );
            melee.target = target;
            melee.technique = technique_id;
            if( !base_.apply( actor, std::move( melee ), info.failure_reason ) ) {
                return info;
            }
            if( victim != nullptr ) {
                record_hit( *victim, std::max( 0, hp_before - total_hp( *victim ) ), info, body_ );
            }
            return info;
        }
        attack_resolution_info resolve_fire( actor_handle actor, const world_coord &target,
                                             int burst ) override {
            attack_resolution_info info;
            Character *who = nullptr;
            tripoint_bub_ms bub;
            if( !resolve_target( base_.runtime, actor, target, who, bub, info.failure_reason ) ) {
                return info;
            }
            Creature *victim = ( *base_.runtime.creatures() ).creature_at( bub, true );
            shared_ptr_fast<monster> keep_mon = pin_at_monster( base_.runtime, victim );
            const int hp_before = victim ? total_hp( *victim ) : 0;
            protocol::FirearmActionCmd fire;
            fire.action = "fire_simple";
            fire.burst_rounds = std::max( 1, burst );
            fire.origin = to_wc( who->pos_abs() );
            fire.target = target;
            if( !base_.apply( actor, std::move( fire ), info.failure_reason ) ) {
                return info;
            }
            if( victim != nullptr ) {
                record_hit( *victim, std::max( 0, hp_before - total_hp( *victim ) ), info, body_ );
            }
            return info;
        }
        attack_resolution_info resolve_throw( actor_handle actor, const std::string &item_id,
                                              const world_coord &target ) override {
            attack_resolution_info info;
            Character *who = nullptr;
            tripoint_bub_ms bub;
            if( !resolve_target( base_.runtime, actor, target, who, bub, info.failure_reason ) ) {
                return info;
            }
            Creature *victim = ( *base_.runtime.creatures() ).creature_at( bub, true );
            shared_ptr_fast<monster> keep_mon = pin_at_monster( base_.runtime, victim );
            const int hp_before = victim ? total_hp( *victim ) : 0;
            protocol::ThrowCmd thr;
            thr.origin = to_wc( who->pos_abs() );
            thr.target = target;
            thr.item_id = item_id;
            if( !base_.apply( actor, std::move( thr ), info.failure_reason ) ) {
                return info;
            }
            if( victim != nullptr ) {
                record_hit( *victim, std::max( 0, hp_before - total_hp( *victim ) ), info, body_ );
            }
            return info;
        }

    private:
        static shared_ptr_fast<monster> pin_at_monster( sim::WorldRuntime &runtime, Creature *c ) {
            if( const std::optional<std::uint64_t> uid = c ? c->ensure_monster_uid() : std::nullopt ) {
                return ( *runtime.creatures() ).find_by_uid( static_cast<int64_t>( *uid ) );
            }
            return nullptr;
        }
        live_body_adapter &body_;
        live_adapter_base base_;
};

class live_craft_adapter final : public sim::crafting::craft_world_iface
{
    public:
        explicit live_craft_adapter( const live_adapter_base &base ) : base_( base ) {}

        std::vector<protocol::craft_recipe_view> list_recipes( actor_handle actor ) const override {
            std::vector<protocol::craft_recipe_view> out;
            std::string ignored;
            const Character *who = resolve_actor( base_.runtime, actor, ignored );
            if( !who ) {
                return out;
            }
            const crafting_cost_context ctx = crafting_cost_context::for_proficiencies( *who );
            for( const recipe *rec : ccb::domains::character::get_learned_recipes( *who ) ) {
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
            protocol::CraftRecipeCmd craft{ id, batch };
            return base_.apply( actor, std::move( craft ), err );
        }

    private:
        live_adapter_base base_;
};
class live_dialogue_adapter final : public sim::creatures::dialogue_world_iface
{
    public:
        explicit live_dialogue_adapter( sim::WorldRuntime &runtime ) : runtime_( runtime ) {}
        std::optional<protocol::dialogue_view_model> advance_dialogue(
            actor_handle actor, std::uint64_t session_id, int response_index, std::string &err ) override {
            Character *who = resolve_actor( runtime_, actor, err );
            if( !who ) {
                return std::nullopt;
            }
            if( session_id == 0 ) {
                return shared_live_dialogue_sessions().start_dialogue_nearest(
                           &runtime_, *who, response_index > 0 ? static_cast<std::int64_t>( response_index ) : 0, err );
            }
            return shared_live_dialogue_sessions().advance_dialogue( session_id, response_index, err );
        }

    private:
        sim::WorldRuntime &runtime_;
};

} // namespace

dispatch_result dispatch_live_play( const protocol::play_command_envelope &cmd,
                                    sim::prompt_queue &prompts,
                                    sim::WorldRuntime &runtime,
                                    sim::CommandDispatcher &commands,
                                    choice_resolver_fn choice_resolver )
{
    live_body_adapter body( runtime );
    const live_adapter_base base{ runtime, commands, std::move( choice_resolver ) };
    live_item_adapter items( base );
    live_combat_adapter combat( body, base );
    live_map_adapter map_ops( base );
    live_craft_adapter crafting( base );
    live_dialogue_adapter dialogue( runtime );
    router_deps deps{ items, combat, body, map_ops, crafting, dialogue, prompts };
    return dispatch_play( cmd, deps );
}

} // namespace ccb::session
