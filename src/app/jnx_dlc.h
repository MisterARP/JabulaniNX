// JabulaniNX: the player's own DLC packages and squads file, from the "dlc" folder next to the executable.
#pragma once

namespace rex {
class Runtime;
}

namespace jnx::dlc {
// Before the game starts (OnPostSetup). Without the folder: returns at once, nothing is created or changed.
void Install(rex::Runtime* runtime);
}  // namespace jnx::dlc
