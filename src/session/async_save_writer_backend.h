#pragma once
#ifndef CATA_SRC_SESSION_ASYNC_SAVE_WRITER_BACKEND_H
#define CATA_SRC_SESSION_ASYNC_SAVE_WRITER_BACKEND_H

namespace ccb::session
{

/** Ensure the L2 async save writer backend is registered with the L1 port registry. */
void ensure_async_save_writer_backend_registered() noexcept;

} // namespace ccb::session

#endif // CATA_SRC_SESSION_ASYNC_SAVE_WRITER_BACKEND_H
