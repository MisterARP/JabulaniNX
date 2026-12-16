// JabulaniNX - host entry point.
//
// Milestone 0: starts the platform, prints the version and exits. In milestone 2
// this main loads the recompiled default.xex, which in turn links fifadllzf.xex.

#include <cstdio>

#include "platform/platform.h"

int main(int argc, char** argv)
{
    if (!jnx::platform::init(argc, argv))
        return 1;

    std::printf("JabulaniNX %s (%s)\n", JNX_VERSION, jnx::platform::name());
    std::printf("Game folder: %s\n", JNX_GAME_DIR);

    jnx::platform::frame_begin();
    // TODO(milestone 2): load the runtime and start the recompiled module.
    jnx::platform::frame_end();
    jnx::platform::mark("host_ready");

    jnx::platform::shutdown();
    return 0;
}
