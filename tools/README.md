# tools/

Scripts propios del port (Python 3.10+, sin dependencias salvo que se diga):

- extracción del juego desde la ISO a `game/`
- conversión de vídeos VP6 con FFmpeg
- tablero de pruebas: lanzar el partido grabado y comparar frame time con la build anterior (con devkitnx)

Las herramientas genéricas (xex_info, firmas de XDK, censos de llamadas, caché de shaders DKSH) se usan desde `third_party/renut_nx_ultimate_base/tools/` y no se copian aquí.
