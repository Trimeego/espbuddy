# Beyond the desk: ideas for partners, kids and evenings

**Status:** ideas, 2026-12-05. Nothing here is committed scope. The architecture this needs is proposed in `docs/decisions/0002-life-mode.md`.

Developers like ESPBuddy because it shows what their agents are doing. This catalogue is about the rest of the house: partners, kids aged 8 to 13, and the developer after work. The aim is a buddy people still enjoy months later.

## What Buddy has to work with

- **Output:** a 4" 480 × 480 color screen and a dimmable backlight. Nothing else: no speaker in use and no LEDs. Every idea works silently.
- **Input:** capacitive touch with up to 2 fingers, checked every 25 ms, and Wi-Fi. No microphone, motion sensor, light sensor or clock chip.
- **Not built yet:**
  - Network time. There is no SNTP, so the device does not know the time of day.
  - Outbound HTTP.
  - A tap event stream (TRD §2.3).
- **Strengths:**
  - Every face is built from live parameters: 22 parameters, 21 states, 11 gestures and personality traits.
  - The Character Lab, Buddy's bill and feathers, swappable printed feet, and `/api/express` already exist.
- **Headroom:** about 15 ms of the 33 ms frame left for drawing, about 5.8 MB of unused flash, and about 4 MB of free PSRAM.
- **Laptop-closed test:** partners and kids have no always-on computer and no Home Assistant, so the fun has to run on the device. Scripts, Shortcuts and Home Assistant are extras for developer setups.
- **AI is optional and uses the user's own key** (Claude or Kimi):
  - The key is stored in device settings and always shown masked.
  - The device calls the API itself over TLS.
  - AI features are hidden when no key is set.
  - Nothing else depends on them.

## What the research says

1. **People bond with the face, and moods should come from the real world.** Pwnagotchi owners got attached because its moods tracked a real Wi-Fi environment.
2. **No guilt and no death.** Finch and Tamagotchi Paradise reward showing up and never punish a missed day.
3. **Catch up, don't simulate.** Animal Crossing and Neko Atsume work out what happened while you were away at the moment you come back.
4. **Lots of variety and things to discover.** Furby advertises over 600 responses and hidden modes.
5. **The core must survive without a company's server.** Moxie stopped working when its maker closed.
6. **Make everyday routines playful,** as Nintendo's Alarmo does with waking up.
7. Ideas only this device can do (★, built on faces made of live parameters) rank above ideas any screen could do.

## The ideas

**Tags:**
- **Who:** K = kids 8–13, P = partner, D = developer after hours.
- **Effort:** S, M or L.
- **Needs:** the enabling pieces P1–P8 at the end.
- Everything runs on the device unless tagged *host*.

### A. A buddy with a life

1. **Day rhythm.** Wakes at sunrise, yawns mid-afternoon, gets sleepy at the family's bedtime, sleeps overnight. *K P D · S · P1 P6*
2. ★ **Weather outfits.** Raincoat, sunglasses or scarf; shivers in the cold. A glance says whether to take a jacket. Weather comes from Open-Meteo, which needs no key. *P K · M · P3 P5*
3. **Seasons and holidays.** Hats and confetti; birthdays and anniversaries entered on the settings page. *P K · M · P1 P5*
4. ★ **Countdown excitement.** "9 sleeps to vacation". Excitement builds each day, and there is a party on the day. *K · S · P1*
5. **Moods with memory.** Petting builds affection; left alone, Buddy gets curious, then bored. Never sick, never dies. *K P · M · P2*
6. **Catch-up on return.** "A moth visited. You were gone 6 hours." Plus a tally for the day. *K · M · P1 P2*
7. **Dreams.** While asleep, a thought bubble cycles through the day: pets, wins, notes. *P D · M · P5*

### B. Touch toys

No network needed, and the cheapest delight.

8. **Stroke** for hearts and a happy wiggle. A long stroke melts Buddy into sleepiness. *K P · S · P4*
9. **Tickle** with quick taps: giggles, then dizziness. *K · S · P4*
10. **Boop the bill** for a honk face. The 100th boop is an easter egg. *K · S · P4*
11. **Flick** to spin Buddy into the existing `dizzy` state. *K · S · P4*
12. **Pull a feather** by dragging from the edge. Buddy looks embarrassed, and the feather grows back overnight. *K · S · P4*
13. **Peekaboo** with a palm over the screen. Needs testing on the GT911 touch chip. *K · S · P4*
14. **Secret gesture combinations,** with a "discovered" list on the web page. *K D · S · P2 P4*

### C. Games

Games are drawn mostly with the face, so they fit the drawing budget. Nothing Pong-like that draws a lot.

15. ★ **Emotion charades.** Buddy acts out one of its states; you pick the right one of 4 captions. It teaches emotions, and adults enjoy telling `smug` from `skeptical`. *K P · S–M*
16. ★ **Simon Face.** Buddy plays a sequence of winks, nods and glances; you repeat it with taps and swipes on its eyes and sides. *K D · M*
17. ★ **Blink reflex.** Tap the instant Buddy blinks, while it fakes you out. *K · S*
18. **Two-player duel.** One finger each side; the first to tap when Buddy looks surprised wins. *K P · S*
19. **Shell game.** A star hides behind one pupil, the eyes swap places, you pick. *K · S*
20. **Rock-paper-scissors with attitude.** Smug when it wins, embarrassed when it loses. *K · S*
21. **Magic 8-Duck.** Hold the bill, Buddy thinks, a fortune caption appears. *P K · S*

### D. Creating and collecting

★ This whole group works because faces are parameters.

22. **Kid mode in the Character Lab.** Simple sliders, a "surprise me" button, a name for your creation. *K · S–M*
23. ★ **Eggs and genetics.** Two characters produce a child that mixes their parameters, with random mutation. Rare traits include star pupils and two different eye colors. The egg hatches after several days of affection. Endless variety for almost no drawing cost. *K D · M · P2*
24. **Wardrobe unlocks, with the printed feet as a tie-in.** Unlock a digital top hat, then 3D-print the real one. *K D · M · P2 P5*
25. **Sticker book page** listing discovered gestures, characters and visitors. *K · S · P2*

### E. Family connection

This is the group partners will love.

26. ★ **Love notes from a phone** at `espbuddy.local/note`. Buddy holds a sealed envelope and looks eager, kept awake and bright, until someone taps it open. *P · S–M · P5*
27. **Doodle notes.** Draw on your phone and Buddy holds up the picture. *P K · M*
28. **"Thinking of you".** Tap Buddy's heart and another Buddy blushes, like a friendship lamp. Works on the same home network; between homes it needs a relay. *P · M · P8*
29. **Homework or focus buddy.** A focused face for 25 minutes, then a celebration on screen. No sound. *K D · S*
30. **Reading or chore streaks,** Finch style. Tap to log, earn accessories, no penalty for a missed day. *K P · M · P2*
31. *Host extra:* **"Mom's home!"** An iOS Shortcut runs when someone arrives home and calls `/api/express`. No firmware change. *P · S*

### F. Several buddies

32. **Buddies on the same home network:**
    - They find each other, glance at each other, yawn when the other yawns, and pass a ball between screens.
    - Use mDNS and HTTP. ESP-NOW is tied to the Wi-Fi channel and isn't needed on one network.

    *K · M · P8*
33. **Visits,** like Tamagotchi Connection. Your character walks over to a sibling's Buddy as a guest, with friendship levels and gifts. *K · M–L · P8*
34. **Visits between homes,** for colleagues' families or grandparents. Optional; it needs a relay, which the TRD puts out of scope. *L*

### G. Developers after hours

35. **Off duty.** Agent faces fade at the end of the day, and Buddy looks proud of the tasks finished. *host · D · S*
36. **Weekend personality.** Lazier traits on Saturdays and Sundays. *D · S · P1*

### H. Optional AI (the user's own Claude or Kimi key)

37. **A daily note** written from Buddy's weather and the day's events, shown as a speech bubble. *K P · M · P3*
38. **Twenty Questions.** Buddy guesses; you answer with on-screen Yes, No and Maybe buttons. *K P · M · P3*
39. **Ask Buddy.** Type a question on your phone and get a face and a caption back. *K · M · P3*

## Sound and voice add-ons (optional, no soldering)

None of the ideas above need sound. Audio is out of scope in the TRD. These add-ons plug into sockets the board already has.

### Speaker on P7 `speak`

- Community documentation says the speaker version of this board carries an NS4168 I2S amplifier, on I2S pins 1, 2 and 40.
- It is unverified whether this unit has the amplifier fitted.
- Plugging in a speaker needs no soldering. Whether that still counts as stock hardware is the owner's call.

### Voice commands on P1 (5 V and serial)

- **DFRobot Gravity DF2301Q:**
  - Offline voice-command recognition: 121 fixed commands, plus 17 you can teach it.
  - It has its own speaker output and a UART mode, and runs on 3.3–5 V.
  - Buddy receives a command ID ("hey buddy", "dance", "good night") and answers with its face; the module speaks or chimes its own reply.
- **Streaming real microphone audio over serial isn't practical.** Command words suit this socket.
- **DFPlayer Mini:** a serial-controlled MP3 player with its own microSD card, for chirps and honks only.
- **What it unlocks:** Furby-style voice commands, sound effects in games, and a gentle chirp when a love note arrives.
- **Check first:**
  1. **Console conflict.** The firmware's console is on UART0 (`CONFIG_ESP_CONSOLE_UART_DEFAULT=y`). If P1's TX/RX are the same lines as the USB serial chip, a module there collides with the console and with typing `setup` for recovery. The fix would be moving the console to the S3's built-in USB, or using the module only when USB data is unplugged.
  2. The socket's pin order, and whether its 5 V can supply the module.
  3. Getting the module's serial mode going. Forum users report command ID 0 from `getCMDID()`.
- **I²C on P1:**
  - In theory the S3 can route I²C to any pin, including P1's TX and RX, which are most likely GPIO43 and GPIO44.
  - But those lines are probably also wired to the USB serial chip, which keeps driving its line. That breaks I²C's pull-down signalling.
  - The board's real I²C bus (touch: SDA 19, SCL 45) is not on any connector. Reaching it would mean soldering.
  - So use the module in UART mode, not I²C. Check with a meter before wiring.

## Enabling pieces

| | Piece | Used by |
|---|---|---|
| P1 | Network time (SNTP) and a timezone setting | Everything that knows the time of day |
| P2 | Saved "life" state in LittleFS (affection, unlocks, streaks), with writes limited to spare the flash | Memory, collecting, streaks |
| P3 | Outbound HTTPS client | Weather, AI |
| P4 | More touch gestures: stroke, rapid taps, flick, drag from the edge, hold | Touch toys, games |
| P5 | Overlay parts, drawn like the bill and feathers: hats, raincoat, envelope, thought bubble | Outfits, notes, dreams |
| P6 | A life layer in `lib/director`, with modes (agents, life, game) | Everything on the device |
| P7 | Tap event stream | Host-side ideas only |
| P8 | Finding other buddies by mDNS, and messages between them | Several buddies |

## Suggested first slice

1. Network time, the day rhythm, and life mode taking over from idle sleep (P1, P6). Everything else builds on these.
2. Touch toys 8 to 12 (P4). Instant delight, no network.
3. Weather outfits (P3, P5).
4. Love notes from a phone (idea 26). The win for partners.
5. Emotion charades and blink reflex. The first games, drawn with the face only.

After that: eggs and genetics (idea 23), the hook that keeps people coming back, then buddies on the same network (idea 32).

## Sources

- Pwnagotchi: [evilsocket](https://evilsocket.net/2019/10/19/Weaponizing-and-Gamifying-AI-for-WiFi-Hacking-Presenting-Pwnagotchi-1-0-0), [Vice](https://www.vice.com/en/article/pwnagotchi-is-the-open-source-handheld-that-eats-wi-fi-handshakes)
- Finch: [Engadget](https://www.engadget.com/apps/this-self-care-virtual-pet-is-helping-me-get-my-act-together-160027169.html), [Slate](https://slate.com/technology/2026/09/finch-app-self-care-wellness-review.html)
- Tamagotchi Paradise: [Engadget](https://www.engadget.com/gaming/tamagotchi-paradise-trades-stressful-virtual-pet-parenting-for-nature-and-tranquility-130049511.html)
- Tamagotchi Connection: [Wikipedia](https://www.wikipedia.org/wiki/Tamagotchi_Connection)
- Animal Crossing's clock: [CheatCC](https://www.cheatcc.com/articles/the-wall-clock-is-the-game-how-animal-crossing-tells-time/)
- Neko Atsume: [GamesRadar](https://www.gamesradar.com/why-i-lovegames-keep-playing-without-me), [Kotaku](https://kotaku.com/1701255444)
- Furby 2023: [Hasbro](https://newsroom.hasbro.com/node/34061)
- Moxie shutdown: [Axios](https://www.axios.com/2024/12/10/moxie-kids-robot-shuts-down), [Popular Science](https://www.popsci.com/technology/moxie-robot-offline/)
- Nintendo Alarmo: [Engadget](https://www.engadget.com/gaming/nintendo/nintendo-alarmo-review-charming-yet-frustrating-194432214.html)
- Lovebox: [Lovebox](https://en.lovebox.love/products/lovebox-for-lovers)
- Stack-chan: [GitHub](https://github.com/stack-chan/stack-chan)
- Emo, Vector and Loona: [Keyi Robot](https://keyirobot.com/blogs/buying-guide/loona-vs-vector-vs-emo-which-robot-pet-is-right-for-you) (Keyi makes Loona)
- Guition 4848S040 hardware: [test suite](https://github.com/jeromedontdev/esp32-s3-4848s040-test-suite), [LCD Wizard](https://lcdwizard.com/boards/guition-4848s040-speaker)
- DF2301Q voice module: [DFRobot wiki](https://wiki.dfrobot.com/SKU_SEN0539-EN_Gravity_Voice_Recognition_Module_I2C_UART)
- ESP-NOW: [Random Nerd Tutorials](https://randomnerdtutorials.com/esp-now-esp32-arduino-ide/)
