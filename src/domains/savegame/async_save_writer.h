#pragma once
#ifndef CATA_SRC_DOMAINS_SAVEGAME_ASYNC_SAVE_WRITER_H
#define CATA_SRC_DOMAINS_SAVEGAME_ASYNC_SAVE_WRITER_H

#include "sim/session/save_writer_port.h"

namespace ccb::domains::savegame
{

using async_save_writer = ISaveWriterPort;

inline async_save_writer *find_async_save_writer( ccb::sim::WorldRuntime *const wr )
{
    return find_save_writer( wr );
}

inline async_save_writer *get_async_save_writer_or_null( ccb::sim::WorldRuntime &wr )
{
    return get_save_writer_or_null( wr );
}

} // namespace ccb::domains::savegame

#endif // CATA_SRC_DOMAINS_SAVEGAME_ASYNC_SAVE_WRITER_H
