# config/codegen/

Manifiestos del codegen (ReXGlue, formato de la base reNut), uno por módulo:

| Archivo | Módulo | Notas |
| --- | --- | --- |
| `default.toml.in` | `default.xex` | Lanzador. Pequeño; carga la DLL con `XexLoadImage`. |
| `fifadllzf.toml.in` | `fifadllzf.xex` | Todo el juego. Se declara como `[[modules]]` con su `guest_path`, igual que `EAWebkit.xex` en skate3recomp-nx. |

Solo se versionan las plantillas `*.toml.in` (direcciones, huecos, jump tables y opciones). Los `.toml` resueltos y todo lo que genera el codegen van a `generated/`, que está en `.gitignore`.

> El hito 1 (codegen limpio) se trabaja en el PC del usuario; sus manifiestos se suben aquí cuando estén listos.
