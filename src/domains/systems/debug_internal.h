#pragma once
#ifndef CATA_SRC_DEBUG_INTERNAL_H
#define CATA_SRC_DEBUG_INTERNAL_H

#include <fstream> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <string> // IWYU pragma: export

namespace ccb::internal::debug_split
{

struct PathInfoState;
struct DebugLoggerState;
struct DebugMessagesState;
struct DebugBacktraceState;

struct DebugProcessState {
    DebugProcessState();
    ~DebugProcessState();
    DebugProcessState( const DebugProcessState & ) = delete;
    DebugProcessState &operator=( const DebugProcessState & ) = delete;

    std::shared_ptr<PathInfoState> path_info;
    std::shared_ptr<DebugLoggerState> logger;
    std::shared_ptr<DebugMessagesState> messages;
    std::shared_ptr<DebugBacktraceState> backtrace;
};

DebugProcessState &process_state();

bool record_or_fold_debugmsg( const char *filename, const char *line, const char *funcname,
                              const std::string &contextual_text );
void refresh_repetition_timer();

} // namespace ccb::internal::debug_split

#endif // CATA_SRC_DEBUG_INTERNAL_H
