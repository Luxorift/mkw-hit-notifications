Hit Notifications Everywhere
1.0.1-rc.1 · Mario Kart World 1.8.0 / 1.9.0 · MKW Recomp (Windows x64)

Battle's "¡TOMA!" / "¡AY!" hit notices in every mode: VS Race, Grand Prix,
Survival and Battle, single player and local split screen (2 to 4 players).
Each notice shows attacker → victim: the attacker's portrait and name, an
arrow, the victim's portrait and name. "¡TOMA!" when you hit someone, "¡AY!"
when someone hits you. Notices sit on the left under the item slots (on the
right in the mirrored right-hand panels of 3 and 4 player split screen). They
use the game's own panes, fonts, portraits, localized names and animations.
No game file is included or changed.

Install
Import the ZIP under Mods in the launcher, or extract the hit-notifications
folder into the game's mods folder and enable it in the launcher.

Uninstall
Uncheck it under Mods and restart to disable it. To remove it, delete it under
Mods or delete the mods\hit-notifications folder while the game is closed.
Saves are not touched.

Compatibility
- Mario Kart World 1.8.0 and 1.9.0 (one profile each). On any other game version, or if the game code
  it needs differs, the mod stays off and shows a short notice.
- MKW Recomp with plugin API 4 or newer. Tested on MKW Recomp 0.1.18 (game 1.8.0) and 0.1.24 (game 1.9.0).
- Tested together with Driver Outfit Selector.
- Local play with 1 to 4 players tested. LAN and online are untested.

Behaviour and limitations
- Battle: the game's own notices are shown as an attacker → victim pair, never
  twice.
- Team play: no notice between team mates.
- No notice for your own items, items without an owner (a banana whose owner is
  unknown), walls and course hazards, or a Boo that steals nothing.
- Blooper and Kamek are NOT supported yet: they show no notice. The game does
  not record which Blooper inked a racer, so the mod never guesses.
- Lightning: the user is named for every racer it strikes.

Optional settings (environment variables, for troubleshooting)
- MKW_HIT_NOTIFICATIONS_LOG=1: one log line per hit and notice, and a
  performance line per minute.
- MKW_HIT_NOTIFICATIONS_STYLE=native: the game's single-portrait notice only.
