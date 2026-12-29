# Dirt Town Trainer

Unofficial speed hack for Dirt Town (Windows). Not made or endorsed by Skyturns.

- Tabs: Speed, Travel, Money, Work, Sky, System. The menu draws inside the game (Insert); a window shows the same menu if that fails.
- Start with Steam: set Launch options to `"C:\path\DirtTownTrainer.exe" %command%` (System tab copies the line).
- Made for single player. If Dirt Town updates, the trainer stays off until a new release.
- Co-op syncing is untested. Host your own lobby.
- Game features adapted from [Dirt-Town-Mod-Menu](https://github.com/JEwaldt27/Dirt-Town-Mod-Menu) by JEwaldt27 (MIT, see src/game/LICENSE). UI: Dear ImGui (MIT).
- Checks this repo's latest release on every start and every 15 minutes, verifies the SHA-256, and restarts itself.
- Every push to `main` builds and publishes a new release.

Uses [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause, see third_party/minhook/LICENSE.txt).
