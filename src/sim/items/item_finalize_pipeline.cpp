#include "sim/items/item_finalize_pipeline.h"

#include <utility>

namespace ccb::sim::items
{

void ItemFinalizePipeline::add_stage( std::string name, ItemStageFn fn )
{
    stages_.push_back( ItemPipelineStage{ std::move( name ), std::move( fn ) } );
}

void ItemFinalizePipeline::run_all( void *ctx ) const
{
    for( const ItemPipelineStage &stage : stages_ ) {
        if( stage.run ) {
            stage.run( ctx );
        }
    }
}

std::vector<std::string> ItemFinalizePipeline::stage_names() const
{
    std::vector<std::string> names;
    names.reserve( stages_.size() );
    for( const ItemPipelineStage &stage : stages_ ) {
        names.push_back( stage.name );
    }
    return names;
}

} // namespace ccb::sim::items
