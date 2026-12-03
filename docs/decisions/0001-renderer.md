# 1. Faces are drawn by a purpose-built renderer

**Status:** accepted, 2026-12-03

## Decision

Faces are drawn by `lib/face/canvas.*`, a small renderer with the browser canvas's commands. Character Lab drawing code ports to it almost line by line. ThorVG was the fallback and is not needed.

- **Frame rate target:** 30 fps. The panel refreshes at 61 Hz, and a new frame shows on every second refresh.
- **Image tolerance:** no 3 × 3 block of wrong pixels anywhere in the picture. A pixel is wrong if any color channel is more than 40 (of 255) away from the Lab's. This ignores edge smoothing, but it catches a missing eye highlight, which a plain count of wrong pixels did not. Run `tools/compare.sh`.
- **Drawing runs on core 1.** The display interrupt, Wi-Fi, web server and flash writes stay on core 0.
- **Each frame is redrawn in strips** in internal memory. Only columns that changed are copied to the frame buffer.

## Measurements

Five faces, 4 seconds each: Friendly Companion in `love`, Kawaii Pet in `happy` and `angry`, Tactical Visor in `excited`, and Cyclops in `error` with glitch bars on every frame. A web client downloaded at about 700 KB/s throughout. A repeat that alternated downloads and uploads gave the same frame rates, also with no late frames.

| Load | Frames per second | Late frames | Average drawing time | Slowest frame to draw |
|---|---|---|---|---|
| Wi-Fi only (two runs) | 30.4 | 0 of 1,218 | 17 to 18 ms | 31 ms |
| Wi-Fi, and a 4 KB file saved every 0.5 s | 30.4 | 0 of 609 | 18 ms | 31 ms |
| Wi-Fi, and continuous writing to the spare firmware slot | 30.4 | 0 of 609 | 18 ms | 30 ms |

There are 33 ms to draw each frame. By eye, the picture was steady, with no tearing, leftover patches or shifting.

What made the difference, measured with four faces (Cyclops was added afterward):

| Change | Frames per second with Wi-Fi traffic | Late frames |
|---|---|---|
| First version | 27.2 to 27.8 | about 20% |
| Network tasks pinned to core 0 | 30.0 to 30.2 | about 2% |
| Copying only what changed | 30.4 | 0 |

## Watch

- **Changing character is the slowest frame**, because a new background redraws everything. It takes up to 31 of the 33 ms.
- **Internal memory:** free memory fell as low as 39 KB, during uploads and downloads. The renderer's work space, which is larger than these faces need, can be reduced, and later features should put large buffers in PSRAM.
- Glitch bars are random, so they were tested on the panel but not in the image comparison.
- Not every part is ported yet. Phase 2 has to repeat these measurements with every character and state.
