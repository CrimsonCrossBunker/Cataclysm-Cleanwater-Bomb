#pragma once
#ifndef CATA_SRC_DOMAINS_SYSTEMS_STATS_WATCHER_SET_H
#define CATA_SRC_DOMAINS_SYSTEMS_STATS_WATCHER_SET_H

#include <algorithm>
#include <cstddef>
#include <type_traits>
#include <vector>

// Several achievements can react to the same event. Dispatch in registration
// order, independent of the addresses allocated to their requirement watchers.
template<typename Watcher, typename Base = Watcher>
class stats_watcher_set
{
        static_assert( std::is_base_of_v<Base, Watcher> );

    public:
        void insert( Watcher *watcher ) {
            if( std::find( watchers_.begin(), watchers_.end(), watcher ) == watchers_.end() ) {
                watchers_.push_back( watcher );
            }
        }

        bool erase( Base *watcher ) {
            const auto it = std::find( watchers_.begin(), watchers_.end(), watcher );
            if( it == watchers_.end() ) {
                return false;
            }
            if( depth_ == 0 ) {
                watchers_.erase( it );
            } else {
                // A notification can destroy its own watcher and other watchers.
                // Keep all indices stable until the outermost send returns.
                *it = nullptr;
                needs_compaction_ = true;
            }
            return true;
        }

        template<typename Class, typename... FnArgs, typename... Args>
        void send_to_all( void ( Class::*mem_fn )( FnArgs... ), Args &&... args ) {
            static_assert( std::is_base_of_v<Class, Watcher> );
            const dispatch_guard guard( *this );
            // New subscribers only observe later events, including nested sends.
            const std::size_t end = watchers_.size();
            for( std::size_t i = 0; i < end; ++i ) {
                if( Base *const current = watchers_[i] ) {
                    ( static_cast<Watcher *>( current )->*mem_fn )( args... );
                }
            }
        }

    private:
        struct dispatch_guard {
            stats_watcher_set &owner;
            explicit dispatch_guard( stats_watcher_set &set ) : owner( set ) {
                ++owner.depth_;
            }
            ~dispatch_guard() {
                if( --owner.depth_ == 0 && owner.needs_compaction_ ) {
                    auto &v = owner.watchers_;
                    v.erase( std::remove( v.begin(), v.end(), nullptr ), v.end() );
                    owner.needs_compaction_ = false;
                }
            }
        };
        std::vector<Base *> watchers_;
        std::size_t depth_ = 0;
        bool needs_compaction_ = false;
};

#endif // CATA_SRC_DOMAINS_SYSTEMS_STATS_WATCHER_SET_H
