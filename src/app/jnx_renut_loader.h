// JabulaniNX: Renut's renderer table from the game DLL (jnx_renut_loader.cpp).
#pragma once

#include "renut/jnx_renut_exports.h"

// The table, or nullptr when the DLL has none (logged once).
const JnxRenutApi *JnxRenutApiGet();
// The table when Renut draws this session (banjo_renderer is not "emulated"), else nullptr.
const JnxRenutApi *JnxRenutActive();
