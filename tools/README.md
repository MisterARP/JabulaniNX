# tools/

The port's own scripts (Python 3.10+, no dependencies unless stated):

| Script | What it does |
| --- | --- |
| `extract_iso.ps1` | Extracts your ISO into `game/` with extract-xiso and runs `xex_check.py` on it |
| `codegen.bat` | Runs the code generator on `config/codegen/jabulani_manifest.toml` and prints its errors and summary |
| `analysis/` | Static checks on the unpacked images: instruction coverage, imports, BIG archives, extents for override entries (see its README) |
| `debug/` | crashcatch (why the PC build ended) and stackdump (where a frozen PC build waits) |
| `xex_check.py` | Reads the XEX2 headers (no decryption) and checks PE name, load base, image size, Title ID `454108E4` and XDK 9328 for both modules |

Planned: VP6 video conversion with FFmpeg, and the test bench (run the recorded match and compare frame times with the previous build, with devkitnx).

Generic tools (xex_info, XDK signatures, call censuses, DKSH shader cache) are used from `third_party/renut_nx_ultimate_base/tools/` and are not copied here.
