#include <cassert>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/handles.h"
#include "protocol/inspect_schema.h"
#include "sim/inspect/inspector.h"

namespace
{

class fake_inspect_backend final : public ccb::sim::inspect_target_iface
{
    public:
        void add_snapshot( ccb::protocol::inspect_snapshot snapshot ) {
            snapshots_.push_back( std::move( snapshot ) );
        }

        void set_fail_apply( const bool fail ) noexcept {
            fail_apply_ = fail;
        }

        bool inspect_target( const ccb::protocol::world_target &target,
                             ccb::protocol::inspect_snapshot &out_snapshot,
                             std::string &out_error ) const override {
            for( const ccb::protocol::inspect_snapshot &snap : snapshots_ ) {
                if( snap.target == target ) {
                    out_snapshot = snap;
                    return true;
                }
            }
            out_error = "Target not found";
            return false;
        }

        bool apply_patch( const ccb::protocol::world_target &target,
                          const ccb::protocol::property_patch &patch,
                          ccb::protocol::property_value &out_previous_value,
                          std::string &out_error ) override {
            if( fail_apply_ ) {
                out_error = "Injected apply failure";
                return false;
            }
            for( ccb::protocol::inspect_snapshot &snap : snapshots_ ) {
                if( snap.target == target ) {
                    for( ccb::protocol::property_field &field : snap.fields ) {
                        if( field.key == patch.key ) {
                            if( field.read_only ) {
                                out_error = "Read-only field";
                                return false;
                            }
                            out_previous_value = field.value;
                            field.value = patch.value;
                            return true;
                        }
                    }
                    out_error = "Unknown key";
                    return false;
                }
            }
            out_error = "Target not found";
            return false;
        }

    private:
        std::vector<ccb::protocol::inspect_snapshot> snapshots_;
        bool fail_apply_ = false;
};

ccb::protocol::inspect_snapshot make_sample_snapshot( const ccb::protocol::world_target &target )
{
    return ccb::protocol::inspect_snapshot{
        target,
        "mon_zombie",
        "Zombie",
        {
            { "alive", "Alive", "status", true, false },
            { "hp", "Hit Points", "stats", std::int64_t{ 80 }, false },
            { "speed_mult", "Speed Multiplier", "stats", 1.25, false },
            { "label", "Custom Label", "meta", std::string( "shambler" ), false },
            { "pos", "Position", "spatial", ccb::protocol::world_coord{ 5, 10, 0 }, false },
            { "uuid", "Entity UUID", "meta", std::int64_t{ 999 }, true }
        }
    };
}

const ccb::protocol::property_field &find_field( const ccb::protocol::inspect_snapshot &snap,
        const std::string &key )
{
    for( const ccb::protocol::property_field &field : snap.fields ) {
        if( field.key == key ) {
            return field;
        }
    }
    assert( false && "Expected field key in snapshot" );
    return snap.fields.front();
}

void test_read_snapshot()
{
    fake_inspect_backend backend;
    const ccb::protocol::world_target zombie_target{
        ccb::protocol::entity_handle{ ccb::protocol::entity_kind::monster, 42, 1 }
    };
    const ccb::protocol::world_target missing_target{
        ccb::protocol::entity_handle{ ccb::protocol::entity_kind::monster, 404, 1 }
    };
    backend.add_snapshot( make_sample_snapshot( zombie_target ) );

    const ccb::sim::inspect_engine engine;
    ccb::protocol::inspect_snapshot snap;
    const ccb::core::status ok_status = engine.read_snapshot( backend, zombie_target, snap );
    assert( ok_status.ok() );
    assert( snap.type_id == "mon_zombie" );
    assert( snap.display_name == "Zombie" );
    assert( snap.fields.size() == 6 );
    assert( std::get<std::int64_t>( find_field( snap, "hp" ).value ) == 80 );

    ccb::protocol::inspect_snapshot missing_snap;
    const ccb::core::status err_status =
        engine.read_snapshot( backend, missing_target, missing_snap );
    assert( !err_status.ok() );
    assert( err_status.code == ccb::core::status_code::not_found );
}

void test_typed_patch_and_inverse_restore()
{
    fake_inspect_backend backend;
    const ccb::protocol::world_target target{
        ccb::protocol::actor_handle{ 7 }
    };
    const ccb::protocol::inspect_snapshot original = make_sample_snapshot( target );
    backend.add_snapshot( original );

    const ccb::sim::inspect_engine engine;
    const ccb::sim::inspect_apply_result res = engine.apply_typed_patch(
            backend,
            target,
            ccb::protocol::property_patch{ "hp", std::int64_t{ 120 } } );
    assert( res.status.ok() );
    assert( res.inverse.has_value() );
    assert( res.inverse->key == "hp" );
    assert( std::get<std::int64_t>( res.inverse->value ) == 80 );

    ccb::protocol::inspect_snapshot mutated;
    const ccb::core::status read_mutated = engine.read_snapshot( backend, target, mutated );
    assert( read_mutated.ok() );
    assert( std::get<std::int64_t>( find_field( mutated, "hp" ).value ) == 120 );

    // Type mismatch must be rejected without changing stored value.
    const ccb::sim::inspect_apply_result mismatch = engine.apply_typed_patch(
            backend,
            target,
            ccb::protocol::property_patch{ "hp", std::string( "120" ) } );
    assert( !mismatch.status.ok() );
    assert( mismatch.status.code == ccb::core::status_code::invalid_argument );
    assert( !mismatch.inverse.has_value() );

    // Applying inverse restores exact original state.
    const ccb::sim::inspect_apply_result undo_res =
        engine.apply_typed_patch( backend, target, *res.inverse );
    assert( undo_res.status.ok() );
    assert( undo_res.inverse.has_value() );
    assert( std::get<std::int64_t>( undo_res.inverse->value ) == 120 );

    ccb::protocol::inspect_snapshot restored;
    const ccb::core::status read_restored = engine.read_snapshot( backend, target, restored );
    assert( read_restored.ok() );
    assert( restored.fields.size() == original.fields.size() );
    for( std::size_t i = 0; i < original.fields.size(); ++i ) {
        assert( restored.fields[i].key == original.fields[i].key );
        assert( restored.fields[i].value == original.fields[i].value );
    }
}

void test_string_coercion_all_types()
{
    fake_inspect_backend backend;
    const ccb::protocol::world_target target{ ccb::protocol::world_coord{ 1, 2, 0 } };
    const ccb::protocol::inspect_snapshot original = make_sample_snapshot( target );
    backend.add_snapshot( original );

    const ccb::sim::inspect_engine engine;
    std::vector<ccb::protocol::property_patch> inverses;

    // 1. bool variants (case-insensitive)
    {
        const auto r1 = engine.apply_string_edit( backend, target, "alive", "FALSE" );
        assert( r1.status.ok() );
        assert( r1.inverse.has_value() );
        assert( std::get<bool>( r1.inverse->value ) );
        inverses.push_back( *r1.inverse );

        const auto r2 = engine.apply_string_edit( backend, target, "alive", "Yes" );
        assert( r2.status.ok() );
        const auto r3 = engine.apply_string_edit( backend, target, "alive", "0" );
        assert( r3.status.ok() );
        const auto r4 = engine.apply_string_edit( backend, target, "alive", "1" );
        assert( r4.status.ok() );
        const auto r5 = engine.apply_string_edit( backend, target, "alive", "True" );
        assert( r5.status.ok() );
        const auto r6 = engine.apply_string_edit( backend, target, "alive", "no" );
        assert( r6.status.ok() );
    }

    // 2. int64_t
    {
        const auto r = engine.apply_string_edit( backend, target, "hp", "-42" );
        assert( r.status.ok() );
        assert( r.inverse.has_value() );
        assert( std::get<std::int64_t>( r.inverse->value ) == 80 );
        inverses.push_back( *r.inverse );
    }

    // 3. double
    {
        const auto r = engine.apply_string_edit( backend, target, "speed_mult", "2.75" );
        assert( r.status.ok() );
        assert( r.inverse.has_value() );
        assert( std::fabs( std::get<double>( r.inverse->value ) - 1.25 ) < 1e-9 );
        inverses.push_back( *r.inverse );
    }

    // 4. std::string (verbatim, preserving spaces and allowing empty)
    {
        const auto r = engine.apply_string_edit( backend, target, "label", "  brute  " );
        assert( r.status.ok() );
        assert( r.inverse.has_value() );
        assert( std::get<std::string>( r.inverse->value ) == "shambler" );
        inverses.push_back( *r.inverse );
    }

    // 5. world_coord ("x,y,z", "(x,y,z)", "x y z")
    {
        const auto r1 = engine.apply_string_edit( backend, target, "pos", "12,-4,1" );
        assert( r1.status.ok() );
        assert( r1.inverse.has_value() );
        assert( std::get<ccb::protocol::world_coord>( r1.inverse->value ) ==
                ( ccb::protocol::world_coord{ 5, 10, 0 } ) );
        inverses.push_back( *r1.inverse );

        const auto r2 = engine.apply_string_edit( backend, target, "pos", "( 30, -5, 2 )" );
        assert( r2.status.ok() );
        const auto r3 = engine.apply_string_edit( backend, target, "pos", "100 200 -3" );
        assert( r3.status.ok() );
    }

    ccb::protocol::inspect_snapshot edited;
    const ccb::core::status read_edited = engine.read_snapshot( backend, target, edited );
    assert( read_edited.ok() );
    assert( !std::get<bool>( find_field( edited, "alive" ).value ) );
    assert( std::get<std::int64_t>( find_field( edited, "hp" ).value ) == -42 );
    assert( std::fabs( std::get<double>( find_field( edited, "speed_mult" ).value ) - 2.75 ) <
            1e-9 );
    assert( std::get<std::string>( find_field( edited, "label" ).value ) == "  brute  " );
    assert( std::get<ccb::protocol::world_coord>( find_field( edited, "pos" ).value ) ==
            ( ccb::protocol::world_coord{ 100, 200, -3 } ) );

    // Apply all recorded inverses to restore original snapshot.
    for( const ccb::protocol::property_patch &inv : inverses ) {
        const auto undo = engine.apply_typed_patch( backend, target, inv );
        assert( undo.status.ok() );
    }
    ccb::protocol::inspect_snapshot restored;
    const ccb::core::status read_restored = engine.read_snapshot( backend, target, restored );
    assert( read_restored.ok() );
    for( std::size_t i = 0; i < original.fields.size(); ++i ) {
        assert( restored.fields[i].value == original.fields[i].value );
    }
}

void test_invalid_coercion_and_rejections()
{
    fake_inspect_backend backend;
    const ccb::protocol::world_target target{
        ccb::protocol::entity_handle{ ccb::protocol::entity_kind::monster, 9, 2 }
    };
    const ccb::protocol::inspect_snapshot original = make_sample_snapshot( target );
    backend.add_snapshot( original );

    const ccb::sim::inspect_engine engine;

    const std::pair<std::string, std::string> invalid_edits[] = {
        { "alive", "maybe" },
        { "alive", "" },
        { "hp", "42abc" },
        { "hp", "12.5" },
        { "hp", "" },
        { "hp", "999999999999999999999999999" },
        { "speed_mult", "nan" },
        { "speed_mult", "inf" },
        { "speed_mult", "1e500" },
        { "speed_mult", "1.5px" },
        { "speed_mult", "" },
        { "pos", "1,2" },
        { "pos", "1,2,3,4" },
        { "pos", "1,2,3," },
        { "pos", "(1,2,3" },
        { "pos", "1,2,abc" },
        { "pos", "1 2" }
    };

    for( const auto &item : invalid_edits ) {
        const auto res = engine.apply_string_edit( backend, target, item.first, item.second );
        assert( !res.status.ok() );
        assert( res.status.code == ccb::core::status_code::invalid_argument );
        assert( !res.inverse.has_value() );
    }

    // Unknown key rejection (both typed and string).
    const auto unknown_str = engine.apply_string_edit( backend, target, "missing_key", "1" );
    assert( !unknown_str.status.ok() );
    assert( unknown_str.status.code == ccb::core::status_code::not_found );
    assert( !unknown_str.inverse.has_value() );

    const auto unknown_typed = engine.apply_typed_patch(
                                   backend,
                                   target,
                                   ccb::protocol::property_patch{ "missing_key", std::int64_t{ 1 } } );
    assert( !unknown_typed.status.ok() );
    assert( unknown_typed.status.code == ccb::core::status_code::not_found );
    assert( !unknown_typed.inverse.has_value() );

    // Read-only rejection (both typed and string).
    const auto ro_str = engine.apply_string_edit( backend, target, "uuid", "123" );
    assert( !ro_str.status.ok() );
    assert( ro_str.status.code == ccb::core::status_code::precondition_failed );
    assert( !ro_str.inverse.has_value() );

    const auto ro_typed = engine.apply_typed_patch(
                              backend,
                              target,
                              ccb::protocol::property_patch{ "uuid", std::int64_t{ 123 } } );
    assert( !ro_typed.status.ok() );
    assert( ro_typed.status.code == ccb::core::status_code::precondition_failed );
    assert( !ro_typed.inverse.has_value() );

    // Backend failure propagation.
    backend.set_fail_apply( true );
    const auto backend_fail = engine.apply_string_edit( backend, target, "hp", "50" );
    assert( !backend_fail.status.ok() );
    assert( backend_fail.status.code == ccb::core::status_code::precondition_failed );
    assert( !backend_fail.inverse.has_value() );
    backend.set_fail_apply( false );

    // Original snapshot must remain completely untouched after all failed attempts.
    ccb::protocol::inspect_snapshot after;
    const ccb::core::status read_after = engine.read_snapshot( backend, target, after );
    assert( read_after.ok() );
    for( std::size_t i = 0; i < original.fields.size(); ++i ) {
        assert( after.fields[i].value == original.fields[i].value );
    }
}

} // namespace

int main()
{
    test_read_snapshot();
    test_typed_patch_and_inverse_restore();
    test_string_coercion_all_types();
    test_invalid_coercion_and_rejections();
    return 0;
}
