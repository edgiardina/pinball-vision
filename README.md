# Pinball Vision

Pinball Vision is an OBS plugin for pinball streams. It looks at your video and shows live stats on the stream:

- Score, player and ball number
- Points per minute
- Left flips, right flips, and flips for the current ball
- Number and percentage of left outlane, center and right outlane drains
- Number of saved balls
- A gold border around the card of the player who is up
- A slow motion replay of the last drain, and a heatmap of the ball
- A live trail behind the ball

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
3. Close OBS and wait approximately 15 seconds. Then open OBS again.

Your filter and its settings stay in OBS. Do not add the filter again. If you open OBS too soon, the new version starts the next time that you open OBS. The filter settings show this.

Versions 0.1.0 and 0.1.1 do not have this button. To update them, use the installer.

## Use

Pinball Vision is a filter. You add it to a video source or to a scene, not to the **Sources** list.

- If one video shows the playfield and the score, follow the steps in [One video](#one-video).
- Add the filter only one time. If more than one filter gets video, the settings show a warning, and the overlay shows the stats from only one of them.
- If the playfield and the score are on different cameras, follow the steps in [More than one camera](#more-than-one-camera).

### One video

1. Click the source that shows the game. Then click **Filters**.

   ![The source and the Filters button in OBS](docs/step1.png)

2. Below **Effect Filters**, click **+** and select **Pinball Vision**. Click **OK**.

   ![The + button below Effect Filters](docs/step2.png)

3. The settings show on the right. Click **Add the stats overlay to this scene**. The replay and the heatmap are optional. If you want them, select **Drain replay** and **Ball heatmap**.

   ![The plugin settings](docs/step3.png)

4. Close the filter window. Move the overlay to a position that does not hide the flippers or the score.

   ![The stats overlay in the scene](docs/step4.png)

The overlay shows "Finding the flippers" until the plugin sees the flippers move.

To open the settings again, click the source, click **Filters**, then click **Pinball Vision**.

### More than one camera

The plugin sees all that the scene shows. Thus the filter must be on the scene, not on one camera.

1. Make a scene with the name "Cameras". Add the playfield camera and the score camera to it.
2. Make a second scene with the name "Stream". Add the "Cameras" scene to it as a source.
3. Stay in "Stream". In the **Sources** list, click "Cameras". Then click **Filters**.
4. Do steps 2 to 4 of [One video](#one-video). OBS adds the overlay to "Stream".

Use "Stream" for your stream.

Make the playfield and the score as large as you can. The plugin cannot read a very small score.

### Drain replay

![A slow motion replay of a drain on Sinbad](docs/replay.gif)

The replay shows the last seconds before a drain in slow motion. The picture follows the ball. At the end, it shows the full path of the ball.

### Heatmap

![A heatmap of one ball on Sinbad](docs/heatmap-sinbad.jpg)

![A heatmap of one ball on Dolly Parton](docs/heatmap-dolly.jpg)

The heatmap shows where the ball spent its time. It goes away after 6 seconds.

### Show the replay or the heatmap

Open the plugin settings and select **Drain replay**, **Ball heatmap**, or both. You do not add a scene or a source. The plugin shows them on top of the video that has the filter. If the filter is on one small camera, they show only in the area of that camera.

You decide when they show. Set a hotkey for each one:

1. In OBS, open **Settings** and select **Hotkeys**.
2. In **Filter**, type "Pinball Vision".
3. Click the field for the replay or the heatmap. Then push the key that you want.
4. Click **OK**.

![The three Pinball Vision hotkeys in the OBS settings](docs/hotkeys.png)

After a drain, wait approximately 5 seconds. Then push the key. Push it again to stop.

If you want them to show without a hotkey, open the plugin settings. Set **After a drain** to **Play the replay** or **Show the heatmap**.

The plugin then waits until the ball is over. If a ball save returns the ball, or if the ball continues to move, the replay and the heatmap do not show. The plugin also looks for the ball save light between the flippers. If that light flashes when the ball drains, the replay and the heatmap do not show. The wait is usually 6 seconds or less from the drain. The hotkeys do not wait for this.

Some drains do not have a replay, because the plugin did not see the ball for a sufficient time. Then the key does nothing.

The replay keeps the last 10 seconds of the playfield in memory. This uses a maximum of 120 MB. The heatmap and the replay also use more of your graphics card. If you do not select them, the plugin does not do this work.

If you added the replay or the heatmap as a source in an earlier version, that source continues to operate. While OBS shows that source, the plugin does not show a second one. To use the new method, remove the source and select the check box.

You can also show the replay in a small area of a scene. Add the **Pinball drain replay** source to a scene that is not the scene with the filter.

### Live ball trail

![The live ball trail behind the ball on Sinbad](docs/trail.jpg)

The live ball trail is a bright line that follows the ball during play. It uses the accent color from the **Appearance** settings. In a multiball, each ball has its own trail.

The trail is off until you turn it on. Set a hotkey for **Pinball Vision: turn the live ball trail on or off**, then push the key. Push it again to turn the trail off. The trail is always off when OBS starts. You do not add a source for the trail.

The plugin does not see the ball below ramps or behind other parts, so the trail has gaps there. The trail can also be a short distance behind a very fast ball. The top half of the playfield can start a few seconds after the bottom half. The trail uses more of your graphics card while it is on.

### Try it without a game

Add a **Media Source** and select a recording of a pinball game. Add the filter to that source.

### Select which stats to show

Open the filter settings and use **Show stats for**. You can select this ball, this player, this game, or everything since the last reset. The plugin always counts all four. **Reset the stats** sets all the counts to zero.

Use the check boxes below **Show on the stats overlay** to select the parts of the overlay. These parts are off until you select them:

- **Points per flip**
- **Time on this ball**
- **Ball saves**
- **Nudges**: how many times the game moved from a firm nudge
- **All players**: the score and the drains of each player. This part shows after two players have a turn.

When the plugin counts a drain, a line at the bottom of the overlay shows the type of drain for 8 seconds. If you selected **Drain replay**, the line also shows "Replay available" when the replay is ready. The line then stays until you play the replay, or until 30 seconds after the drain. If the replay plays without a hotkey, "Replay available" does not show.

If the overlay needs more space, the plugin increases the height of the **Pinball stats** source.

### Nudges

The plugin counts a nudge when the full game moves approximately 1/14 inch or more in the picture. The limit is higher during a flip, because the flippers also shake the game. The count changes a second or two after the nudge.

- Use a camera on its own stand. If the camera is attached to the game, the plugin cannot see a nudge.
- The plugin counts all firm movements of the game during a ball. It cannot tell a nudge from a hard hit on a flipper button.
- The plugin does not count soft nudges.
- If something moves the camera, that can also count as a nudge.

### Change the colors, the font and the words

![The Appearance settings](docs/appearance.png)

Open the filter settings and go to **Appearance**. The stats overlay, the heatmap and the replay use the same settings.

- Set the accent color, the background color and the text color.
- Set how much of the game shows through the stats background.
- Select a font that is installed on your computer.
- Type your own words for the drain types and for the title of the replay. If a field is empty, the plugin uses the standard words.

The **Defaults** button sets all the filter settings back to the standard values, not only the appearance.

### Make your own stats overlay

If you know HTML and CSS, you can change the full layout of the stats overlay:

1. In **Appearance**, click **Save a copy of the stats overlay to customize**.
2. Select a folder and a name. Keep "overlay.html" at the end of the name, so that the plugin can increase the height when necessary.
3. Open the copy in a text editor and change it. The comments in the file tell you where to start.
4. In OBS, open the properties of **Pinball stats**. Click **Refresh cache of current page**.

The plugin puts your copy in the scene for you. An update of the plugin does not change your copy.

### Show who is up

![A gold border around the card of the player who is up](docs/player-up.png)

If your stream shows Matchplay player cards, the plugin can put a gold border around the card of the current player. The names in this picture are not real.

1. Put the player cards in the scene that has the filter.
2. Open the filter settings.
3. Select **Gold border around the card of the player who is up**.

The stats overlay also shows the name of the player, with or without the border. The cards must show "Player #1", "Player #2" and so on, or be in one column in the order of play. The border does not show if the plugin does not know who is up.

### Make your own layout

You can show one value in a text source, or make your own overlay in HTML. The [plugin README](plugin/README.md) gives the names of the values.

## What to expect

- A drain shows approximately 4 seconds after the ball is gone. This delay prevents false drains.
- If the ball save light flashes when the ball drains, the ball counts as a save and not as a drain. If the game then shows that the ball is over, the plugin changes the save to a drain.
- The score shows after it increases a few times. This frequently takes 10 to 40 seconds.
- The plugin can read the score reels of many older games. On some games, the digits are too near each other and the plugin cannot read them. Jacks Open is one of these games.
- When score reels go past their highest number and start again at zero, the plugin adds the missing digit. For example, 98,370 and then 03,370 shows as 103,370. If the game has a "100,000" light near the reels, the plugin uses that light too. If you start the plugin after the reels started again, the score is 100,000 points too low until the next game.
- If score reels stay at zero for approximately 6 seconds, the plugin starts a new game and sets the "This game" stats to zero.
- On games with four score displays, a change of player shows a few seconds after the drain. If the plugin does not see the drain, the change shows after the new player scores.
- On games with one display, a change of player shows when the game shows all the scores. This can take 10 to 20 seconds.

## Limits

- The heatmap does not show each movement. The plugin can miss a very fast ball, or a ball below a ramp or a toy.
- The plugin cannot read the score on some games. The overlay then hides the score.
- The plugin can show a bonus value as the score for a short time.
- The ball number does not show if the plugin cannot read it and did not see the start of the game.
- Some games show the current player in one large score display. On these games, a change of player can look like a new game and set the "This game" stats to zero.
- Some games do not show who is up in a way that the plugin can read. Then the gold border and the player names do not show.
- During multiball, a drain counts only if no ball stays in play.
- The plugin does not see each ball save. A saved ball can count as a drain.
- The plugin finds the ball save light only if it is near the tips of the flippers. Some games have it in a different position.
- If the next ball starts very quickly, or if the next player tries the flippers immediately, the automatic replay or heatmap can stay off. Use the hotkey.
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
| `fetch*.py`, `t2_*` | Clips, labels, training rounds and tests of the newest ball model |
| `export_onnx.py` | Export of the models for the plugin |
| Other Python files | Experiments, labels and check images |

The [plugin README](plugin/README.md) tells you how to build the plugin. The repository does not contain the videos. `plugin/setup.ps1` downloads the build dependencies and the models.

## License

The source code and the flipper and ball models have the [MIT License](LICENSE). Other parts of the download have their own licenses: ONNX Runtime (MIT), DirectML (Microsoft license) and the PP-OCRv4 text models (Apache License 2.0). The license files are in the `data` folder of the plugin. OBS has the GPL license, version 2 or later.
