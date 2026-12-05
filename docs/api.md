# ESPBuddy API

ESPBuddy shows a character's face and lets any program on your network change it. Send JSON over HTTP to `http://espbuddy.local`, or to the device's IP address. There is nothing to log in to, except for changing Wi-Fi, the password and firmware.

For what the characters and expressions look like, and how to choose between them, see [the guide](guide.md). The device serves both, at `/guide` and `/api`, and as Markdown at `/guide.md` and `/api.md`.

## Show a face

```sh
curl --json '{"state":"happy"}' http://espbuddy.local/api/express
```

Pick a character and add a caption:

```sh
curl --json '{"character":"alley_cat","state":"curious","caption":"Hello there"}' http://espbuddy.local/api/express
```

Show something for 5 seconds, then go back to neutral:

```sh
curl --json '{"state":"surprised","duration_ms":5000}' http://espbuddy.local/api/express
```

Grow more annoyed the longer nobody responds:

```sh
curl --json '{"state":"annoyed","escalate":[{"after_ms":10000,"intensity":0.6},{"after_ms":45000,"state":"furious"}]}' http://espbuddy.local/api/express
```

Wink without changing anything else:

```sh
curl --json '{"gesture":"wink"}' http://espbuddy.local/api/express
```

| Field | Default | Meaning |
|---|---|---|
| `character` | the current one | Character id |
| `state` | the current one | A state or alias, such as `happy` or `annoyed` |
| `intensity` | the alias's own, else 0.7 | 0 to 1 |
| `duration_ms`, `then` | none, `neutral` | Show for this long, then change to `then` |
| `escalate` | off | `true` for a gentle ramp, or up to 4 steps with `after_ms` and a `state`, an `intensity` or both |
| `gaze` | `"auto"` | Or `{"x": -1..1, "y": -1..1}` |
| `gesture` | none | Play once |
| `speak` | off | `{"mode": "babble"}` moves the mouth; add `duration_ms` to stop by itself |
| `caption` | none | One line, up to 64 characters |
| `caller` | none | Your program's name, up to 32 characters, reported back by `/api/state` |
| `stay_awake` | `true` for `help` and `error` | Keep this face from idle sleep |
| `overrides` | none | Temporary changes to the character, in the same form as a recipe |

**A message with `state` replaces the whole expression.** Anything you leave out goes back to its default, except the character. **A message without `state`** changes only the fields it names.

The latest message wins. Send the same message again as often as you like: it restarts `duration_ms` but not the steps in `escalate`.

Mistakes are forgiven where possible. The reply lists them under `warnings`, and the rest of the message still applies. Only an unknown `state` (422) or unreadable JSON (400) changes nothing.

## See what is showing

```sh
curl http://espbuddy.local/api/state
```

```json
{
  "character": "alley_cat", "state": "curious", "requested_state": "curious",
  "intensity": 0.7, "caption": "Hello there", "caller": "",
  "state_ms": 1250, "last_message_ms": 1250, "asleep": false, "demo": false
}
```

## Play a demo reel

Every character and every expression, a second each, with captions. The page at `http://espbuddy.local/demo` has the same options as buttons.

```sh
curl -X POST http://espbuddy.local/api/demo
curl --json '{"characters":["alley_cat","cyclops"],"style":"every","step_ms":700,"title":"Meet the cast"}' http://espbuddy.local/api/demo
curl -X DELETE http://espbuddy.local/api/demo
```

| Field | Default | Meaning |
|---|---|---|
| `style` | `mix` | `mix` gives each expression to the next character in turn. `every` shows each character in every expression |
| `characters`, `states` | all | Lists of what to include |
| `step_ms` | 1000 | Time for each face, 200 to 10000 |
| `intensity` | 0.9 | 0 to 1 |
| `captions` | `both` | `both`, `character`, `expression` or `off` |
| `title` | none | Shown at the start and end |
| `shuffle`, `loop`, `speak`, `gestures` | `false` | Random order, play until stopped, move the mouth, add a gesture to each face |

The reply gives the number of `scenes` and the `seconds` they take. Afterwards the display goes back to what it showed. Any message to `/api/express` also stops the reel.

## See what is available

Every state with its aliases, every gesture, part and range, and a summary of each character:

```sh
curl http://espbuddy.local/api/catalog
```

Only the characters. Add `?full=1` for whole recipes, or an id for one:

```sh
curl http://espbuddy.local/api/characters
curl 'http://espbuddy.local/api/characters?full=1'
curl http://espbuddy.local/api/characters/cyclops
```

## Save your own characters

The easiest way is the Character Lab, at `http://espbuddy.local`. To do it from a program, send a recipe. Anything you leave out gets a default:

```sh
curl -X PUT --json '{"name":"Night Owl","parts":{"eye":"ring"},"palette":{"bg":"#0b0d10","eye":"#ffcc00"}}' http://espbuddy.local/api/characters/night_owl
curl --json '{"character":"night_owl","state":"sleepy"}' http://espbuddy.local/api/express
```

Saved characters work everywhere that built-in ones do. Saving one that is on the display shows the new version at once.

Delete a character. If it is on the display, it stays there until a caller picks another:

```sh
curl -X DELETE http://espbuddy.local/api/characters/night_owl
```

- An id is 1 to 32 lowercase letters, digits or `_`, and never changes. A name is 1 to 40 characters.
- Saving is strict: a value the device cannot use returns 422 and names the field, and nothing is saved.
- Built-in characters cannot be changed. The device holds 100 saved ones.
- To avoid overwriting someone else's change, send the character's `ETag` header back as `If-Match`, or `If-None-Match: *` to only create. If the character is not as you expected, you get 412.

## Settings

```sh
curl http://espbuddy.local/api/settings
curl -X PATCH --json '{"brightness":60,"default_character":"alley_cat"}' http://espbuddy.local/api/settings
```

| Setting | Meaning |
|---|---|
| `name` | The address is `http://<name>.local`. Lowercase letters, digits and hyphens |
| `default_character` | Shown when the device starts |
| `orientation` | 0, 90, 180 or 270 degrees. 180 by default, which is upright in the [printed enclosure](../enclosure/README.md) |
| `brightness` | 5 to 100 percent |
| `idle_minutes` | Before the face falls asleep; 0 for never |

If any value is wrong, nothing changes.

### Protected

These need the device password, in Base64, as a bearer token. Someone connected to the device's own hotspot does not need it.

```text
PASSWORD=$(printf %s 'the device password' | base64)
curl -X PUT -H "Authorization: Bearer $PASSWORD" --json '{"name":"My Wi-Fi","password":"its password"}' http://espbuddy.local/api/wifi
curl -X PUT -H "Authorization: Bearer $PASSWORD" --json '{"password":"a new device password"}' http://espbuddy.local/api/password
curl -X POST -H "Authorization: Bearer $PASSWORD" http://espbuddy.local/api/factory-reset
curl -H "Authorization: Bearer $PASSWORD" -H 'Content-Type: application/octet-stream' --data-binary @firmware.bin http://espbuddy.local/api/update
```

The device goes back to its old Wi-Fi if the new one does not work. `GET /api/wifi` says how it went, and `POST /api/wifi/networks` lists the networks nearby. Five wrong passwords block everyone for 30 seconds.

Firmware is checked before it is used, and the device answers nothing else while it arrives. Then it restarts. `GET /api/info` gives the running `build`, and `on_trial` while new firmware proves itself. If it fails, the device returns to the firmware before.

## Show a character to your users

A 480 × 480 PNG, neutral unless you name a state. Asking for a picture does not change the display.

```sh
curl -o /tmp/alley_cat.png http://espbuddy.local/api/characters/alley_cat/image
curl -o /tmp/alley_cat_happy.png 'http://espbuddy.local/api/characters/alley_cat/image?state=happy'
```

A web page served over plain HTTP can use the address directly:

```html
<img src="http://espbuddy.local/api/characters/alley_cat/image" width="96">
```

## About the device

```sh
curl http://espbuddy.local/api/info
```

Programs can find devices through the mDNS service `_espbuddy._tcp`.

## If your program cannot connect

On a Mac, apps need permission to reach devices on your network. If `curl` works but your own program reports "No route to host", allow it under System Settings > Privacy & Security > Local Network.

## Errors

```json
{"error": {"code": "invalid", "message": "is not a state or alias; GET /api/catalog lists them", "field": "state"}}
```

Web pages from other sites can show pictures, but cannot change the display or read replies.
