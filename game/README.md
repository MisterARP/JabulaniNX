# game/

Put **your own copy** of the game here, extracted from your disc. Git ignores everything in this folder except this README.

Expected layout (created by the extraction step, never committed):

```
game/
  default.xex      # launcher
  fifadllzf.xex    # DLL with the game (D3D, AI, physics, audio)
  data/            # BIG4 archives, audio, VP6 videos...
```

You can also keep the game outside the repository and pass its path with `-DJNX_GAME_DIR=...`.
