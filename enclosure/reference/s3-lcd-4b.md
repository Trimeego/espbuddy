# Waveshare ESP32-S3-Touch-LCD-4B: measurements for the body

`model.py` uses these when `BOARD=s3-lcd-4b`. The first values came from Waveshare's own material on
2026-12-11. The user then **measured the module with calipers**, and those readings replaced the estimates
wherever they exist. Each value below says which it is.

## Sources

1. **Calipers on the module** (the user, 2026-12-11): thickness, the key caps, both USB-C ports, both mic
   holes, the charge LED and the speaker grille. Every position below is measured.
2. **2D drawing.** It comes in the "3D Model" download on the Resources page,
   <https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-4B/ESP32-S3-Touch-LCD-4B-20260115.zip>. The zip holds
   `ESP32-S3-Touch-LCD-4B-20260115.dwg` and the same drawing as a PDF, in third-angle projection (each side view
   has the glass toward the front view). It dimensions the outline, the window, the back's screws and header,
   but not the ports and keys. I scaled those from the PDF rendered at 600 dpi: 22.0 px/mm, checked against
   the drawing's 86.50 and 14.50.
3. **Dimension picture** on the docs page, <https://docs.waveshare.com/ESP32-S3-Touch-LCD-4B> ("Dimensions",
   `ESP32-S3-Touch-LCD-4B-details-size-*.webp`, 960 x 1053): front, right side and back views.
4. **Onboard resources picture** on the same page (`...-details-intro-*.webp`), a photo of the board's back
   with numbered callouts. The silkscreen labels in it name the parts on the edge, from top to bottom: MIC2,
   PWRKEY (13), BOOT (14), CHG (15), USB-OTG (10), USB TO UART (9), MIC1.
5. **Product photo** (`ESP32-S3-Touch-LCD-4B-1-*.webp`). With the picture upright, the two keys are on the
   right edge, in its upper half.
6. **Schematic**, <https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-4B/ESP32-S3-Touch-LCD-4B.pdf>.
   Downloaded but not needed for the mechanics.

There is **no reset key**. The docs list only "PWR and BOOT side buttons".

## The module

The module is a housed unit, not a bare board: a white back shell, glass on the front, and its own plastic key
caps over the switches.

| What | Value | Source |
|---|---|---|
| Outline | 86.50 x 86.50 | Drawing |
| Thickness | **14.5** | **Measured** (the drawing agrees; the docs picture says 14.00) |
| Corner radius | about 1.4 | Scaled from the drawing |
| Active area | 71.93 x 71.93, centred (7.29 from each edge) | Drawing |
| Back | Flat, with an 81.90 square cover outlined on it, 4 screws 74.00 x 70.00 apart, 2x10 header (2.0 mm pitch), PH2.0 battery socket | Drawing; the docs page has the header pitch and the socket |
| Snap clips | Inside the 81.90 cover line, so they stay within the 86.50 outline | Drawing |

## Positions

Distances along an edge are from the module's centre, positive upward (an edge reading from the bottom
minus 43.25, or 43.25 minus a reading from the top). Depths are the centre's distance behind the front of
the glass.

### Right edge (as you face the screen)

| Part | Along the edge | Behind the glass | Size | Source |
|---|---|---|---|---|
| MIC2 hole | +29.8 (13.5 from the top) | **6.75** | 1.1 round | **Measured** |
| **PWRKEY** (AXP2101 power key) | **+22.75** (20.5 from the top) | **6.5** | Cap 5.3 x 3.5, **0.9** proud of the edge | **Measured** (cap size from the drawing) |
| **BOOT** (GPIO0) | **+13.25** (30.0 from the top) | **6.5** | Same | **Measured** |
| Key travel to the click | **0.4** | | | **Measured** |
| CHG LED | +8.0 (35.3 from the top) | **6.75** | 1.1 round | **Measured** |
| **USB-C, USB-OTG** (ESP32-S3 native USB) | **-0.25** (43.0 from the bottom) | **8.0** | Housing opening about 9.6 x 3.9 | **Measured** |
| **USB-C, USB TO UART** | **-16.25** (27.0 from the bottom) | **8.0** | Same | **Measured** |
| MIC1 hole | -30.8 (12.5 from the bottom) | **6.75** | 1.1 round | **Measured** |

Which USB-C is which, and that PWRKEY is the upper key, comes from the silkscreen order in source 4.

The drawing's scaled values were: keys +23.0 and +13.5 at 7.2 deep, USB 0.0 and -15.1 at 8.25 deep, mics
and LED at 7.25 deep, caps 0.95 proud. The measured positions differ by up to 1.15 mm along the edge and
0.7 mm in depth. The mics and LED were right along the edge; only their depth changed.

### Left edge (as you face the screen)

| Part | Along the edge | Behind the glass | Size | Source |
|---|---|---|---|---|
| **Speaker grille** | **0.0** (centred) | **7.0** | **22 x 2** (along the edge x front to back) | **Measured** (the drawing shows 11 holes, 1 mm across, at 2 mm pitch) |

## How the body uses them

Every opening is as large as its job needs and no larger at the skin.

- **USB:** a slot through the side wall for each plug, 13.3 x 7.4 with 2.5 mm corners: 0.45 mm round the
  largest overmold the USB-C specification allows (12.35 x 6.5), nothing more. A 2.7 mm web between the
  slots at the measured 16.0 mm pitch.
- **Keys:** a captive slider per key, 4.0 mm shaft, 5.8 mm flange, 0.3 mm a side in its bore. At rest its
  inner face is 0.55 mm from the key cap (`BUTTON_GAP`), and its round end stands 2.0 mm proud of the body.
- **Pocket:** 0.35 mm a side, as on the 4848S040. The module can sit 0.35 mm toward the keys, which still
  leaves 0.2 mm of slack, or 0.35 mm away from them, which makes the push to click 1.3 mm out of the 2 mm.
- **Microphones:** a straight channel from each mic hole, 2.2 mm inside so the 12 mm run through the wall
  doesn't muffle the mic, narrowing at 45 degrees to a 1.6 mm hole at the skin. Pointed on top so it prints.
  Each tilts 30 degrees toward the front: straight out, it would cut into the screw pilot just above (MIC2) or
  below (MIC1) it. Tilted, it leaves 1.5 mm (MIC2) and 1.3 mm (MIC1) of wall to the pilot, and comes out as a
  small hole on the rounded edge by the face.
- **Charge LED:** a 1.6 mm channel tilted 45 degrees toward the front, halfway between straight out of the side
  and straight ahead. The LED shows from in front of Buddy and off to its side, through a small round hole on
  the rounded edge by the face. For its first 4.5 mm it runs beside the native USB slot, too close for a wall,
  so there it opens into the slot. That join is inside the body, and its roof falls to the slot at 45 degrees
  so it prints. Beyond it the channel has 2.85 mm of wall to the slot, and 1.25 mm to the BOOT slider's chamber.
- **Speaker:** nine slots across the left edge, 1.6 wide and 5.0 long (front to back), at 3.0 mm pitch, pointed
  on top for printing: a row of short rounded slots like the back's vents, 67 mm2 open against the grille's 44.
  They reach 1.8 mm beyond each end of the module's grille, and 1.5 mm in front of and behind it. Behind them
  a 1.5 mm deep chamber in the pocket wall, 25 x 4, sits over the whole grille, so slots and holes needn't line
  up. Its roof slopes at 45 degrees.

## Still from the drawing

| Parameter in `model.py` | Value | What to measure, if it matters |
|---|---|---|
| `CAP[0]`, `CAP[1]` | 5.3 x 3.5 | Each key cap, along the edge and front to back (the sliders' 5.8 mm flange covers some error) |
| `MODULE_R` | 1.4 | Corner radius, only if the module binds in its pocket |
