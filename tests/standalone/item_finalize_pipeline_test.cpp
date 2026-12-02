#include "sim/items/item_finalize_pipeline.h"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using ccb::sim::items::ItemFinalizePipeline;

struct DummyItemCtx {
    std::vector<std::string> trace;
    int value = 0;
};

int main()
{
    ItemFinalizePipeline pipeline;
    pipeline.add_stage( "expand_coverage", []( void *raw ) {
        DummyItemCtx *ctx = static_cast<DummyItemCtx *>( raw );
        ctx->trace.push_back( "expand_coverage" );
        ctx->value += 10;
    } );
    pipeline.add_stage( "consolidate_portions", []( void *raw ) {
        DummyItemCtx *ctx = static_cast<DummyItemCtx *>( raw );
        ctx->trace.push_back( "consolidate_portions" );
        ctx->value *= 2;
    } );
    pipeline.add_stage( "validate_invariants", []( void *raw ) {
        DummyItemCtx *ctx = static_cast<DummyItemCtx *>( raw );
        ctx->trace.push_back( "validate_invariants" );
        ctx->value += 3;
    } );

    assert( pipeline.stage_count() == 3 );
    assert( pipeline.stage_names() == ( std::vector<std::string> {
        "expand_coverage", "consolidate_portions", "validate_invariants"
    } ) );

    DummyItemCtx ctx;
    pipeline.run_all( &ctx );
    assert( ctx.value == 23 );
    assert( ctx.trace == pipeline.stage_names() );

    std::cout << "item_finalize_pipeline_test: all assertions passed.\n";
    return 0;
}
