#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <memory>

#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"

namespace cata::lua_platform
{
class runtime;
} // namespace cata::lua_platform

TEST_CASE( "lua_platform_space_models_evaluate_cislunar_queries",
           "[lua][platform][space_models]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "space_models_test", 1371, lua );
    on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    runtime_world_ready( true );
    lua["services"] = ccb["services"];

    sol::protected_function_result result = lua.safe_script( R"lua(
        local space = services.space
        local moon = space.moon_ephemeris(0)
        assert(moon.center == "earth")
        assert(moon.frame == "simulation_inertial")

        local leo = space.propagate({
            center = "earth",
            periapsis_altitude_km = 400,
            apoapsis_altitude_km = 420,
            inclination_deg = 28.5,
        }, 300)
        assert(leo.altitude_km >= 399.9 and leo.altitude_km <= 420.1)
        assert(leo.period_s > 5400 and leo.period_s < 5700)

        local transfer = space.plan_lunar_transfer(0, 200, 100)
        assert(transfer.total_delta_v_km_s > 3.0)
        assert(transfer.lunar_entry.center == "moon")

        local rad = space.radiation(leo, { shield_g_cm2 = 10, duration_s = 3600 })
        assert(rad.total_msv_h > 0 and rad.dose_msv > 0)

        local obs = space.observe(leo, { latitude_deg = 28.5, longitude_deg = -80.6 })
        assert(obs.distance_km > 0)
        return true
    )lua" );
    REQUIRE( result.valid() );
    CHECK( result.get<bool>() );
}

#endif
