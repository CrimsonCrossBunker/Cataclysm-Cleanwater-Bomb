#pragma once
#ifndef CCB_SIM_ITEMS_ITEM_FINALIZE_PIPELINE_H
#define CCB_SIM_ITEMS_ITEM_FINALIZE_PIPELINE_H

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace ccb::sim::items
{

using ItemStageFn = std::function<void( void * )>;

struct ItemPipelineStage {
    std::string name;
    ItemStageFn run;
};

/**
 * Pure L1 ordered stage runner for item finalization and validation pipelines.
 * Keeps stage ordering explicit, inspectable, and independently testable.
 */
class ItemFinalizePipeline
{
    public:
        void add_stage( std::string name, ItemStageFn fn );
        void run_all( void *ctx ) const;

        size_t stage_count() const {
            return stages_.size();
        }
        std::vector<std::string> stage_names() const;

    private:
        std::vector<ItemPipelineStage> stages_;
};

} // namespace ccb::sim::items

#endif // CCB_SIM_ITEMS_ITEM_FINALIZE_PIPELINE_H
