# tools/

The port's own scripts (Python 3.10+, no dependencies unless stated):

- extracting the game from the ISO into `game/`
- converting VP6 videos with FFmpeg
- test bench: run the recorded match and compare frame times with the previous build (with devkitnx)

Generic tools (xex_info, XDK signatures, call censuses, DKSH shader cache) are used from `third_party/renut_nx_ultimate_base/tools/` and are not copied here.
