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

TEST_CASE( "lua_platform_environment_models_evaluate_and_validate_bounds",
           "[lua][platform][environment_models]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "environment_models_test", 1370, lua );
    on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    runtime_world_ready( true );
    lua["services"] = ccb["services"];

    sol::protected_function_result result = lua.safe_script( R"lua(
        local env = services.environment_models
        local ion = env.ionosphere(300, 45)
        assert(ion.total_electrons_m3 > 0)
        assert(ion.plasma_frequency_hz > 0)

        local trop = env.troposphere(0)
        assert(math.abs(trop.temperature_k - 288.15) < 1e-6)
        assert(math.abs(trop.pressure_pa - 101325.0) < 1e-3)
        assert(trop.density_kg_m3 > 1.2 and trop.density_kg_m3 < 1.3)
        assert(trop.speed_of_sound_m_s > 330 and trop.speed_of_sound_m_s < 350)

        local orbit = env.near_earth_orbit({
            perigee_altitude_km = 400,
            apogee_altitude_km = 420,
            inclination_deg = 51.6,
            ascending_node_deg = 30,
            argument_of_perigee_deg = 15,
            mean_anomaly_deg = 0,
        }, 600)
        assert(orbit.altitude_km >= 399.9 and orbit.altitude_km <= 420.1)
        assert(orbit.period_s > 5400 and orbit.period_s < 5700)
        assert(type(orbit.position_km.x) == "number")
        assert(type(orbit.velocity_km_s.z) == "number")

        local ok_bad = pcall(env.ionosphere, 10, 0)
        assert(not ok_bad)
        return true
    )lua" );
    REQUIRE( result.valid() );
    CHECK( result.get<bool>() );
}

#endif
