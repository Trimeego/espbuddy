# ESPBuddy API

ESPBuddy shows a character's face and lets any program on your network change it. Send JSON over HTTP to `http://espbuddy.local`, or to the device's IP address. There is nothing to log in to.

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
  "state_ms": 1250, "last_message_ms": 1250, "asleep": false
}
```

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
