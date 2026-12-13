# Super Melee 64 0.7.0-beta.2 - Character Select and Adventure Update

An unofficial community fork based on [Memelees’ Super Melee 64 0.6.0-beta.9](https://github.com/memelees/super-melee-64/releases/tag/v0.6.0-beta.9). The 0.7.0-beta.2 community edition supports Windows x64 and has a macOS preview for Apple Silicon. See the [original project README](https://github.com/memelees/super-melee-64/blob/v0.6.0-beta.9/README.md) for upstream development documentation.

Character Select opens on a random fighter. Both the selector and Castle Fighter Room now put controls beside each setting. Hold D-pad left or right to scroll through stages. A light squeeze of either trigger changes modes. This release also introduces Bowser stamina battles, a free pause camera and fixes for climbing, floating platforms and star celebrations.

[Read the Beta 2 release notes](docs/COMMUNITY-RELEASE-NOTES.md)

## What’s in this beta

- **Redesigned Character Select.** A new layout gives the roster, fighter portraits, costumes and adventure settings more room. The hand and token work with either a mouse or controller. The looping *Trophy Tussle* soundtrack and Melee cues for moving, placing and recalling the token and starting an adventure are loaded locally from your Melee game data.
- **Castle Fighter Room.** Open a new menu from the sun tile in Peach’s Castle to preview and switch fighters or costumes during an adventure. Zelda and Sheik share a toggle, and the menu also gives you access to the sunlight portal when your save unlocks it.
- **Configurable CPU opponents.** Set a limit of zero to three Melee opponents and pick an AI level from 1 to 9. Set your preferences from Character Select or adjust an active encounter in the Castle Fighter Room. Super Mario 64’s course enemies remain active when Melee CPUs are turned off.
- **Higher resolutions and smoother frame pacing.** Choose 480p, 720p, 1080p, 1440p, 2160p (4K at 16:9), or native display resolution, in a window or fullscreen. Smooth mode provides 30, 60 and 120 FPS presentation targets and interpolates character and camera movement. The updated renderer reduces the work of drawing fighters and effects at high resolutions. Actual frame rates depend on hardware and scene complexity. Classic mode runs at 30 FPS.
- **More ways to interact with the world.** Fighters can carry, steer and throw objects more naturally, use compatible attacks on enemies and course objects, and interact with bosses, climbing surfaces and moving platforms. Kirby and King Dedede can inhale eligible Super Mario 64 enemies and spit out certain objects. Camera, collision and animation fixes help keep these interactions consistent across the adventure.

The update also fixes castle stair collision, adds overhead-grate hanging in the pyramid, and reworks the Eyerok fight. Fighter-specific fixes cover projectile placement, impact effects, sounds and animation.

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

If you report a bug, include the fighter, course, mode and steps to reproduce it. Share only relevant log excerpts after removing personal paths.

## Source and credits

Memelees and the upstream contributors created Super Melee 64. The community patch is based on upstream commit [3612460](https://github.com/memelees/super-melee-64/commit/36124608e4159c98c3ea2c0dfadc9917f74e50e2).

- [Windows installer source](installer/) contains the setup launcher, helper scripts, and community patch. Setup uses [Inno Setup Unpacker](https://github.com/jrathlev/InnoUnpacker-Windows-GUI/releases/tag/ui_2_2_14) to extract the verified build tools.
- [Game and build source](outputs/sm64-melee-lab/) follows the upstream project layout.
- [Documentation](docs/) includes the [community release notes](docs/COMMUNITY-RELEASE-NOTES.md).

The GPL-3.0-or-later applies to covered original integration work. Third-party code and game materials retain their own terms. See [LICENSE](LICENSE), [LICENSING.md](LICENSING.md) and the [upstream third-party notices](https://github.com/memelees/super-melee-64/blob/v0.6.0-beta.9/outputs/sm64-melee-lab/release/THIRD-PARTY.txt).
