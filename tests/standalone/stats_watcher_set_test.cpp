#include <cassert>
#include <functional>
#include <vector>

#include "domains/systems/stats_watcher_set.h"

namespace
{
struct base {
    int id = 0;
    void record( std::vector<int> &calls ) {
        calls.push_back( id );
    }
};

struct listener : base {
    std::function<void()> callback;
    void notify( std::vector<int> &calls ) {
        record( calls );
        if( callback ) {
            callback();
        }
    }
};
} // namespace

int main()
{
    stats_watcher_set<listener, base> watchers;
    listener entries[4];
    for( int i = 0; i < 4; ++i ) {
        entries[i].id = i;
    }
    watchers.insert( &entries[2] );
    watchers.insert( &entries[1] );
    watchers.insert( &entries[0] );
    watchers.insert( &entries[2] );
    std::vector<int> calls;
    watchers.send_to_all( &base::record, calls );
    assert( ( calls == std::vector<int> { 2, 1, 0 } ) );

    entries[2].callback = [&]() {
        assert( watchers.erase( &entries[2] ) );
        assert( watchers.erase( &entries[1] ) );
        assert( !watchers.erase( &entries[1] ) );
        watchers.insert( &entries[3] );
        watchers.insert( &entries[1] );
        watchers.send_to_all( &listener::notify, calls );
    };
    calls.clear();
    watchers.send_to_all( &listener::notify, calls );
    assert( ( calls == std::vector<int> { 2, 0, 3, 1, 0 } ) );
    calls.clear();
    watchers.send_to_all( &listener::notify, calls );
    assert( ( calls == std::vector<int> { 0, 3, 1 } ) );

    entries[0].callback = [&]() {
        watchers.erase( &entries[0] );
        throw 1;
    };
    calls.clear();
    try {
        watchers.send_to_all( &listener::notify, calls );
        assert( false );
    } catch( int ) {
        assert( watchers.erase( &entries[3] ) );
    }
    watchers.send_to_all( &listener::notify, calls );
    assert( ( calls == std::vector<int> { 0, 1 } ) );
}
