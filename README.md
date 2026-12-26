# Super Melee 64 · Community Edition

**0.8.0 beta 1** brings **Melee Royale** to Super Mario 64. Race the closing ring across Bob-omb Battlefield, face both Hands above the clouds, or grab Bowser by the tail while a rival team closes in. Prefer to explore? Choose **Adventure** and tackle all 120 Power Stars with up to four local players.

![The full roster frames the new Super Melee 64 logo above the Adventure and Royale choices](media/royale-080/title.png)

<p align="center">
  <a href="https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.8.0-beta.1/SuperMelee64-0.8.0-beta.1-Windows-Standalone-Setup.zip"><img src="media/windows.svg" width="47%" alt="Download Windows x64 standalone setup"></a>
  &nbsp;
  <a href="https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.8.0-beta.1/SuperMelee64-0.8.0-beta.1-mac-source-kit.zip"><img src="media/mac.svg" width="47%" alt="Download the Apple Silicon Mac preview for macOS 15 or newer"></a>
</p>

**[Windows setup](#install-on-windows) · [Mac setup](#install-the-macos-preview) · [Release and checksums](https://github.com/smallbatchworks/super-melee-64-community/releases/tag/v0.8.0-beta.1) · [Royale controls](docs/MELEE-ROYALE.md) · [Changes since 0.7.0 beta 2](docs/COMMUNITY-RELEASE-NOTES.md)**

Both installers build locally from your own **US Super Mario 64** ROM (big-endian `.z64`) and **USA Rev 2 Melee** disc image (`.iso` or `.gcm`). You’ll need an internet connection and about 20 GiB of free space. Back up existing saves before updating.

## Three ways to play Melee Royale

Choose **Royale** on the title screen. Bring one to four local players, then fill out a field of four to eight fighters with CPUs. Set your own rules or jump straight into the default match.

### Course Royale

Fight across the **15 main courses and Castle Grounds**. Use the radar to track the moving ring, make a detour for a Turbo Boost, or challenge a course boss for a chance to recover 100 HP. The ring tightens with the clock and keeps a small playable center through the final countdown.

![Course Royale selection with 16 stages and match settings](media/royale-080/course.png)

### Arena Smash

Play a free-for-all in Dark World. On Fire Sea, Master Hand joins the finalists. In the Sky brings in Crazy Hand too. Survive their combined attacks and the remaining fighters can share first place.

| Choose your arena | Survive both Hands |
| --- | --- |
| ![Arena Smash stage previews and boss rules](media/royale-080/arena-select.png) | ![Master Hand and Crazy Hand strike above a group of fighters](media/royale-080/hands.png) |

### Bowser Duos

Pick a partner and watch your team colors. In a full eight-fighter match, the last two teams face **Super Mario 64’s Bowser**. Throw him into a mine or wear down his health, then grab the Power Star before the other team does.

| Bowser Duos on Fire Sea | Four local views in Dark World |
| --- | --- |
| ![Two teams facing Bowser over the lava in Fire Sea](media/royale-080/bowser.png) | ![Four local players in a split-screen Arena Smash match](media/royale-080/local-play.png) |

## Set the rules and see the results

- **Match Setup** puts CPU level, stocks, time, items and randomization together. Pick 1–5 stocks and 3–10 minutes or Unlimited. Each stock starts at 150 HP.
- **Item Switch** offers 38 individual choices, presets and six drop rates. Try Healing for a longer match or switch everything off.
- **Fighter Stats** shows live standings, damage, KOs and bonuses. Pause to inspect a fighter or boss, then check the final scorecards and fighter records after the match.

| Local players and CPUs | Item Switch |
| --- | --- |
| ![Four controllers and four CPU fighters on the Royale roster](media/royale-080/roster.png) | ![Item Switch with individual item cards and drop frequency](media/royale-080/item-switch.png) |
| **Fighter Stats** | **Shared victory in Arena Smash** |
| ![Ice Climbers match stats and costume portrait](media/royale-080/fighter-stats.png) | ![Four surviving fighters share first place after beating the Hands](media/royale-080/shared-win.png) |

## Adventure

Explore Peach’s Castle solo or with up to three local guests. Change your fighter, costume and CPU encounters on the sun tile in the Castle Fighter Room. Start a new playthrough, continue a save or explore with stages unlocked. This update also improves airborne steering along walls, the castle mirror, water interactions and item handling.

Classic targets 30 FPS. Smooth offers 30, 60 and 120 FPS with interpolation. Display choices range from 480p to 4K and native resolution. Performance depends on hardware, stage and player count.

## Install on Windows

1. Download and extract the [Standalone Windows Setup ZIP](https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.8.0-beta.1/SuperMelee64-0.8.0-beta.1-Windows-Standalone-Setup.zip).
2. Open **Install Community Patch.cmd**. Choose your own US Super Mario 64 `.z64` ROM and USA Rev 2 Melee `.iso` or `.gcm` disc image when prompted. Keep the window open while setup builds the game. An internet connection is required, and 20 GiB of free space is recommended.
3. Open **Super Melee 64 Community** from the Windows Start menu. The Community Edition stores saves, settings and recordings separately from the original project.

Use the standalone setup for a first install. It downloads and verifies the pinned Beta 9 source and setup tools, applies the community patch, and builds the game on your PC from the files you choose. It reads the upstream installer package as an archive to obtain its Python and build helpers. Your game files stay on your PC.

To open Display Settings, press **Windows + R**, paste the following line, and press **Enter**. Changes apply the next time you launch the community game.

```text
"%LOCALAPPDATA%\SuperMelee64Community\Workspace\Super Melee 64.exe" --settings
```

## Install the macOS preview

1. On an Apple Silicon Mac with macOS 15 or later, download and extract the [Mac source kit](https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.8.0-beta.1/SuperMelee64-0.8.0-beta.1-mac-source-kit.zip).
2. Open **Install Super Melee 64.app** from the extracted preview kit. Select your US Super Mario 64 ROM and USA Rev 2 Melee disc image, then choose **Build / Resume**. Setup guides you through any missing Apple or Homebrew prerequisites. Allow 20 GiB of free space. Setup builds both renderers locally and checks that each starts before installing the app.
3. Open **Super Melee 64 Community** in Applications. Hold **Option** while opening it to choose Classic or Smooth mode, display resolution and fullscreen. Classic and Smooth keep separate saves.

The preview builds the same community gameplay source, including Adventure, Melee Royale, the updated title screen and stage menus. The installer uses an ad hoc signature. If macOS prompts you, follow [Apple’s instructions for opening an app from an unidentified developer](https://support.apple.com/en-us/102445).

## Testing and feedback

Windows checks include Classic and Smooth match starts, an eight-fighter field and four simulated local controller slots. The Apple Silicon preview has automated installer checks. Real Mac gameplay, controller mapping and sustained performance still need player testing. [Try the five-minute Mac check](docs/MAC-PLAYTEST.md).

[Ask a question](https://github.com/smallbatchworks/super-melee-64-community/discussions/categories/q-a) · [Suggest an improvement](https://github.com/smallbatchworks/super-melee-64-community/discussions/categories/ideas) · [Report a bug](https://github.com/smallbatchworks/super-melee-64-community/issues/new/choose)

For bugs, include the release, fighter, course, mode and steps to reproduce it. Keep game files, saves and raw logs private. Please follow the [security policy](SECURITY.md) for sensitive reports.

## Source and credits

This unofficial fan project builds on Super Melee 64 by [Memelees](https://github.com/memelees/super-melee-64) and the upstream contributors. Community Edition by [smallbatchworks](https://github.com/smallbatchworks). The community patch is based on upstream commit [3612460](https://github.com/memelees/super-melee-64/commit/36124608e4159c98c3ea2c0dfadc9917f74e50e2).

- [Windows installer source](installer/) contains the setup launcher, helper scripts, and community patch. Setup uses [Inno Setup Unpacker](https://github.com/jrathlev/InnoUnpacker-Windows-GUI/releases/tag/ui_2_2_14) to extract the verified build tools.
- [Game and build source](outputs/sm64-melee-lab/) follows the upstream project layout.
- [Documentation](docs/) includes the [community release notes](docs/COMMUNITY-RELEASE-NOTES.md).

The GPL-3.0-or-later applies to covered original integration work. Third-party code and game materials retain their own terms. See [LICENSE](LICENSE), [LICENSING.md](LICENSING.md) and the [upstream third-party notices](https://github.com/memelees/super-melee-64/blob/v0.6.0-beta.9/outputs/sm64-melee-lab/release/THIRD-PARTY.txt).
