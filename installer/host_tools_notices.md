# JabulaniNX build tools

These programs run on your PC while the installer builds the port. They contain nothing from the game. JabulaniNX's
`host-tools` workflow builds them from public sources.

| Program | Source | License |
|---|---|---|
| `rexglue.exe`, `rexruntime.dll` | [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) as included in [renut_nx_ultimate_base](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_base) `14672d4`, with `patches/renut_base` | BSD-3-Clause, and the licenses of its libraries (the base's `THIRD_PARTY_NOTICES.md`) |
| `XenosRecomp.exe` | [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) as included in the base | MIT |
| `dxc.exe`, `dxcompiler.dll` | [DirectX Shader Compiler](https://github.com/microsoft/DirectXShaderCompiler) v1.9.2609, by Microsoft | NCSA, MIT and Apache-2.0 |
| `spirv-cross.exe` | [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross) | Apache-2.0 |
| `uam.exe` | [uam](https://github.com/devkitPro/uam) as included in the base | zlib, MIT, MPL-2.0 |
| `msvcp140*.dll`, `vcruntime140*.dll` | Microsoft Visual C++ runtime, unmodified | Microsoft's redistributable terms |
