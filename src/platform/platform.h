// Capa mínima de plataforma. Lo que cambia entre PC y Switch vive detrás de
// esta interfaz; el código recompilado del juego nunca la llama directamente.
#pragma once

#include <cstdint>

namespace jnx::platform {

// Inicializa la plataforma (consola, sockets/nxlink, rutas). Devuelve false si falla.
bool init(int argc, char** argv);

// true mientras la aplicación deba seguir corriendo (appletMainLoop en Switch).
bool running();

// Marca de inicio/fin de cuadro para medir frame time (objetivo: <= 33,3 ms).
void frame_begin();
void frame_end();

// Hito alcanzado (en Switch se reporta a devkitnx como [AT] mark).
void mark(const char* name);

// Tiempo monotónico en microsegundos.
std::uint64_t now_us();

void shutdown();

const char* name();

} // namespace jnx::platform
