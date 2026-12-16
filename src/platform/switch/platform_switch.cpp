// Plataforma Nintendo Switch: libnx (+ devkitnx para pruebas en consola).
#include "platform/platform.h"

#include <cstdio>
#include <switch.h>

#if defined(JNX_HAVE_AUTOTEST)
#define AUTOTEST_IMPLEMENTATION
#include "autotest.h"
#endif

namespace jnx::platform {

bool init(int argc, char** argv)
{
#if defined(JNX_HAVE_AUTOTEST)
    at_init(argc, argv, 0); // sockets + nxlinkStdio + argumentos del runner
#else
    (void)argc;
    (void)argv;
    consoleInit(nullptr);
#endif
    return true;
}

bool running()
{
#if defined(JNX_HAVE_AUTOTEST)
    return appletMainLoop() && !at_should_quit();
#else
    return appletMainLoop();
#endif
}

std::uint64_t now_us() { return armTicksToNs(armGetSystemTick()) / 1000; }

void frame_begin()
{
#if defined(JNX_HAVE_AUTOTEST)
    at_frame_begin();
#endif
}

void frame_end()
{
#if defined(JNX_HAVE_AUTOTEST)
    at_frame_end();
#else
    consoleUpdate(nullptr);
#endif
}

void mark(const char* n)
{
#if defined(JNX_HAVE_AUTOTEST)
    at_mark(n);
#else
    std::printf("[mark] %s\n", n);
#endif
}

void shutdown()
{
#if defined(JNX_HAVE_AUTOTEST)
    at_shutdown();
#else
    consoleExit(nullptr);
#endif
}

const char* name() { return "Nintendo Switch"; }

} // namespace jnx::platform
