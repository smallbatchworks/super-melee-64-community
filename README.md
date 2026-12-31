# Super Melee 64 · Community Edition

**0.8.0 beta 2** adds **Sound Test** to the title screen. Browse music and effects, or build a different soundtrack for each stage in Adventure and Royale.

In **Melee Royale**, race the closing ring across Bob-omb Battlefield, face both Hands above the clouds, or grab Bowser by the tail while a rival team closes in. Prefer to explore? Choose **Adventure** and tackle all 120 Power Stars with up to four local players.

![The full roster frames the new Super Melee 64 logo above the Adventure and Royale choices](media/royale-080/title.png)

<p align="center">
  <a href="https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.8.0-beta.2/SuperMelee64-0.8.0-beta.2-Windows-Standalone-Setup.zip"><img src="media/windows.svg" width="47%" alt="Download Windows x64 standalone setup"></a>
  &nbsp;
  <a href="https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.8.0-beta.2/SuperMelee64-0.8.0-beta.2-mac-source-kit.zip"><img src="media/mac.svg" width="47%" alt="Download the Apple Silicon Mac preview for macOS 15 or newer"></a>
</p>

**[Windows setup](#install-on-windows) · [Mac setup](#install-the-macos-preview) · [Release and checksums](https://github.com/smallbatchworks/super-melee-64-community/releases/tag/v0.8.0-beta.2) · [Royale controls](docs/MELEE-ROYALE.md) · [Changes since 0.8.0 beta 1](docs/COMMUNITY-RELEASE-NOTES.md)**

Both installers build locally from your own **US Super Mario 64** ROM (big-endian `.z64`) and **USA Rev 2 Melee** disc image (`.iso` or `.gcm`). You’ll need an internet connection and about 20 GiB of free space. Back up existing saves before updating.

## Sound Test

Press **RB** on Xbox or **Z** on the keyboard at the title screen. Browse music, voices and item sounds in **Library**. Use **Royale Mix** or **Adventure Mix** to choose a stage, add tracks and set how often they play.

![Sound Test library and stage preview](media/royale-080/sound-test.png)

## Three ways to play Melee Royale

![Course Royale, Arena Smash and Bowser Duos on the Royale menu](media/royale-080/royale-modes.png)

Choose **Royale** on the title screen, then use the D-pad, left stick or arrow keys to select a mode. Press **A** or **Enter** to confirm. Bring one to four local players, then fill out a field of four to eight fighters with CPUs. Set the CPU level from 1 to 9, choose 1–5 stocks, starting HP and a healing limit, then pick 3–10 minutes or Unlimited.

### Course Royale

**15 main courses plus Castle Grounds.** The purple ring moves as it closes, so the quickest way to safety might be across a bridge, through water or past a course boss. Beat a supported boss to earn three minutes of Turbo and recover up to 100 HP.

![Course Royale stage grid with all 16 maps and the match settings](media/royale-080/course-grid.png)

**Lethal Lava Land** · The bridge tips under the fighters. A well-timed hit can send a rival straight into the lava.

![A fight at the tipping metal bridge above the lava](media/royale-080/lava.png)

**Shifting Sand Land** · Keep an eye on Pokey while the fight spills into the oasis.

![A group of fighters battling beside Pokey and the oasis](media/royale-080/desert.png)

**Whomp’s Fortress** · The pool beside the coin path brings the fight into the water.

![Pichu in a skirmish in the shallow pool at Whomp’s Fortress](media/royale-080/fortress.png)

### Arena Smash

Dark World is a free-for-all from start to finish. In Fire Sea, Master Hand joins the finalists. Pick In the Sky to face Master Hand and Crazy Hand together. Watch for the two Hands winding up across the platform for a synchronized attack.

![Master Hand and Crazy Hand bring their palms together over the fighters In the Sky](media/royale-080/hands.png)

<details>
<summary>See the three arenas and the two-boss battle HUD</summary>

![Arena Smash stage select with the boss lineup for each arena](media/royale-080/arena-grid.png)

![Both boss health bars, the purple boundary and live fighter readouts](media/royale-080/arena.png)

</details>

### Bowser Duos

**Defeat Bowser. Then take the Power Star.** Partners share a team color. In an eight-fighter match, four pairs start the battle and Bowser enters when two teams remain. The opposing team can still steal the win.

![Link, Lucas, Sheik and Wolf face Super Mario 64’s Bowser on Fire Sea](media/royale-080/fire-sea.png)

On **Fire Sea**, the platform tilts as Bowser lands. One partner can grab his tail and spin him into a mine while the other holds off the rival pair. You can also take his HP down with direct attacks. Whichever teammate collects the star wins for both of you.

<details>
<summary>Compare Dark World, Fire Sea and In the Sky in Bowser Duos</summary>

![The three Bowser Duos stages with the final two teams rule](media/royale-080/duos-grid.png)

</details>

## Local play and match settings

Up to four players can follow their own view of the same match. CPUs fill the remaining seats. Use **RB / F3** on the roster for Match Setup or **RT / Right Shift** to shuffle CPUs.

![Four local views of one Arena Smash match in Dark World](media/royale-080/local-play.png)

<details>
<summary><strong>Fighter selection</strong> · Pick characters and colors for four to eight fighters</summary>

![Four local players and four CPUs on the Royale roster](media/royale-080/roster.png)

</details>

<details>
<summary><strong>Item Switch</strong> · Choose from 38 entries and six drop rates</summary>

![Individual item switches, recovery drops, presets and frequency controls](media/royale-080/item-switch.png)

</details>

<details>
<summary><strong>Fighter Stats</strong> · Check live standings, damage, KOs and bonuses</summary>

![Ice Climbers with costume portrait and live match statistics](media/royale-080/fighter-stats.png)

</details>

## Adventure

Explore Peach’s Castle solo or with up to three local guests. Change your fighter, costume and CPU encounters on the sun tile in the Castle Fighter Room. Start a new playthrough, continue a save or explore with stages unlocked. This update also improves airborne steering along walls, the castle mirror, water interactions and item handling.

Classic targets 30 FPS. Smooth offers 30, 60 and 120 FPS with interpolation. Display choices range from 480p to 4K and native resolution. Performance depends on hardware, stage and player count.

## Install on Windows

1. Download and extract the [Standalone Windows Setup ZIP](https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.8.0-beta.2/SuperMelee64-0.8.0-beta.2-Windows-Standalone-Setup.zip).
2. Open **Install Community Patch.cmd**. Setup checks standard installation folders for existing inputs. If prompted, choose your own US Super Mario 64 `.z64` ROM and USA Rev 2 Melee `.iso` or `.gcm` disc image when prompted. Keep the window open while setup builds the game. An internet connection is required, and 20 GiB of free space is recommended.
3. Open **Super Melee 64 Community** from the Windows Start menu. The Community Edition stores saves, settings and recordings separately from the original project.

Use the standalone setup for a first install. It downloads and verifies the pinned Beta 9 source and setup tools, applies the community patch, and builds the game on your PC from the files you choose. It reads the upstream installer package as an archive to obtain its Python and build helpers. Your game files stay on your PC.

To open Display Settings, press **Windows + R**, paste the following line, and press **Enter**. Changes apply the next time you launch the community game.

```text
"%LOCALAPPDATA%\SuperMelee64Community\Workspace\Super Melee 64.exe" --settings
```

## Install the macOS preview

1. On an Apple Silicon Mac with macOS 15 or later, download and extract the [Mac source kit](https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.8.0-beta.2/SuperMelee64-0.8.0-beta.2-mac-source-kit.zip).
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
