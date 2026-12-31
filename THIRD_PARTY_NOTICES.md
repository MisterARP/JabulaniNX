# Third-party notices

JabulaniNX's own code is GPL-3.0 (`LICENSE`). It builds on these projects; each keeps its own license.

| Project | Used for | License |
|---|---|---|
| [renut_nx_ultimate_base](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_base) by ChanseyIsTheBest (submodule; `patches/renut_base` changes it) | Switch runtime, code generator, renderer, tools | GPL-3.0; its `sdk/` BSD-3-Clause; its shader translator MIT. Its own `THIRD_PARTY_NOTICES.md` lists everything it includes |
| [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) by Tom Clay, with portions from [Xenia](https://xenia.jp) (inside the base) | Runtime and code generator | BSD-3-Clause |
| [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) by hedge-dev (inside the base) | Shader translation | MIT |
| [reNut](https://github.com/masterspike52/reNut) by reNut and masterspike52 (inside the base) | Direct3D-level renderer | Used through the base; see its notices |
| [FFmpeg](https://ffmpeg.org) (inside the base; `0005-ffmpeg-vp6.patch` adds the VP6 decoder to the build) | XMA audio and VP6 movies | LGPL-2.1-or-later |
| [devkitnx](https://github.com/tbittech/devkitnx) (submodule) | Tests on the console | MIT |
| [libnx](https://github.com/switchbrew/libnx), [deko3d](https://github.com/devkitPro/deko3d), devkitA64 ([devkitPro](https://devkitpro.org)) | Switch libraries and compiler, installed by each user | ISC, zlib, GPL with the GCC runtime exception |
| [Londrina Solid](https://github.com/marcelommp/Londrina-Typeface) and Istok Web by Andrey V. Panov, their Latin part (`web/fonts`) | The installer page's type | SIL Open Font License 1.1 (`web/fonts/OFL-*.txt`) |

`src/app/jnx_pgo.cpp` and `tools/pgo/` come from the base's own files (GPL-3.0).

2010 FIFA World Cup South Africa is the property of its owners. Nothing from it is in this repository.
