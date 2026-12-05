# ESPBuddy body

![Duck feet above, sneakers below](preview.png)

| File in `print/` | Parts | Filament slots |
|---|---|---|
| `body.3mf` | Front, back, 2 ankle pins | 1 mint, 2 black |
| `duck_feet.3mf` | Left and right | 3 yellow |
| `sneakers.3mf` | Left and right | 1 navy, 4 white |

Open in Snapmaker Orca and print in the pose given. No supports. The slicer owns the print settings.

## Measure first

These came from drawings and photos, not the real parts. They are the first lines of `model.py`.

| Value | Used | Source |
|---|---|---|
| Module | 86.5 x 86.5 x 13.6 | Vendor drawing |
| USB-C centre, below the module's middle | 9.25 | Scaled from a photo |
| USB-C centre, behind the glass | 8.5 | Scaled from a photo |
| Battery, at most | 67 x 50 x 11 | Common 3000 mAh sizes |

## Assemble

Needs four M3 x 16 screws.

1. Put the module in the front from behind, with USB-C at the opening on the right as you face the screen.
2. Optional battery: strap it to the two loops inside the back. Plug it into `BAT`, **after checking the plug's polarity with a meter** (see [Battery socket](#battery-socket)).
3. Screw the back on. Glue the pins in the body, flat side forward.
4. Sneakers: fill the bores in the soles with 4.5 mm steel BBs and close each with a drop of glue.
5. Press the feet on. If the face is not upright, set the orientation to 180 at `http://espbuddy.local/settings`.

## Battery socket

The module is sold under several names; the board is a Guition ESP32-4848S040. Its back has three small sockets:

| Socket | Where | For |
|---|---|---|
| P6 `BAT`, 2-pin | Same edge as the 4-pin socket, beside the 2x4 header | **Battery** |
| P7 `speak`, 2-pin | The USB-C edge | Speaker. Not the battery |
| P1, 4-pin | Same edge as `BAT` | 5 V and serial. Not the battery |

`BAT` takes a 1.25 mm JST-type plug and one 3.7 V lithium cell with its own protection circuit. B+ is the pin nearer the 4-pin socket. Red and black are not standard on these plugs, so check with a meter. The board charges the cell from USB-C.

Sources:

- [Board photo with the labels](https://github.com/Figment-Sieve-Industries/esp32-4848s040-lab/blob/a5be6af18d5b9bf6c89c11b144d4eaa7bfe6d9a8/docs/images/esp32-4848S040C-back.jpg)
- [Vendor schematic, "Lithium battery charging"](https://github.com/Figment-Sieve-Industries/esp32-4848s040-lab/blob/a5be6af18d5b9bf6c89c11b144d4eaa7bfe6d9a8/docs/vendor/schematic-2.png)
- [Second board photo](https://homeding.github.io/boards/esp32s3/panel-4848S040.htm), from another owner

## Change it

```sh
uv venv && uv pip install numpy scikit-image manifold3d
.venv/bin/python check.py    # fit, clearances and tipping
.venv/bin/python export.py   # writes print/
```
