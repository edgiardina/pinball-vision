# Pinball Vision for OBS

This plugin reads a pinball video source. It counts flips, finds the type of each drain, and reads the score, the player and the ball number from the game display. It finds the flippers without setup. It does not use an account or an API key. It uses the internet only when you click **Check for updates**.

## Install and update

Refer to the [main README](../README.md#install).

## Use

1. Right-click the source that shows the playfield. Select **Filters**.
2. Below **Effect Filters**, add **Pinball Vision**.
3. Click **Add the stats overlay to this scene**.

The plugin finds the flippers after the first few flips. It reports a drain approximately 4 seconds after the ball is gone. This delay prevents false drains.

## Select which stats to show

In the filter settings, use **Show stats for** to select this ball, this player, this game, or everything since the last reset. The plugin always counts all four. A change of this setting does not delete stats.

## Show a heatmap after each drain

In the filter settings, set **After a drain** to **Show the heatmap**. To use only the hotkey, select **Ball heatmap**. The filter puts the heatmap on top of its own video. A scene or a source is not necessary.

After the ball is over, the heatmap covers the video for 6 seconds. If the next ball is in play, it goes away earlier. It shows a still picture of the playfield. The colors show where the ball spent its time. After a ball save, the plugin keeps the positions and adds the next ones.

- You can also use `data/heatmap.html` as a browser source. Do not put it in the scene that has the filter, because it hides the game from the plugin. While OBS shows this source, the filter does not show a second heatmap.
- The plugin follows the ball on the full playfield only when the heatmap, the replay or the live trail is on, or when a browser source has `heatmap` in its file name. This work uses more GPU time.
- A ball that stops counts for half a second only. A long hold on a flipper thus does not hide the other areas.
- The heatmap has gaps where a ramp or a toy hides the ball.

## Show one value as text

Add a text source and give it one of these names. The plugin writes the value into it.

| Name | Value |
|---|---|
| `pinball.score`, `pinball.player`, `pinball.ball` | Score, player and ball number of the current player |
| `pinball.points_per_minute`, `pinball.points_per_minute_this_ball` | Points for each minute of play |
| `pinball.points_per_flip` | Points for each flip |
| `pinball.ball_saves` | Number of balls that the game returned |
| `pinball.nudges`, `pinball.nudges_this_ball` | Number of firm nudges |
| `pinball.flips_left`, `pinball.flips_right`, `pinball.flips` | Number of flips |
| `pinball.flips_this_ball`, `pinball.flips_last_ball` | Flips for one ball |
| `pinball.ball_seconds` | Seconds of play on this ball |
| `pinball.name` | Name of the current player, from a player card in the video |
| `pinball.last_drain` | Type of the last drain |
| `pinball.drains` | Number of drains |
| `pinball.drains_left`, `pinball.drains_center`, `pinball.drains_right`, `pinball.drains_other` | Number of drains of each type |
| `pinball.drain_left_pct`, `pinball.drain_center_pct`, `pinball.drain_right_pct` | Percentage of drains of each type |

## Make your own overlay

Each browser source in OBS receives a `pinballStats` event. The event contains all the values in the table, without the `pinball.` prefix. It also contains `players`, a list with the `player`, `name`, `score`, `points_per_minute`, `flips`, `drains` and `play_seconds` of each player.

```js
window.addEventListener('pinballStats', e => console.log(e.detail.flips_left));
```

`data/overlay.html` is an example.

The event also contains `look`, with the Appearance settings that the user changed: `accent`, `background`, `text`, `opacity`, `font`, `left`, `center`, `right` and `replay_title`. A setting that has the standard value is not in `look`.

After a drain, each browser source also receives a `pinballHeatmap` event. It contains the picture, the heat grid, the player, the ball number and the type of the drain. The ball number is 0 if the plugin does not know it. `data/heatmap.html` is an example.

## Limits

- The video must show the game display. Without it, the plugin shows only flips and drains.
- The plugin finds the score after the score increases a few times. A change of player shows after the new player scores a few times.
- The plugin shows the ball number only if it can read it or if it saw the start of the game.
- During multiball, a drain counts only if no ball stays in play.
- A computer without a DirectX 12 GPU is too slow for a 60 fps source.

## Build

You need Visual Studio with the C++ tools, PowerShell 7 and Python.

1. Run `setup.ps1`. It downloads the OBS headers, ONNX Runtime, DirectML and the models.
2. Run `build.bat plugin` to build the plugin.
3. Run `package.py` to make the zip file and the installer.

Run `build.bat` to build the test tool. Run `build.bat tools` to build the score tools.

## Make a release

GitHub builds the plugin after each push that changes code. Open the run on the **Actions** tab to download the test build.

A version tag makes a release:

1. Do the drain check on the test clips.
2. Run `git tag v0.1.1`. Use the new version number.
3. Run `git push origin v0.1.1`.

After you train the models again, make a new models release. Then change the release name in `setup.ps1` and the values in `data/models.sha256`.
