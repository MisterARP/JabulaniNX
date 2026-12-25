# config/codegen/

ReXGlue code generation configuration (reNut base format, SDK 0.10.0):

| File | Purpose |
| --- | --- |
| `jabulani_manifest.toml` | The manifest: `default.xex` as the entry point and `fifadllzf.xex` as a `[[modules]]` entry with its `guest_path`, like `EAWebkit.xex` in skate3recomp-nx. |
| `overrides/launcher_overrides.toml` | Function bounds, jump tables and indirect calls for the launcher (`default.xex`). |
| `overrides/fifadll_overrides.toml` | The same for the game DLL (`fifadllzf.xex`), ~10x larger. |
| `overrides/fifadll_nv_only.toml` | The nine functions generated with the register diet (non-volatile registers as locals). |
| `overrides/*_pointers.toml` | Functions reached only through pointers. |

| Module | PE name | Base | Image size |
| --- | --- | --- | --- |
| `default.xex` | `fifalauncherzf.exe` | `0x82000000` | `0x1F0000` |
| `fifadllzf.xex` | `fifadllzf.dll` | `0x82300000` | `0x1850000` |

Paths in the manifest are relative to this folder: the game is read from `game/` and the output goes to `generated/launcher` and `generated/fifadll`. Both folders are in `.gitignore`; never commit generated code.

Check your extracted copy first with `python -I tools/xex_check.py game`.
