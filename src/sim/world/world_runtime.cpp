#include "sim/world/world_runtime.h"
#include "sim/session/sim_ui_marshal_port.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <utility>

namespace ccb::sim
{

namespace
{
std::atomic<std::uint64_t> next_world_runtime_id{ 1 };
} // namespace

TurnClock::TurnClock( const std::int64_t initial_turn ) noexcept : turn_( initial_turn )
{
}

void TurnClock::bind_external( const read_hook reader, const write_hook writer,
                               void *const ctx ) noexcept
{
    reader_ = reader;
    writer_ = writer;
    ctx_ = ctx;
}

std::int64_t TurnClock::current_turn() const noexcept
{
    if( reader_ != nullptr ) {
        return reader_( ctx_ );
    }
    return turn_;
}

void TurnClock::set_turn( const std::int64_t turn ) noexcept
{
    turn_ = turn;
    if( writer_ != nullptr ) {
        writer_( ctx_, turn );
    }
}

void TurnClock::advance( const std::int64_t delta ) noexcept
{
    set_turn( current_turn() + delta );
}

SeededRandomSource::SeededRandomSource( const std::uint64_t seed ) : engine_( seed )
{
}

void SeededRandomSource::reseed( const std::uint64_t seed )
{
    engine_.seed( seed );
}

std::uint64_t SeededRandomSource::next_u64()
{
    return engine_();
}

int SeededRandomSource::range( int lo, int hi )
{
    if( lo > hi ) {
        std::swap( lo, hi );
    }
    std::uniform_int_distribution<int> dist( lo, hi );
    return dist( engine_ );
}

bool SeededRandomSource::chance_one_in( const int chance )
{
    if( chance <= 1 ) {
        return chance == 1;
    }
    return range( 0, chance - 1 ) == 0;
}

bool SeededRandomSource::chance_x_in_y( const double x, const double y )
{
    if( y <= 0.0 || x <= 0.0 ) {
        return false;
    }
    if( x >= y ) {
        return true;
    }
    std::uniform_real_distribution<double> dist( 0.0, 1.0 );
    return dist( engine_ ) < ( x / y );
}

WorldRuntime::WorldRuntime( WorldRuntimeServices services, const std::uint64_t seed ) :
    domain_slots_mutex_( std::make_unique<OpaqueMutex>() ),
    services_( services ), default_rng_( seed ),
    sim_rng_engine_( seed != 0 ? static_cast<SimRandomEngine::result_type>( seed ) : 1U ),
    instance_id_( next_world_runtime_id.fetch_add( 1, std::memory_order_relaxed ) )
{
}

WorldRuntime::~WorldRuntime()
{
    std::vector<DestroyHook> hooks;
    if( domain_slots_mutex_ ) {
        OpaqueLock lock( *domain_slots_mutex_ );
        hooks.swap( destroy_hooks_ );
    } else {
        hooks.swap( destroy_hooks_ );
    }
    for( auto it = hooks.rbegin(); it != hooks.rend(); ++it ) {
        if( *it ) {
            ( *it )( instance_id_ );
        }
    }
    std::array < std::shared_ptr<void>,
        static_cast<std::size_t>( WorldDomainSlot::count ) > released_slots;
    if( domain_slots_mutex_ ) {
        OpaqueLock lock( *domain_slots_mutex_ );
        released_slots.swap( domain_slots_ );
    } else {
        released_slots.swap( domain_slots_ );
    }
    released_slots.fill( nullptr );
}

void WorldRuntime::register_destroy_hook( DestroyHook hook ) const
{
    if( !hook ) {
        return;
    }
    if( domain_slots_mutex_ ) {
        OpaqueLock lock( *domain_slots_mutex_ );
        destroy_hooks_.push_back( std::move( hook ) );
    } else {
        destroy_hooks_.push_back( std::move( hook ) );
    }
}

WorldRuntime WorldRuntime::create_standalone(
    const ContentDatabase &content, const SimConfig &config, const std::uint64_t seed )
{
    WorldRuntimeServices services;
    services.content = &content;
    services.config = &config;
    return WorldRuntime( services, seed );
}

const ContentDatabase &WorldRuntime::content() const noexcept
{
    return services_.content != nullptr ? *services_.content : ContentDatabase::empty();
}

const SimConfig &WorldRuntime::config() const noexcept
{
    static const SimConfig default_config = SimConfig::defaults();
    return services_.config != nullptr ? *services_.config : default_config;
}

IScriptHookRegistry *WorldRuntime::script_hooks() const noexcept
{
    return services_.script_hooks;
}

void WorldRuntime::set_script_hooks( IScriptHookRegistry *const hooks ) noexcept
{
    services_.script_hooks = hooks;
}

void WorldRuntime::set_random( RandomSource *const rng ) noexcept
{
    rng_ = rng != nullptr ? rng : &default_rng_;
}

void WorldRuntime::set_interactive_choice_handler( InteractiveChoiceHandler handler,
        const bool rich_ui ) noexcept
{
    interactive_choice_handler_ = std::move( handler );
    rich_interactive_ui_ = static_cast<bool>( interactive_choice_handler_ ) && rich_ui;
}

WorldRuntime::InteractiveChoiceHandler WorldRuntime::swap_interactive_choice_handler(
    InteractiveChoiceHandler handler, const bool rich_ui ) noexcept
{
    InteractiveChoiceHandler prev = std::move( interactive_choice_handler_ );
    interactive_choice_handler_ = std::move( handler );
    rich_interactive_ui_ = static_cast<bool>( interactive_choice_handler_ ) && rich_ui;
    return prev;
}

bool WorldRuntime::has_interactive_choice_handler() const noexcept
{
    return static_cast<bool>( interactive_choice_handler_ );
}

bool WorldRuntime::has_rich_interactive_ui() const noexcept
{
    return static_cast<bool>( interactive_choice_handler_ ) && rich_interactive_ui_;
}

bool WorldRuntime::can_invoke_interactive_choice() const noexcept
{
    return static_cast<bool>( interactive_choice_handler_ ) && non_blocking_choices_depth_ == 0;
}

protocol::ChoiceAnswer WorldRuntime::invoke_interactive_choice(
    const protocol::ChoiceSpec &spec ) const
{
    if( !can_invoke_interactive_choice() ) {
        protocol::ChoiceAnswer cancelled;
        cancelled.choice_id = spec.choice_id;
        cancelled.cancelled = true;
        return cancelled;
    }
    const InteractiveChoiceHandler handler = interactive_choice_handler_;
    protocol::ChoiceAnswer ans = session::marshal_to_ui_if_on_sim( [&]() {
        return handler( spec );
    } );
    if( ans.choice_id.empty() ) {
        ans.choice_id = spec.choice_id;
    }
    return ans;
}

const protocol::ChoiceAnswer *WorldRuntime::store_transient_choice_answer(
    protocol::ChoiceAnswer answer ) const
{
    constexpr std::size_t max_transient_answers = 256;
    if( transient_choice_answers_.size() >= max_transient_answers ) {
        transient_choice_answers_.pop_front();
    }
    transient_choice_answers_.push_back( std::move( answer ) );
    return &transient_choice_answers_.back();
}

void WorldRuntime::clear_transient_choice_answers() const noexcept
{
    transient_choice_answers_.clear();
}

ChoiceSession *WorldRuntime::interactive_fallback_session() const noexcept
{
    return &interactive_fallback_session_;
}

void WorldRuntime::push_non_blocking_choices() noexcept
{
    ++non_blocking_choices_depth_;
}

void WorldRuntime::pop_non_blocking_choices() noexcept
{
    if( non_blocking_choices_depth_ > 0 ) {
        --non_blocking_choices_depth_;
    }
}

bool WorldRuntime::non_blocking_choices_active() const noexcept
{
    return non_blocking_choices_depth_ > 0;
}

namespace
{

std::int64_t next_atomic_uid( std::atomic<std::int64_t> &counter ) noexcept
{
    constexpr std::int64_t max_uid = std::numeric_limits<std::int64_t>::max();
    std::int64_t cur = counter.load( std::memory_order_relaxed );
    while( true ) {
        if( cur <= 0 ) {
            if( counter.compare_exchange_weak( cur, 2, std::memory_order_relaxed ) ) {
                return 1;
            }
            continue;
        }
        if( cur == max_uid ) {
            return 0;
        }
        if( counter.compare_exchange_weak( cur, cur + 1, std::memory_order_relaxed ) ) {
            return cur;
        }
    }
}

void observe_atomic_uid( std::atomic<std::int64_t> &counter, const std::int64_t uid ) noexcept
{
    if( uid <= 0 ) {
        return;
    }
    constexpr std::int64_t max_uid = std::numeric_limits<std::int64_t>::max();
    const std::int64_t desired = uid == max_uid ? max_uid : uid + 1;
    std::int64_t cur = counter.load( std::memory_order_relaxed );
    while( cur < desired ) {
        if( counter.compare_exchange_weak( cur, desired, std::memory_order_relaxed ) ) {
            break;
        }
    }
}

} // namespace

std::int64_t WorldRuntime::assign_item_uid() const noexcept
{
    return next_atomic_uid( next_item_uid_ );
}

void WorldRuntime::observe_item_uid( const std::int64_t uid ) const noexcept
{
    observe_atomic_uid( next_item_uid_, uid );
}

std::int64_t WorldRuntime::assign_monster_uid() const noexcept
{
    return next_atomic_uid( next_monster_uid_ );
}

void WorldRuntime::observe_monster_uid( const std::int64_t uid ) noexcept
{
    observe_atomic_uid( next_monster_uid_, uid );
}

std::int64_t WorldRuntime::assign_vehicle_uid() const noexcept
{
    return next_atomic_uid( next_vehicle_uid_ );
}

void WorldRuntime::observe_vehicle_uid( const std::int64_t uid ) noexcept
{
    observe_atomic_uid( next_vehicle_uid_, uid );
}

std::int64_t WorldRuntime::assign_construction_uid() const noexcept
{
    return next_atomic_uid( next_construction_uid_ );
}

void WorldRuntime::observe_construction_uid( const std::int64_t uid ) noexcept
{
    observe_atomic_uid( next_construction_uid_, uid );
}

std::int64_t WorldRuntime::next_item_uid() const noexcept
{
    return next_item_uid_.load( std::memory_order_relaxed );
}

void WorldRuntime::set_next_item_uid( const std::int64_t uid ) noexcept
{
    next_item_uid_.store( uid > 0 ? uid : 1, std::memory_order_relaxed );
}

std::int64_t WorldRuntime::next_monster_uid() const noexcept
{
    return next_monster_uid_.load( std::memory_order_relaxed );
}

void WorldRuntime::set_next_monster_uid( const std::int64_t uid ) noexcept
{
    next_monster_uid_.store( uid > 0 ? uid : 1, std::memory_order_relaxed );
}

std::int64_t WorldRuntime::next_vehicle_uid() const noexcept
{
    return next_vehicle_uid_.load( std::memory_order_relaxed );
}

void WorldRuntime::set_next_vehicle_uid( const std::int64_t uid ) noexcept
{
    next_vehicle_uid_.store( uid > 0 ? uid : 1, std::memory_order_relaxed );
}

std::int64_t WorldRuntime::next_construction_uid() const noexcept
{
    return next_construction_uid_.load( std::memory_order_relaxed );
}

void WorldRuntime::set_next_construction_uid( const std::int64_t uid ) noexcept
{
    next_construction_uid_.store( uid > 0 ? uid : 1, std::memory_order_relaxed );
}

void WorldRuntime::reset_uids() noexcept
{
    next_item_uid_.store( 1, std::memory_order_relaxed );
    next_monster_uid_.store( 1, std::memory_order_relaxed );
    next_vehicle_uid_.store( 1, std::memory_order_relaxed );
    next_construction_uid_.store( 1, std::memory_order_relaxed );
}

std::shared_ptr<void> WorldRuntime::domain_slot( const WorldDomainSlot slot ) const noexcept
{
    const std::size_t index = static_cast<std::size_t>( slot );
    if( index >= domain_slots_.size() ) {
        std::abort();
    }
    if( domain_slots_mutex_ ) {
        OpaqueLock lock( *domain_slots_mutex_ );
        return domain_slots_[index];
    }
    return domain_slots_[index];
}

std::shared_ptr<void> &WorldRuntime::domain_slot( const WorldDomainSlot slot ) noexcept
{
    const std::size_t index = static_cast<std::size_t>( slot );
    if( index >= domain_slots_.size() ) {
        std::abort();
    }
    return domain_slots_[index];
}

void WorldRuntime::set_domain_slot( const WorldDomainSlot slot,
                                    std::shared_ptr<void> value ) noexcept
{
    const std::size_t index = static_cast<std::size_t>( slot );
    if( index >= domain_slots_.size() ) {
        std::abort();
    }
    std::shared_ptr<void> displaced;
    if( domain_slots_mutex_ ) {
        OpaqueLock lock( *domain_slots_mutex_ );
        displaced = std::move( domain_slots_[index] );
        domain_slots_[index] = std::move( value );
        domain_slot_ptrs_[index].store( domain_slots_[index].get(), std::memory_order_release );
    } else {
        displaced = std::move( domain_slots_[index] );
        domain_slots_[index] = std::move( value );
        domain_slot_ptrs_[index].store( domain_slots_[index].get(), std::memory_order_release );
    }
}

std::shared_ptr<void> WorldRuntime::get_or_init_cache_slot(
    const WorldDomainSlot slot,
    const std::function<std::shared_ptr<void>()> &factory ) const
{
    const std::size_t index = static_cast<std::size_t>( slot );
    if( index >= domain_slots_.size() ) {
        std::abort();
    }
    if( domain_slots_mutex_ ) {
        OpaqueLock lock( *domain_slots_mutex_ );
        if( domain_slots_[index] ) {
            domain_slot_ptrs_[index].store( domain_slots_[index].get(), std::memory_order_release );
            return domain_slots_[index];
        }
    } else if( domain_slots_[index] ) {
        domain_slot_ptrs_[index].store( domain_slots_[index].get(), std::memory_order_release );
        return domain_slots_[index];
    }
    std::shared_ptr<void> created = factory ? factory() : std::shared_ptr<void> {};
    if( domain_slots_mutex_ ) {
        OpaqueLock lock( *domain_slots_mutex_ );
        if( !domain_slots_[index] ) {
            domain_slots_[index] = std::move( created );
            domain_slot_ptrs_[index].store( domain_slots_[index].get(), std::memory_order_release );
        }
        return domain_slots_[index];
    }
    if( !domain_slots_[index] ) {
        domain_slots_[index] = std::move( created );
        domain_slot_ptrs_[index].store( domain_slots_[index].get(), std::memory_order_release );
    }
    return domain_slots_[index];
}

} // namespace ccb::sim
