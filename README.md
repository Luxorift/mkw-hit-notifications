# Hit Notifications Everywhere (MKW Recomp)

A plugin mod for **Mario Kart World 1.9.0** (and 1.8.0) on [MKW Recomp](https://github.com/adriadam10/mkw-recomp) that brings
Battle's "¡TOMA!" / "¡AY!" hit notices to every mode (VS Race, Grand Prix, Survival and Battle), showing
**attacker → victim** with the game's own portraits, names, fonts and animations, in single player and local split
screen with up to 4 players.

Download: [GameBanana](https://gamebanana.com/mods/745421). User documentation: [package/README.txt](package/README.txt)
(English) and [package/LEEME.txt](package/LEEME.txt) (Español).

## Build

Requires the zig compiler that MKW Recomp installs (`setup/zig/zig.exe`).

```powershell
tools/build.ps1                         # unit tests + build/mod/hit-notifications
tools/build.ps1 -Dev                    # development build (demo notices, extra logs)
tools/package.ps1 -Version 1.0.1        # distribution ZIP in dist/
```

## Layout

- `src/`: the plugin (`hit_notifications.c`) and its game-independent hit logic (`hn_events.c`, unit tested in `tests/`).
- `include/`: MKW Recomp's plugin header (MIT, see `include/LICENSE-mkw-recomp.txt`).
- `docs/`: research and design notes (Spanish).
- `tools/analysis/`: static analysis scripts; they read the game from your own installation.
- `tools/harness/`, `tools/padmirror/`, `tools/probe/`: test automation and research tools (never shipped).
- `package/`: readme, changelog and notes shipped in the ZIP.

No game files, ROMs, NUPs, keys or firmware are included in this repository or in the release ZIP.

## Credits

- Luxorift: concept, notice design and layout, in-game testing and feedback.
- Nintendo: original game interface and in-game assets.
- Adrià / MKW Recomp: plugin API and PC recompilation.
- [Claude Code](https://claude.com/claude-code) (Anthropic): AI tool used for implementation, testing and submission
  drafting.

Fan-made mod. Not affiliated with or endorsed by Nintendo.
