# 5. First run: the duck sets itself up, and dozes in the box

**Status:** accepted, 2026-12-06.

## Context

Devices are flashed and tested before they go to their owners, but without a Wi-Fi network. Until now, a device with
no network opened its hotspot and covered the face with a text card: the hotspot's name and password. That card was the
first thing a new owner saw. A device also has to survive shipping on its battery, and the touchscreen's interrupt pin
is not connected, so a deep sleep could only end with the reset button or a power cycle.

## Decision

1. **The duck walks the owner through setup.** `lib/director/first_run.{h,cpp}` is a small state machine, tested on
   the computer. It runs while the saved `setup` key is not `done`. Steps: wake, hello, "Boop my bill!", a QR code
   that joins the hotspot, a QR code for the setup page once a phone joins, joining, "Oops" with the reason and a
   retry, a celebration, then a QR code for the app at `http://<name>.local`. It ends asking for the place, for the
   weather.
2. **The director stays the only owner of what is showing.** Each scene is a message from the caller `Buddy`, through
   `Director::express`. A program's message still wins, and the next scene takes over again.
3. **QR codes are drawn by the canvas.** A code has hundreds of modules, more than the canvas's 128 shapes, so
   `Canvas::fill_grid` fills a whole grid as one shape with crisp edges, at any of the four turns. The encoder is
   Nayuki's QR Code generator (MIT), in `lib/qr`.
4. **A doze, not deep sleep.** `src/doze.cpp` turns the backlight off, puts the panel controller to sleep, stops the
   pixel stream, stops Wi-Fi, and lets the chip sleep lightly between looks at the touchscreen every 100 ms. A touch
   restarts the panel and Wi-Fi in about a second, without a restart, and the eyes open. It dozes:
   - from the start, after **Pack for shipping** on the app's hidden maker page;
   - when the first run has had nobody around for 10 minutes;
   - when two fingers close the eyes. `POST /api/sleep` still closes them with Wi-Fi on, so the app can open them.
5. **A flat battery lands in the same place.** The flag is saved, so plugging in USB-C after the battery runs out
   boots into the first run.
6. **Devices set up before this never see it.** At startup, a device with a saved network is marked `done`.

## Consequences

- While dozing, the device cannot be reached over Wi-Fi. Messages from programs wait until a touch.
- Power management is on (`CONFIG_PM_ENABLE`, tickless idle). Awake, the chip runs at 240 MHz as before, and frame
  rate is unchanged at 30 per second.
- How long a doze lasts on the battery is not measured yet. The battery charger may also switch off at very low draw;
  then the device stays off until USB power, and still starts the first run.
- `POST /api/first-run` forgets settings, Wi-Fi, password and place but keeps characters, for testing the first run
  again and again. `POST /api/doze` dozes on request, optionally waking by itself, for testing without a finger.

## Alternatives considered

- **Deep sleep with a timer that wakes it to look for a touch.** Every look would restart the firmware and the
  panel, a second or more of full power each time, and the screen would flash.
- **Keep the text card.** It works, but it is a setup screen, which is what the owner should not meet first.
