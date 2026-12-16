# JabulaniNX

Port nativo de **2010 FIFA World Cup South Africa** (Xbox 360) a **Nintendo Switch** por recompilación estática: el código PowerPC del juego se traduce a C++ y se compila para los A57 de la Switch, sin emulación.

**Objetivo:** 30 FPS como en Xbox 360 pero más estables (frame time ≤ 33,3 ms), con los relojes de fábrica de la Switch (sin overclock), sin fallos gráficos ni cortes de audio.

> [!IMPORTANT]
> Este repositorio **no contiene ningún archivo del juego** ni código generado a partir de él. Para compilar necesitas tu propia copia legal del disco. El `.gitignore` bloquea ISO, XEX, recursos extraídos y la salida del codegen; no lo saltes.

## Estado

| Hito | Estado |
| --- | --- |
| 0. Base del repositorio (estructura, CMake PC/Switch, submódulos) | ✅ |
| 1. Codegen limpio | ⏳ en curso |
| 2–9 | pendiente |

## Datos del juego

| | |
| --- | --- |
| XDK | 2.0.9328 (QFE 9), el mismo que Skate 3 |
| `default.xex` | Lanzador: carga la DLL con `XexLoadImage` |
| `fifadllzf.xex` | Todo el juego (D3D, IA, físicas, audio) |
| Vídeos | VP6, 720p30 (contenedor EA) |
| Audio | XMA, 5.1 |

Hay que recompilar **dos módulos**, como `default.xex` + `EAWebkit.xex` en skate3recomp-nx.

## Hoja de ruta

Cada hito se cierra con una prueba concreta y **un commit por hito**, para poder volver atrás. Detalle y criterios de salida en [docs/hoja-de-ruta.md](docs/hoja-de-ruta.md).

1. **Codegen limpio:** `default.xex` y `fifadllzf.xex` recompilados sin funciones sin resolver.
2. **Arranque en PC:** llega al menú. En PC se depura mucho más rápido que en Switch.
3. **Partido jugable en PC:** gráficos, audio y entrada correctos. Aquí se cazan casi todos los bugs.
4. **Arranque en Switch:** mismo código con libnx, primero sin gráficos finos.
5. **Renderer nativo:** deko3d (reNut), shaders precompilados: cero tirones por compilación.
6. **Audio:** XMA decodificado a PCM en un hilo propio con buffer amplio.
7. **Vídeos con FFmpeg:** convertidos por adelantado a un formato ligero.
8. **30 FPS estables sin overclock:** perfilar, funciones calientes nativas (NEON) y reparto en los 3 núcleos.
9. **Pulido:** dock/portátil, guardado, controles, suspensión.

## Estructura

| Carpeta | Contenido |
| --- | --- |
| `src/` | Código propio del port: host, capa de plataforma (`platform/pc`, `platform/switch`) y, más adelante, hooks y funciones nativas del juego |
| `config/codegen/` | Plantillas de los manifiestos del codegen (`*.toml.in`), una por módulo |
| `cmake/` | Módulos CMake (empaquetado NRO) |
| `tools/` | Scripts propios: extracción, conversión de vídeos, tablero de pruebas |
| `docs/` | Hoja de ruta, compilación, notas técnicas |
| `game/` | Tu copia del juego (ignorada por git) |
| `generated/` | Salida del codegen (ignorada por git) |
| `third_party/` | Dependencias que se compilan (submódulos) |
| `reference/` | Ports de referencia, solo lectura (submódulos con `update = none`) |

## Dependencias

| Submódulo | Uso |
| --- | --- |
| [renut_nx_ultimate_base](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_base) | **Base técnica**: SDK ReXGlue con capa Horizon, codegen, renderer reNut sobre deko3d, XenosRecomp adaptado, herramientas |
| [devkitnx](https://github.com/tbittech/devkitnx) | Pruebas automáticas en la Switch real: envío por nxlink, replay de inputs, CSV de frame time |
| [FFmpeg](https://github.com/FFmpeg/FFmpeg) | Vídeos VP6 (solo demuxer `ea` y decoders necesarios). Hito 7 |
| [skate3recomp-nx](https://github.com/ChanseyIsTheBest/skate3recomp-nx) | Referencia: mismo XDK, también EA y con un segundo XEX. Sin LICENSE: solo método, no se copia código |
| [nfsmw-nx](https://github.com/StevensND/nfsmw-nx) | Referencia principal del lado Switch (memoria, hilos, excepciones). Plan B de renderer: Vulkan/NVK |
| [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) | Referencia del traductor de shaders original (la base trae su versión adaptada) |
| [deko3d](https://github.com/devkitPro/deko3d), [libnx](https://github.com/switchbrew/libnx) | Solo lectura; para compilar se usan los paquetes de devkitPro |

```sh
git clone --recurse-submodules https://github.com/MisterARP/JabulaniNX.git
# o, si ya lo clonaste:
git submodule update --init third_party/renut_nx_ultimate_base third_party/devkitnx
```

## Compilar

Resumen (detalle en [docs/compilar.md](docs/compilar.md)):

```sh
# PC (banco de pruebas): clang + Ninja
cmake --preset pc-debug
cmake --build --preset pc-debug

# Switch: devkitA64 + libnx (DEVKITPRO definido)
cmake --preset switch-release
cmake --build --preset switch-release   # -> build/switch-release/jabulaninx.nro
```

## Pruebas en Switch

Con devkitnx: el `.nro` se manda por WiFi, se reproduce un partido grabado y se mide el tiempo de cada cuadro. El objetivo se mide en **frame time** (picos ≤ 33,3 ms), no en FPS promedio: los tirones están en los picos.

## Licencia

Pendiente de elegir. Ten en cuenta que cada submódulo conserva su propia licencia.
