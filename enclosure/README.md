# ESPBuddy body

![Buddy in each hat, on duck feet and sneakers; below, the four outfits from the front and the side](preview.png)

| File in `print/` | Parts | Filament slots |
|---|---|---|
| `body.3mf` | Front, back, 2 ankle pins | 1 mint |
| `duck_feet.3mf` | Left and right | 3 yellow |
| `sneakers.3mf` | Left and right | 1 navy, 4 white |
| `hat_tuft.3mf` | Feather crest in two halves, its pin | 1 mint |
| `hat_party_hat.3mf` | Party hat, its pin | 1 pink, 2 white, 3 yellow |
| `hat_top_hat.3mf` | Top hat (upside down), its pin | 1 black, 2 red |
| `hat_propeller_cap.3mf` | Cap, propeller, retainer, its pin | 1 red, 2 yellow, 3 blue |
| `hat_crown.3mf` | Crown, its pin | 1 yellow, 2 red |
| `hat_baseball_cap.3mf` | Cap, ribbed core, its pin | 1 white, 2 blue |
| `hat_cat_ears.3mf` | Ears on a solid headband (lying on its front), its pin | 1 black, 2 pink |
| `cat_paws.3mf` | Left and right forelegs lying with the paws out front, pink beans underneath | 1 white, 2 pink |
| `hat_wizard_hat.3mf` | Grey wizard's hat with a sagging point, its pin | 1 grey, 2 black |
| `wizard_boots.3mf` | Left and right traveller's boots | 1 brown, 2 black |
| `hat_bike_helmet.3mf` | Helmet with vents and a visor, its pin | 1 red, 2 black |
| `bike_shoes.3mf` | Left and right, straps and dial | 1 white, 2 black, 3 red |
| `hat_hunter_cap.3mf` | Buffalo-check hunting cap with fleecy earflaps down (lying on its flat back, bill up), its pin | 1 red, 2 maroon, 3 black, 4 cream |
| `hat_hard_hat.3mf` | Ridged hard hat with a lightning-bolt badge, its pin. Goes with the traveller's boots | 1 yellow, 2 black |

Open in Snapmaker Orca and print in the pose given. No supports, except for the crest: turn on supports on the build plate only, for a few feather tips. The slicer owns the print settings.

## Measure first

These came from drawings and photos, not the real parts. They are the first lines of `model.py`.

| Value | Used | Source |
|---|---|---|
| Module | 86.5 x 86.5 x 13.6 | Vendor drawing |
| USB-C centre, below the module's middle | 9.25 | Scaled from a photo |
| USB-C centre, behind the glass | 8.5 | Scaled from a photo |
| Battery, at most | 67 x 50 x 11 | Common 3000 mAh sizes |
| Window edges, from the module's middle | 35.5 left, right and top; 34 bottom | The panel's black border, measured through the first print |

## Assemble

Needs four M3 x 16 screws.

1. Put the module in the front from behind, with USB-C at the opening on the right as you face the screen.
2. Optional battery: strap it to the two loops inside the back. Plug it into `BAT`, **after checking the plug's polarity with a meter** (see [Battery socket](#battery-socket)).
3. Screw the back on. Glue the pins in the body, flat side forward.
4. Sneakers and wizard boots need no ballast: Buddy stands on them as printed.
5. Press the feet on. If the face is not upright, set the orientation to 180 at `http://espbuddy.local/settings`.
6. Crest: glue its two halves together round its pin, flat side of the pin toward the front feathers.
7. Hats: glue each hat's pin into its base, flat side toward the front of the hat. Once the glue is set, the hat presses into the socket on top of the head and pulls out by hand, like the shoes. Put the propeller on the cap's post and glue the little round retainer on the post's tip, hole down. Keep glue off the propeller so it spins.
8. Bike shoes: fill the bores in the soles with 4.5 mm steel BBs and close each with a drop of glue. The cat paws need only a few: the forelegs reach back under Buddy, which keeps it up.
9. Baseball cap: glue the pin into the ribbed core, not the cap. The core stays in the head, and the cap presses down over its ribs. To wear it askew, sideways or backward, lift the cap, turn it, and press it back on: it has 12 places, 30 degrees apart.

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

## Waveshare ESP32-S3-Touch-LCD-4B body

The same body also fits the Waveshare 4B with `BOARD=s3-lcd-4b`. Each of its two USB-C ports gets a slot in the right
side. Its two side keys (PWRKEY above, then BOOT) are worked by two small captive sliders, each with a round end
2 mm proud of the body. Small holes let the two microphones hear and show the charge LED, and a row of slots in the
left side lets the speaker out. The measurements and their sources are in [reference/s3-lcd-4b.md](reference/s3-lcd-4b.md):
the keys, USB-C ports and speaker were measured on the module; the mic holes and the LED are still from the drawing.

```sh
BOARD=s3-lcd-4b .venv/bin/python check.py    # adds the slider checks
BOARD=s3-lcd-4b .venv/bin/python export.py   # writes build/body-s3-lcd-4b.3mf and build/button-slider.3mf only
BOARD=s3-lcd-4b .venv/bin/python render.py   # writes build/body-s3-lcd-4b-*.png and build/button-slider-print.png
```

Print the sliders upright, flange down, no supports. The shorter one is PWRKEY. To assemble:

1. Lay the front face down. From inside the pocket, push each slider out through its hole, round end first,
   until its flange sits in the wider part of the hole. PWRKEY is the upper hole, nearer the top of the head.
2. Tilt the front so its right side is lower, so the sliders rest out against their flanges. Nothing else holds them
   out yet, and a slider that has slid in would sit in the key cap's way. Put the module in from behind. Each key cap runs down a groove in the pocket wall and stops just behind its slider.
   The flange keeps the slider from coming out, the key cap keeps it from falling in, and the key's own spring
   pushes it back out.
3. Screw the back on as for the other board.

If a key stays pressed once the module is in (the face won't start, or it starts in download mode), sand the
slider's flange face a little.

## Change it

```sh
uv venv && uv pip install numpy scikit-image manifold3d
.venv/bin/python check.py    # fit, clearances, tipping, and hats: walls, overhangs, pins
.venv/bin/python export.py   # writes print/
.venv/bin/python render.py   # writes preview.png
```

The body, feet and pins are in `model.py`; the hats are in `hats.py` and the shoes in `shoes.py`, one function each.
A new pair of shoes goes in `SHOES` there; `export.py hat_cat_ears cat_paws` writes only the files named. A new hat goes in `HATS` there, built
round `glued_socket()` and sitting on the head at `SIT`. The checks then cover it, and the export gives it a file.

`baseball_cap()` takes a logo for its front panel. Anything in `private/` is ignored by git: if `private/logo.py`
is there, `export.py` also writes a cap with that logo into `private/`.
