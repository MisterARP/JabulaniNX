# Compilar

## Requisitos

**PC (banco de pruebas, Windows)**
- CMake ≥ 3.25, Ninja, LLVM clang
- Visual Studio Build Tools (SDK de Windows y bibliotecas de MSVC, que clang usa en Windows)
- Python 3.10+
- Vulkan SDK (para el runtime de la base en PC)

**Switch**
- [devkitPro](https://devkitpro.org/wiki/Getting_Started) con `switch-dev` (devkitA64, libnx, switch-tools) y `deko3d`
- Variable de entorno `DEVKITPRO` (en Windows, el instalador la define; en MSYS2 suele ser `/opt/devkitpro`)

## Submódulos

```sh
git submodule update --init third_party/renut_nx_ultimate_base third_party/devkitnx
```

`reference/*` y `third_party/ffmpeg` no se bajan por defecto (`update = none`).

## PC

```sh
cmake --preset pc-debug
cmake --build --preset pc-debug
./build/pc-debug/jabulaninx
```

Opciones útiles: `-DJNX_GAME_DIR="D:/PROYECTO Sudafrica 2010/extraido"`.

## Switch

```sh
cmake --preset switch-release
cmake --build --preset switch-release
# Resultado: build/switch-release/jabulaninx.nro
```

Sin Windows ni devkitPro instalado, con Docker:

```sh
docker run --rm -v "$PWD:/src" -w /src devkitpro/devkita64 \
  bash -c "cmake --preset switch-release && cmake --build --preset switch-release"
```

## Codegen

El código recompilado va a `generated/` (ignorado). El flujo es el de la base (`third_party/renut_nx_ultimate_base/docs/building.md`) con los manifiestos de `config/codegen/`. Se conecta al CMake en el hito 2 con `-DJNX_USE_RENUT_BASE=ON`.
