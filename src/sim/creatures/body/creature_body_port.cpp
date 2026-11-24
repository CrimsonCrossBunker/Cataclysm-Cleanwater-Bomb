#include "sim/creatures/body/creature_body_port.h"

#include <algorithm>

namespace ccb::sim::body
{

float compute_capability_factor(
    const std::vector<body_part_state> &parts,
    const body_part_tag tag ) noexcept
{
    float weighted_sum = 0.0f;
    float total_weight = 0.0f;

    for( const body_part_state &part : parts ) {
        if( part.tag != tag || part.hp_max <= 0 || !( part.weight > 0.0f ) ) {
            continue;
        }
        const float raw_ratio =
            static_cast<float>( part.hp ) / static_cast<float>( part.hp_max );
        const float clamped_ratio = std::clamp( raw_ratio, 0.0f, 1.0f );
        weighted_sum += clamped_ratio * part.weight;
        total_weight += part.weight;
    }

    if( !( total_weight > 0.0f ) ) {
        return 1.0f;
    }

    return std::clamp( weighted_sum / total_weight, 0.0f, 1.0f );
}

} // namespace ccb::sim::body
