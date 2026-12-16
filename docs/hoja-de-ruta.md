# Hoja de ruta

Un hito a la vez. Cada uno termina con una **prueba de salida** concreta y un commit (o PR) propio. Si un hito rompe algo, se vuelve al commit del anterior.

| # | Hito | Prueba de salida |
| --- | --- | --- |
| 0 | Base del repo | El esqueleto compila en PC y genera un `.nro` con devkitA64 (CI verde). |
| 1 | Codegen limpio | `default.xex` y `fifadllzf.xex` recompilados; 0 funciones sin resolver, huecos y jump tables declarados en los manifiestos. |
| 2 | Arranque en PC | Llega al menú principal en el PC, sin asserts ni excepciones en el log. |
| 3 | Partido jugable en PC | Un partido completo con gráficos, audio y mando correctos. Se graba como partido de regresión. |
| 4 | Arranque en Switch | El mismo código con libnx llega al menú en la consola (GPU emulada o mínima). |
| 5 | Renderer nativo | reNut/deko3d con los hooks D3D de la build 9328; caché DKSH precompilada, 0 compilaciones de shaders durante el juego. |
| 6 | Audio | XMA → PCM en hilo propio con buffer amplio; 0 cortes en el partido de regresión. |
| 7 | Vídeos | VP6 convertidos por adelantado con FFmpeg (o decodificados con un FFmpeg mínimo); reproducción sin saltos. |
| 8 | 30 FPS sin overclock | Partido de regresión en la consola: frame time p99 ≤ 33,3 ms en portátil y dock con relojes de fábrica. |
| 9 | Pulido | Dock/portátil, guardado, controles, suspensión y reanudación sin fallos. |

## Reglas de trabajo

- **Tablero de pruebas fijo:** el mismo partido grabado (replay de inputs de devkitnx) en cada build, con CSV de frame time para comparar con la anterior.
- **Objetivo de frame time, no de FPS:** 33,3 ms máximo por cuadro.
- **Resolución dinámica** en portátil si hace falta, antes que tocar relojes.
- **PC primero:** todo bug que se pueda reproducir en PC se arregla en PC.
- **Nada de material del juego en git:** ni XEX, ni recursos, ni código generado.

## Riesgos conocidos

- La base reNut se escribió para XDK 2.0.5632; los offsets del dispositivo D3D y las firmas del XDK 2.0.9328 hay que sacarlos (Skate 3 y otros ports de la misma build sirven de guía).
- CPU: 3 A57 a 1020 MHz frente a los 3 núcleos / 6 hilos del Xenon. El hito 8 es el más largo.
