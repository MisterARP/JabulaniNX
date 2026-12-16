# tools/analysis/

Static checks on your own unpacked game images. Everything they read or write is game data and stays out of git
(`out/` is ignored).

| Tool | What it does |
| --- | --- |
| `xex_unpack.c` | Decrypts (retail key, AES-128-CBC) and decompresses (LZX, libmspack) a XEX2 into the image the console maps, the same steps as ReXGlue's `XexModule::ReadImageCompressed`. Build line in its header. The code generator also writes these images when `REXGLUE_DUMP_IMAGE` is set (`tools/codegen.bat`) |
| `insn_census.c` | Decodes every word of the image's code sections with the codegen's own binutils decoder and Xenon dialect; prints one line per instruction kind with its count |
| `insn_vs_codegen.py` | Compares that census with the codegen's builder table (`instruction_dispatch.cpp`): instructions it cannot translate |
| `imports_vs_sdk.py` | Lists the kernel and XAM imports of a XEX and classifies each against the SDK: implemented, stub or missing |
| `big_census.py`, `big_names.py` | Walk EA BIG4 archives (nested ones too): entry names, compression magic (`10fb` RefPack, `chunkzip`), shader containers in plain sight |
| `data_ptr_scan.py` | Code pointers stored in the module's data or built in its code (lis + addi/ori) that no generated function starts at and no .pdata function covers; `--toml` writes the `*_pointers.toml` override lines |
| `tail_extent.py` | For "target not in any function" errors of the code generator: each fragment's extent up to its first unconditional terminator, capped at the next `.pdata` start, as override lines |

Results on 2026-12-16 (edition 0.0.0.1): 100 % of the 5.09 M instructions have a builder, 0 imports missing
(35 stubs: online, Live UI, camera, IO devices), 542 shader containers (version 0x11) in
`data0.big/data/fifarna/shader.big` and `shaderboot.big` plus 15 in the launcher.
