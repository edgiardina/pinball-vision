# Pinball Vision for OBS

This plugin reads a pinball video source. It counts flips, finds the type of each drain, and reads the score, the player and the ball number from the game display. It finds the flippers without setup. It does not use the internet, an account or an API key.

## Install

1. Close OBS.
2. Extract `pinball-vision.zip` into `C:\ProgramData\obs-studio\plugins`. Make the folder if it does not exist.
3. Open OBS.

The plugin operates on 64-bit Windows. It was tested with OBS 33.0.3. OBS 33 or later is necessary.

## Use

1. Right-click the source that shows the playfield. Select **Filters**.
2. Below **Effect Filters**, add **Pinball Vision**.
3. Click **Add the stats overlay to this scene**.

The plugin finds the flippers after the first few flips. It reports a drain approximately 4 seconds after the ball is gone. This delay prevents false drains.

## Select which stats to show

In the filter settings, use **Show stats for** to select this ball, this player, this game, or everything since the last reset. The plugin always counts all four. A change of this setting does not delete stats.

## Show one value as text

Add a text source and give it one of these names. The plugin writes the value into it.

| Name | Value |
|---|---|
| `pinball.score`, `pinball.player`, `pinball.ball` | Score, player and ball number of the current player |
| `pinball.points_per_minute`, `pinball.points_per_minute_this_ball` | Points for each minute of play |
| `pinball.points_per_flip` | Points for each flip |
| `pinball.ball_saves` | Number of balls that the game returned |
| `pinball.flips_left`, `pinball.flips_right`, `pinball.flips` | Number of flips |
| `pinball.flips_this_ball`, `pinball.flips_last_ball` | Flips for one ball |
| `pinball.last_drain` | Type of the last drain |
| `pinball.drains` | Number of drains |
| `pinball.drains_left`, `pinball.drains_center`, `pinball.drains_right`, `pinball.drains_other` | Number of drains of each type |
| `pinball.drain_left_pct`, `pinball.drain_center_pct`, `pinball.drain_right_pct` | Percentage of drains of each type |

## Make your own overlay

Each browser source in OBS receives a `pinballStats` event. The event contains all the values in the table, without the `pinball.` prefix.

```js
window.addEventListener('pinballStats', e => console.log(e.detail.flips_left));
```

`data/overlay.html` is an example.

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
3. Run `package.py` to make the zip file.

Run `build.bat` to build the test tool. Run `build.bat tools` to build the score tools.

## Make a release

GitHub builds the plugin after each push that changes code. Open the run on the **Actions** tab to download the test build.

A version tag makes a release:

1. Do the drain check on the test clips.
2. Run `git tag v0.1.1`. Use the new version number.
3. Run `git push origin v0.1.1`.

After you train the models again, make a new models release. Then change the release name in `setup.ps1` and the values in `data/models.sha256`.
