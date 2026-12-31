# Apple Silicon playtest · Community 0.8.0 beta 1

**[Get the Mac preview](https://github.com/smallbatchworks/super-melee-64-community/releases/tag/v0.8.0-beta.2)** · [Install guide](https://github.com/smallbatchworks/super-melee-64-community#install-the-macos-preview) · [Share results](https://github.com/smallbatchworks/super-melee-64-community/discussions/1)

Use macOS 15 or later on an Apple Silicon Mac. Start with the installed **Super Melee 64 Community** app. Use your own US SM64 ROM and USA Rev 2 Melee disc image during setup. Back up saves before updating. No developer access is needed to play.

## Five-minute check

1. Launch the game. Check that the roster, fighter portraits, music and controls load. Open Royale. Check the title artwork, open Match Setup with RB and set a three-minute match.
2. Start Arena Smash on Fire Sea. Check the radar, controls and audio after Go. Pause, switch focus and open Fighter Stats.
3. Start an adventure. On the sun tile inside Peach’s Castle, open the Fighter Room. Change fighter and costume, confirm, then walk and jump.
4. Enter Bob-omb Battlefield. Pause, rotate the camera, use Z to toggle menus and resume. Note any freezes or visual glitches.
5. Quit normally. Hold Option while reopening the app, switch between Classic and Smooth and repeat. Each mode keeps its own saves.

If setup fails before the game opens, report the stage and the error in your own words. The optional check below requires an installed app.

## Optional offline launch check

Close the game. Download [mac_playtest.py](https://github.com/smallbatchworks/super-melee-64-community/raw/refs/heads/community/tools/mac_playtest.py) to Downloads. You can [review the code](https://github.com/smallbatchworks/super-melee-64-community/blob/community/tools/mac_playtest.py) first. In Terminal, run this with native Apple Silicon Python 3.

```sh
python3 ~/Downloads/mac_playtest.py
```

The check looks in Applications and your personal Applications folder. For another location, append `--app` followed by the path to the installed Community app. To check repeat launches, append `--runs 3`.

The game opens and closes once per mode per run. Allow up to two minutes for each launch. The check uses a temporary save and log folder, removes it afterwards, and sends nothing online. It prints a summary of the version, mode, frame and tick counts, render marker, exit status and result. You choose whether to post it.

A pass requires normal exit, engine initialization, a successful render marker and at least 180 host frames and 180 native ticks. This checks startup only. A timeout can also mean the first launch was slow. Try opening the game normally and describe what happens.

## Longer session

If you have 30 minutes, try a star pickup and painting exit, a Bowser battle, climbing on Tall, Tall Mountain or a floating platform in Wet-Dry World. Save and reopen the same mode. Note how long you played, the resolution and whether performance changed.

## Report

Post a reply in [Discussions](https://github.com/smallbatchworks/super-melee-64-community/discussions/1) or [file a reproducible Mac bug](https://github.com/smallbatchworks/super-melee-64-community/issues/new?template=mac_playtest.md). Successful tests are useful too.

- Mac chip, macOS version and Community release
- Classic or Smooth, resolution, input device
- Installer, startup, castle switch and course results
- Fighter, location, steps and time until any problem
- Optional JSON summary

Keep raw logs, personal paths, crash dumps, game files and saves private. For security reports, follow [SECURITY.md](https://github.com/smallbatchworks/super-melee-64-community/blob/community/SECURITY.md).
