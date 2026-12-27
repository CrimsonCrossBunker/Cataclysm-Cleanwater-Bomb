#pragma once
#ifndef CATA_SRC_SESSION_DEDICATED_SERVER_RUNNER_H
#define CATA_SRC_SESSION_DEDICATED_SERVER_RUNNER_H

namespace ccb::session
{

struct DedicatedServerOptions;

int run_dedicated_server( const DedicatedServerOptions &opts );
int run_dedicated_server_cli( int argc, char **argv );

} // namespace ccb::session

#endif // CATA_SRC_SESSION_DEDICATED_SERVER_RUNNER_H
