![Super Melee 64 Community Edition · Beta 2](media/community.svg)

Take a Melee fighter through Super Mario 64’s adventure. Switch fighters in Peach’s Castle, set up CPU encounters and take on Bowser with throws, mines or direct attacks.

<p align="center">
  <a href="https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.7.0-beta.2/SuperMelee64-0.7.0-beta.2-Windows-Standalone-Setup.zip"><img src="media/windows.svg" width="47%" alt="Download Windows x64 standalone setup"></a>
  &nbsp;
  <a href="https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.7.0-beta.2/SuperMelee64-0.7.0-beta.2-mac-source-kit.zip"><img src="media/mac.svg" width="47%" alt="Download the Apple Silicon Mac preview for macOS 15 or newer"></a>
</p>

**[Windows setup](#install-on-windows) · [Mac setup](#install-the-macos-preview) · [Release notes and checksums](https://github.com/smallbatchworks/super-melee-64-community/releases/tag/v0.7.0-beta.2) · [Discussions](https://github.com/smallbatchworks/super-melee-64-community/discussions)**

Both downloads build locally from your own **US Super Mario 64 ROM** and **USA Rev 2 Melee disc image**. Allow 20 GiB of free space and an internet connection. Back up existing saves before updating.

> **Playing on Apple Silicon?** [Join the Beta 2 playtest](https://github.com/smallbatchworks/super-melee-64-community/discussions/1). Reports from both Classic and Smooth help us check actual gameplay on Mac. The [five-minute guide](docs/MAC-PLAYTEST.md) includes an optional offline launch check.

## What's new since Beta 1

- **Character Select** opens on a random fighter. Light trigger presses change modes, holding the D-pad scrolls through stages and the mouse wheel adjusts settings.
- **Zelda and Sheik** share one slot in Character Select and the Castle Fighter Room. Click the right stick or press Z to switch forms. Both menus show all five Sheik portraits and remember your form and color as you browse.
- **Castle Fighter Room** puts fighters and costumes beside CPU controls and the Sunlight Tower portal. Find it on the sun tile in Peach’s Castle. Press Start to confirm your fighter and costume from anywhere in the room menu.
- **Bowser battles** give the three bosses 110, 180 and 285 HP. Mine hits count and the original throws still work.
- **Pause camera** lets you inspect the action from any angle. Press Z to switch pause screens or Start to resume.
- **Adventure fixes** cover mountain winds, climbing, floating platforms, lava damage, castle stairs and star celebrations. [Read the full update](docs/COMMUNITY-RELEASE-NOTES.md).

![Windows gameplay in Community Beta 2. Character Select, Castle Fighter Room and Link on Bob-omb Battlefield.](media/beta-2.svg)

## Play your way

Choose up to three Melee opponents and set their AI level from 1 to 9. Turn them off to play with just the original course enemies. Classic targets 30 FPS. Smooth offers 30, 60 and 120 FPS with interpolated characters and camera movement. Resolution options range from 480p to 4K and native display resolution. Actual performance varies by hardware.

This unofficial community fork builds on [Memelees’ Super Melee 64 Beta 9](https://github.com/memelees/super-melee-64/releases/tag/v0.6.0-beta.9). [Explore the upstream project](https://github.com/memelees/super-melee-64).

## Install on Windows

1. Download and extract the [Standalone Windows Setup ZIP](https://github.com/smallbatchworks/super-melee-64-community/releases/download/v0.7.0-beta.2/SuperMelee64-0.7.0-beta.2-Windows-Standalone-Setup.zip).
2. Open **Install Community Patch.cmd**. Choose your own US Super Mario 64 `.z64` ROM and USA Rev 2 Melee `.iso` or `.gcm` disc image when prompted. Keep the window open while setup builds the game. An internet connection is required, and 20 GiB of free space is recommended.
3. Open **Super Melee 64 Community** from the Windows Start menu. The community edition starts with a fresh save and has its own saves, settings and recordings.

Use the standalone setup for a first install. It downloads and verifies the pinned Beta 9 source and setup tools, applies the community patch, and builds the game on your PC from the files you choose. It reads the upstream installer package as an archive to obtain its Python and build helpers. Your game files stay on your PC.

To open Display Settings, press **Windows + R**, paste the following line, and press **Enter**. Changes apply the next time you launch the community game.

```text
"%LOCALAPPDATA%\SuperMelee64Community\Workspace\Super Melee 64.exe" --settings
```

## Install the macOS preview

1. On an Apple Silicon Mac with macOS 15 or later, download and extract the Mac source kit from the [macOS preview release](https://github.com/smallbatchworks/super-melee-64-community/releases/tag/v0.7.0-beta.2).
2. Open **Install Super Melee 64.app** from the extracted preview kit. Select your US Super Mario 64 ROM and USA Rev 2 Melee disc image, then choose **Build / Resume**. Setup guides you through any missing Apple or Homebrew prerequisites. Allow 20 GiB of free space. Setup builds both renderers locally and checks that each starts before installing the app.
3. Open **Super Melee 64 Community** in Applications. Hold **Option** while opening it to choose Classic or Smooth mode, display resolution and fullscreen. Classic and Smooth keep separate saves.

The preview builds the same community gameplay source, including Character Select, Castle Fighter Room and CPU configuration. The installer uses an ad hoc signature. If macOS prompts you, follow [Apple’s instructions for opening an app from an unidentified developer](https://support.apple.com/en-us/102445).

## Testing and feedback

Windows playtesting covered selected scenarios in Classic and Smooth, including castle stairs, overhead hanging, projectiles and an Eyerok victory. The Mac preview has automated installer and launcher coverage on Apple Silicon. Controller behavior, graphics performance and gameplay on a Mac still need hands-on testing.

[Ask a question](https://github.com/smallbatchworks/super-melee-64-community/discussions/categories/q-a) · [Suggest an improvement](https://github.com/smallbatchworks/super-melee-64-community/discussions/categories/ideas) · [Report a bug](https://github.com/smallbatchworks/super-melee-64-community/issues/new/choose)

For bugs, include the release, fighter, course, mode and steps to reproduce it. Keep game files, saves and raw logs private. Please follow the [security policy](SECURITY.md) for sensitive reports.

## Source and credits

Memelees and the upstream contributors created Super Melee 64. The community patch is based on upstream commit [3612460](https://github.com/memelees/super-melee-64/commit/36124608e4159c98c3ea2c0dfadc9917f74e50e2).

- [Windows installer source](installer/) contains the setup launcher, helper scripts, and community patch. Setup uses [Inno Setup Unpacker](https://github.com/jrathlev/InnoUnpacker-Windows-GUI/releases/tag/ui_2_2_14) to extract the verified build tools.
- [Game and build source](outputs/sm64-melee-lab/) follows the upstream project layout.
- [Documentation](docs/) includes the [community release notes](docs/COMMUNITY-RELEASE-NOTES.md).

The GPL-3.0-or-later applies to covered original integration work. Third-party code and game materials retain their own terms. See [LICENSE](LICENSE), [LICENSING.md](LICENSING.md) and the [upstream third-party notices](https://github.com/memelees/super-melee-64/blob/v0.6.0-beta.9/outputs/sm64-melee-lab/release/THIRD-PARTY.txt).
