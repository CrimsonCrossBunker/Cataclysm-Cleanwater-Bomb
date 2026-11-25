#include "scripting/lua_platform/camps/camps_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace camps_service_detail
{

bool same_game_handle_identity( const game_handle &lhs,
                                const game_handle &rhs ) noexcept
{
    const game_handle_locator &left = lhs.locator();
    const game_handle_locator &right = rhs.locator();
    return lhs.kind() == rhs.kind() &&
           lhs.runtime_generation() == rhs.runtime_generation() &&
           lhs.world_generation() == rhs.world_generation() &&
           lhs.identity_generation() == rhs.identity_generation() &&
           left.scope == right.scope && left.stable_id == right.stable_id &&
           left.x == right.x && left.y == right.y && left.z == right.z &&
           left.path == right.path &&
           left.owner_generation == right.owner_generation;
}

camp_task_token make_camp_task_token(
    const basecamp_platform_task &task, const game_handle &camp,
    const game_handle &manager, const game_handle &worker,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    return camp_task_token(
               task.task_id, task.identity_generation, camp, manager, worker,
               task.manager_identity_generation, task.worker_identity_generation,
               runtime, world_generation );
}

camp_expansion_token make_camp_expansion_token(
    const basecamp_platform_expansion &expansion, basecamp &camp,
    const game_handle &camp_handle, const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    return camp_expansion_token(
               expansion.expansion_id, expansion.identity_generation, camp_handle,
               camp.get_owner().str(), runtime, world_generation );
}

} // namespace camps_service_detail

camp_task_token::camp_task_token(
    const std::uint64_t task_id, const std::uint64_t task_generation,
    const game_handle &camp, const game_handle &manager,
    const game_handle &worker, const std::uint64_t manager_identity_generation,
    const std::uint64_t worker_identity_generation,
    const game_handle_runtime &runtime, const std::size_t world_generation ) :
    task_id_( task_id ),
    task_generation_( task_generation ),
    runtime_( runtime ),
    world_generation_( world_generation ),
    camp_( camp ),
    manager_( manager ),
    worker_( worker ),
    manager_identity_generation_( manager_identity_generation ),
    worker_identity_generation_( worker_identity_generation )
{
}

std::uint64_t camp_task_token::task_id() const noexcept
{
    return task_id_;
}

std::uint64_t camp_task_token::identity_generation() const noexcept
{
    return task_generation_;
}

std::size_t camp_task_token::runtime_generation() const noexcept
{
    return runtime_.generation();
}

std::size_t camp_task_token::world_generation() const noexcept
{
    return world_generation_;
}

std::int64_t camp_task_token::camp_stable_id() const noexcept
{
    return camp_.locator().stable_id;
}

std::size_t camp_task_token::camp_identity_generation() const noexcept
{
    return camp_.identity_generation();
}

std::int64_t camp_task_token::manager_stable_id() const noexcept
{
    return manager_.locator().stable_id;
}

std::int64_t camp_task_token::worker_stable_id() const noexcept
{
    return worker_.locator().stable_id;
}

std::uint64_t camp_task_token::manager_identity_generation() const noexcept
{
    return manager_identity_generation_;
}

std::uint64_t camp_task_token::worker_identity_generation() const noexcept
{
    return worker_identity_generation_;
}

bool camp_task_token::belongs_to( const game_handle_runtime &runtime ) const noexcept
{
    return runtime_.is_active_match( runtime );
}

bool camp_task_token::matches_context( const game_handle &camp,
                                       const game_handle &manager,
                                       const game_handle &worker ) const noexcept
{
    return camps_service_detail::same_game_handle_identity( camp_, camp ) &&
           camps_service_detail::same_game_handle_identity( manager_, manager ) &&
           camps_service_detail::same_game_handle_identity( worker_, worker );
}

std::string camp_task_token::to_string() const
{
    return "CampTaskToken<" + std::to_string( task_id_ ) + ":" +
           std::to_string( task_generation_ ) + ">";
}

bool operator==( const camp_task_token &lhs, const camp_task_token &rhs ) noexcept
{
    return lhs.task_id_ == rhs.task_id_ &&
           lhs.task_generation_ == rhs.task_generation_ &&
           lhs.world_generation_ == rhs.world_generation_ &&
           lhs.runtime_.same_identity( rhs.runtime_ ) &&
           lhs.manager_identity_generation_ == rhs.manager_identity_generation_ &&
           lhs.worker_identity_generation_ == rhs.worker_identity_generation_ &&
           lhs.matches_context( rhs.camp_, rhs.manager_, rhs.worker_ );
}

camp_expansion_token::camp_expansion_token(
    const std::uint64_t expansion_id, const std::uint64_t expansion_generation,
    const game_handle &camp, std::string owner_faction,
    const game_handle_runtime &runtime, const std::size_t world_generation ) :
    expansion_id_( expansion_id ),
    expansion_generation_( expansion_generation ),
    runtime_( runtime ),
    world_generation_( world_generation ),
    camp_( camp ),
    owner_faction_( std::move( owner_faction ) )
{
}

std::uint64_t camp_expansion_token::expansion_id() const noexcept
{
    return expansion_id_;
}

std::uint64_t camp_expansion_token::identity_generation() const noexcept
{
    return expansion_generation_;
}

std::size_t camp_expansion_token::runtime_generation() const noexcept
{
    return runtime_.generation();
}

std::size_t camp_expansion_token::world_generation() const noexcept
{
    return world_generation_;
}

std::int64_t camp_expansion_token::camp_stable_id() const noexcept
{
    return camp_.locator().stable_id;
}

std::size_t camp_expansion_token::camp_identity_generation() const noexcept
{
    return camp_.identity_generation();
}

const std::string &camp_expansion_token::owner_faction() const noexcept
{
    return owner_faction_;
}

bool camp_expansion_token::belongs_to(
    const game_handle_runtime &runtime ) const noexcept
{
    return runtime_.is_active_match( runtime );
}

bool camp_expansion_token::matches_context( const game_handle &camp ) const noexcept
{
    return camps_service_detail::same_game_handle_identity( camp_, camp );
}

std::string camp_expansion_token::to_string() const
{
    return "CampExpansionToken<" + std::to_string( expansion_id_ ) + ":" +
           std::to_string( expansion_generation_ ) + ">";
}

bool operator==( const camp_expansion_token &lhs,
                 const camp_expansion_token &rhs ) noexcept
{
    return lhs.expansion_id_ == rhs.expansion_id_ &&
           lhs.expansion_generation_ == rhs.expansion_generation_ &&
           lhs.world_generation_ == rhs.world_generation_ &&
           lhs.runtime_.same_identity( rhs.runtime_ ) &&
           lhs.owner_faction_ == rhs.owner_faction_ &&
           lhs.matches_context( rhs.camp_ );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
