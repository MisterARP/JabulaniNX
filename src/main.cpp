// JabulaniNX - punto de entrada del host.
//
// Hito 0: arranca la plataforma, imprime la versión y sale. En el hito 2 este
// main carga default.xex recompilado, que a su vez enlaza fifadllzf.xex.

#include <cstdio>

#include "platform/platform.h"

int main(int argc, char** argv)
{
    if (!jnx::platform::init(argc, argv))
        return 1;

    std::printf("JabulaniNX %s (%s)\n", JNX_VERSION, jnx::platform::name());
    std::printf("Carpeta del juego: %s\n", JNX_GAME_DIR);

    jnx::platform::frame_begin();
    // TODO(hito 2): cargar el runtime y arrancar el módulo recompilado.
    jnx::platform::frame_end();
    jnx::platform::mark("host_ready");

    jnx::platform::shutdown();
    return 0;
}
