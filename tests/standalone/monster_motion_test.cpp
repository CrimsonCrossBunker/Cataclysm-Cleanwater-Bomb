#define CATCH_CONFIG_MAIN
#include "../cata_catch.h"

#include "session/thread_pool.h"

// Bind only the game-options facade; standalone kernel tests pass an explicit
// pool to monster_target_candidates::query(pos, pool) without loading game data.
cata_thread_pool &get_thread_pool()
{
    static cata_thread_pool pool( 0 );
    return pool;
}
