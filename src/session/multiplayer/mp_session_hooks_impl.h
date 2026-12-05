#pragma once
#ifndef CATA_SRC_SESSION_MULTIPLAYER_MP_SESSION_HOOKS_IMPL_H
#define CATA_SRC_SESSION_MULTIPLAYER_MP_SESSION_HOOKS_IMPL_H

#include <memory>

namespace ccb::sim::session
{
class IMpSessionHooks;
} // namespace ccb::sim::session

namespace ccb::session::mp
{

std::unique_ptr<ccb::sim::session::IMpSessionHooks> create_mp_session_hooks();

} // namespace ccb::session::mp

#endif // CATA_SRC_SESSION_MULTIPLAYER_MP_SESSION_HOOKS_IMPL_H
