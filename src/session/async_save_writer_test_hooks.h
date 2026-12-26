#pragma once
#ifndef CATA_SRC_SESSION_ASYNC_SAVE_WRITER_TEST_HOOKS_H
#define CATA_SRC_SESSION_ASYNC_SAVE_WRITER_TEST_HOOKS_H

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include "session/async_save_writer_backend.h"
#include "sim/session/save_writer_port.h"

namespace ccb::session
{

/** Create an isolated L2 async save writer (primarily for standalone/integration tests). */
std::shared_ptr<ccb::domains::savegame::ISaveWriterPort> make_async_save_writer(
    std::size_t max_pending_bytes = ccb::domains::savegame::kDefaultMaxPendingSaveBytes );

/** Test-only synchronization and fault-injection hooks (never exposed on L1 ISaveWriterPort). */
void pause_async_save_writer_for_test( ccb::domains::savegame::ISaveWriterPort &writer );
void resume_async_save_writer_for_test( ccb::domains::savegame::ISaveWriterPort &writer );

void set_async_save_failure_injector_for_test(
    ccb::domains::savegame::ISaveWriterPort &writer,
    std::function<std::string( const std::filesystem::path & )> injector );

void set_async_save_before_rename_hook_for_test(
    ccb::domains::savegame::ISaveWriterPort &writer,
    std::function<void( const std::filesystem::path &, const std::filesystem::path & )> hook );

} // namespace ccb::session

#endif // CATA_SRC_SESSION_ASYNC_SAVE_WRITER_TEST_HOOKS_H
