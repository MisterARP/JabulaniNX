# config/codegen/

Code generation manifests (ReXGlue, in the reNut base's format), one per module:

| File | Module | Notes |
| --- | --- | --- |
| `default.toml.in` | `default.xex` | Launcher. Small; loads the DLL with `XexLoadImage`. |
| `fifadllzf.toml.in` | `fifadllzf.xex` | The whole game. Declared as `[[modules]]` with its `guest_path`, like `EAWebkit.xex` in skate3recomp-nx. |

Only the `*.toml.in` templates are versioned (addresses, gaps, jump tables and options). Resolved `.toml` files and everything the code generator writes go to `generated/`, which is in `.gitignore`.

> Milestone 1 (clean code generation) is being done separately; its manifests land here when they are ready.
