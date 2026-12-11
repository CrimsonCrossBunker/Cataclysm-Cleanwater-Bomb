// Legacy global-world (`::g`) adapter shims for LF-ONLY and TEST-ONLY sound wrappers.

#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/sounds.h"

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void sounds::reset_sounds()
{
    sounds::reset_sounds( g != nullptr ? &g->runtime() : nullptr );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void sounds::reset_markers()
{
    sounds::reset_markers( g != nullptr ? &g->runtime() : nullptr );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::vector<tripoint_bub_ms> sounds::get_footstep_markers()
{
    return sounds::get_footstep_markers( g != nullptr ? &g->runtime() : nullptr );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string sounds::sound_at( const tripoint_bub_ms &location )
{
    return sounds::sound_at( g != nullptr ? &g->runtime() : nullptr, location );
}
