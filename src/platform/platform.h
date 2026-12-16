// Minimal platform layer. What differs between PC and Switch lives behind
// this interface; the recompiled game code never calls it directly.
#pragma once

#include <cstdint>

namespace jnx::platform {

// Initializes the platform (console, sockets/nxlink, paths). Returns false on failure.
bool init(int argc, char** argv);

// true while the application should keep running (appletMainLoop on Switch).
bool running();

// Frame begin/end markers for frame time measurement (target: <= 33.3 ms).
void frame_begin();
void frame_end();

// Checkpoint reached (reported to devkitnx as an [AT] mark on Switch).
void mark(const char* name);

// Monotonic time in microseconds.
std::uint64_t now_us();

void shutdown();

const char* name();

} // namespace jnx::platform
