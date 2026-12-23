# Pinball Vision

Pinball Vision is an OBS plugin for pinball streams. It looks at your video and shows live stats on the stream:

- Score, player and ball number
- Points per minute
- Left flips, right flips, and flips for the current ball
- Number and percentage of left outlane, center and right outlane drains
- Number of saved balls
- A heatmap of the ball after each drain

It finds the flippers and the score without setup for each game. It does not use an account or an API key. All the work occurs on your computer. The plugin uses the internet only when you click **Check for updates**.

![The plugin counts flips and then a center drain on a Sinbad game](docs/demo.gif)

This recording shows the plugin on a Sinbad game. The plugin counts a drain a few seconds after the ball leaves the playfield.

This is an early version. It makes mistakes on some games. See [Limits](#limits).

## What you need

- 64-bit Windows 10 or Windows 11
- OBS 33 or later (tested with OBS 33.0.3)
- A graphics card that supports DirectX 12 (tested only with an NVIDIA RTX 3080 Ti)
- A video that shows the full playfield from above, with both flippers visible
- The game display in the same video, if you want the score, the player and the ball number

## Install

1. Close OBS.
2. Download [pinball-vision-setup.exe](https://github.com/edgiardina/pinball-vision/releases/latest/download/pinball-vision-setup.exe) and open it.
3. If Windows shows "Windows protected your PC", click **More info**, then **Run anyway**. Windows shows this message because the installer does not have a digital signature.
4. Follow the steps in the installer. Then open OBS.

### Install without the installer

1. Close OBS.
2. Download [pinball-vision.zip](https://github.com/edgiardina/pinball-vision/releases/latest/download/pinball-vision.zip).
3. Right-click the zip file and select **Properties**. If there is an **Unblock** box, select it and click **OK**.
4. Extract the zip file into `C:\ProgramData\obs-studio\plugins`. Make this folder if it does not exist.
5. Make sure that this file exists: `C:\ProgramData\obs-studio\plugins\pinball-vision\pinball-vision.dll`.

## Update

1. Open the filter settings and click **Check for updates**.
2. If there is a new version, click the **Update** button.
3. Close OBS. The new version installs in a few seconds. Then open OBS again.

Versions 0.1.0 and 0.1.1 do not have this button. To update them, use the installer.

## Use

1. Right-click the source that shows the playfield. Select **Filters**.
2. Below **Effect Filters**, click **+** and add **Pinball Vision**.
3. Click **Add the stats overlay to this scene**.
4. Close the filter window. Move the overlay to a position that does not hide the flippers.
5. Play. The overlay shows "Finding the flippers" until the plugin sees the flippers move.

If the playfield and the game display are different cameras, put both cameras in one scene. Then add the filter to that scene.

### Show a heatmap after each drain

![A heatmap of one ball on Sinbad](docs/heatmap-sinbad.jpg)

![A heatmap of one ball on Dolly Parton](docs/heatmap-dolly.jpg)

Open the filter settings and click **Add the ball heatmap to this scene**. You do this one time only.

Approximately 5 seconds after a drain, the heatmap covers the scene. It shows where the ball spent its time. After 6 seconds, or when the next ball is in play, it goes away.

The heatmap cannot be in the scene that the filter watches, because it hides the game from the plugin. If your filter is on a scene, do these steps:

1. Make a new scene.
2. Add the first scene to the new scene as a source.
3. Switch to the new scene.
4. Click **Add the ball heatmap to this scene**.

The heatmap uses more of your graphics card. If you do not add it, the plugin does not do this work.

### Try it without a game

Add a **Media Source** and select a recording of a pinball game. Add the filter to that source.

### Select which stats to show

Open the filter settings and use **Show stats for**. You can select this ball, this player, this game, or everything since the last reset. The plugin always counts all four. **Reset the stats** sets all the counts to zero.

### Make your own layout

You can show one value in a text source, or make your own overlay in HTML. The [plugin README](plugin/README.md) gives the names of the values.

## What to expect

- A drain shows approximately 4 seconds after the ball is gone. This delay prevents false drains.
- The score shows after it increases a few times. This frequently takes 10 to 40 seconds.
- A change of player shows after the new player scores a few times. The plugin then moves the flips to the correct player.

## Limits

- The heatmap does not show each movement. The plugin can miss a very fast ball, or a ball below a ramp or a toy.
- The plugin cannot read the score on some games. The overlay then hides the score.
- The plugin can show a bonus value as the score for a short time.
- The ball number does not show if the plugin cannot read it and did not see the start of the game.
- Some games show the current player in one large score display. On these games, a change of player can look like a new game and set the "This game" stats to zero.
- During multiball, a drain counts only if no ball stays in play.
- Without a DirectX 12 graphics card, the plugin is too slow for a 60 fps video.

## If there is a problem

| Problem | What to do |
|---|---|
| **Pinball Vision** is not in the filter list | Close OBS and install the plugin again. Then open OBS. |
| The overlay button does nothing | Add a **Browser** source. Select **Local file**. Select `overlay.html` in `C:\ProgramData\obs-studio\plugins\pinball-vision\data`. Set the width to 460 and the height to 500. |
| The overlay stays on "Finding the flippers" | Make sure that the video shows both flippers and that no overlay hides them. |
| The score does not show | Make sure that the source with the filter also shows the game display. |
| OBS becomes slow | Remove the filter from the source. |

To report a problem, [open an issue](https://github.com/edgiardina/pinball-vision/issues). Give the name of the game. Attach the OBS log if you can (**Help**, then **Log Files**).

## Remove the plugin

Close OBS. In Windows **Settings**, open **Apps**, then **Installed apps**. Find **Pinball Vision for OBS** and select **Uninstall**.

If you used the zip file, delete the folder `C:\ProgramData\obs-studio\plugins\pinball-vision`.

## Buy me a beer

Pinball Vision is free. If you like it and want to buy me a beer, you can [sponsor me on GitHub](https://github.com/sponsors/edgiardina).

I also make [Pinventory](https://pinventory.app). Pinventory helps you keep track of your pinball machines, for a collection at home or a route of games on location.

## Source code

| Path | Contents |
|---|---|
| `plugin/src` | C++ engine, OBS filter and test tools |
| `plugin/data/overlay.html` | Stats overlay |
| `net.py`, `train.py`, `ball_train.py` | Training of the flipper and ball models |
| `export_onnx.py` | Export of the models for the plugin |
| Other Python files | Experiments, labels and check images |

The [plugin README](plugin/README.md) tells you how to build the plugin. The repository does not contain the videos. `plugin/setup.ps1` downloads the build dependencies and the models.

## License

The source code and the flipper and ball models have the [MIT License](LICENSE). Other parts of the download have their own licenses: ONNX Runtime (MIT), DirectML (Microsoft license) and the PP-OCRv4 text models (Apache License 2.0). The license files are in the `data` folder of the plugin. OBS has the GPL license, version 2 or later.
