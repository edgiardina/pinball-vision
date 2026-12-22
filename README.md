# Pinball Vision

An OBS plugin that reads a pinball video source. It counts flips, finds the type of each drain, and reads the score, the player and the ball number. It does not need setup for each game. It does not use the internet, an account or an API key.

The [plugin README](plugin/README.md) tells you how to install, use and build the plugin.

## Contents

| Path | Contents |
|---|---|
| `plugin/src` | C++ engine, OBS filter and test tools |
| `plugin/data/overlay.html` | Stats overlay |
| `net.py`, `train.py`, `ball_train.py` | Training of the flipper and ball models |
| `export_onnx.py` | Export of the models for the plugin |
| `cmpc.py`, `cmp.py` | Comparison of the results with drains that were checked by eye |
| Other Python files | Experiments, labels and check images |

## Files that are not in this repository

The repository does not contain the videos, the trained models or the build dependencies. The plugin does not operate without these model files in `plugin/data`:

- `flippers.onnx` and `ball.onnx`: `export_onnx.py` makes these files from the trained weights in `out`.
- `text_find.onnx` and `text_read.onnx`: these are the PP-OCRv4 detection and recognition models from the `rapidocr_onnxruntime` 1.4.4 package.
