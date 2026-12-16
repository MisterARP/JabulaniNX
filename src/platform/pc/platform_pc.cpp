// Plataforma PC: banco de pruebas y depuración.
#include "platform/platform.h"

#include <chrono>
#include <cstdio>

namespace jnx::platform {

namespace {
std::uint64_t g_frame_start = 0;
}

bool init(int, char**) { return true; }
bool running() { return true; }

std::uint64_t now_us()
{
    using namespace std::chrono;
    return static_cast<std::uint64_t>(
        duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}

void frame_begin() { g_frame_start = now_us(); }

void frame_end()
{
    const std::uint64_t dt = now_us() - g_frame_start;
    if (dt > 33333)
        std::printf("[frame] pico: %.2f ms (> 33,3 ms)\n", dt / 1000.0);
}

void mark(const char* n) { std::printf("[mark] %s\n", n); }
void shutdown() {}
const char* name() { return "PC"; }

} // namespace jnx::platform
