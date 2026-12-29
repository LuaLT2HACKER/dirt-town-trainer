# E161s Mayhem (Dirt Town trainer)

## [Download DirtTownTrainer.exe](https://github.com/LuaLT2HACKER/dirt-town-trainer/releases/latest/download/DirtTownTrainer.exe)

One file, nothing to install. Start it, then open Dirt Town. The menu appears inside the game a few seconds after it loads. Insert opens and closes it. Keep the trainer running while you play.

Windows may warn about an unknown publisher because the file is not code-signed.

Unofficial speed hack for Dirt Town (Windows). Not made or endorsed by Skyturns.

- Tabs: Cheats, Vehicle, World, Travel, Money, Binds, System. The menu draws inside the game (Insert); a window shows the same menu if that fails.
- Start with Steam: set Launch options to `"C:\path\DirtTownTrainer.exe" %command%` (System tab copies the line).
- Made for single player. If Dirt Town updates, the trainer stays off until a new release.
- Co-op syncing is untested. Host your own lobby.
- Game features adapted from [Dirt-Town-Mod-Menu](https://github.com/JEwaldt27/Dirt-Town-Mod-Menu) by JEwaldt27 (MIT, see src/game/LICENSE). UI: Dear ImGui (MIT).
- Checks this repo's latest release on every start and every 15 minutes, verifies the SHA-256, and restarts itself.
- Every push to `main` builds and publishes a new release.

Uses [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause, see third_party/minhook/LICENSE.txt).
