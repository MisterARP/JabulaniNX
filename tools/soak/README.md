# Unattended PC test runs

The game is driven by a virtual pad inside the runtime (`input_script`, `input_live_file`), never by real key
presses, so nothing reaches other windows. Paths point at the local work folder (`D:\PROYECTO Sudafrica 2010`).

| Script | What it does |
|---|---|
| `pad.py` | Step by step: `start <run>`, `press A DOWN ...`, `hold LX LY secs`, `shot <name>`, `stop`. |
| `route_match.py` | Boots to a quick match (screens recognised from reference shots in `tools/soak/ref`, which are game screenshots and stay out of the repo), optionally CPU vs CPU with stadium and weather, logs FPS (`--log_fps_seconds=10`, a local SDK patch in `patches/sdk`) and screenshots the load. |
| `match.py` | Plays a running match on the virtual pad, a screenshot every 30 s. |
| `soak.py` | Random menu presses for a while, under `crashcatch`; stops on a frozen picture. |

Menus read the pad seldom at a low frame rate: hold a press 0.5 s. The language screen takes A, the title START,
and the "You have not selected a side" warning has No selected (UP, then A).
