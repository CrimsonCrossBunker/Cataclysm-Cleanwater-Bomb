#include <memory>

#include "domains/dialogue/talker_topic.h"

std::vector<std::string> talker_topic_const::get_topics( bool ) const
{
    return topics;
}

std::unique_ptr<talker> talker::create( const std::vector<std::string> &topics )
{
    return std::make_unique<talker_topic>( topics );
}
