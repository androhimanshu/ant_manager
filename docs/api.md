# API reference

- [Basics](#basics)
- [Endpoints](#endpoints)
- [Act on one phone](#act-on-one-phone)
- [Act on several phones](#act-on-several-phones)
- [List phones](#list-phones)
- [Check a public IP](#check-a-public-ip)
- [Open page](#open-page)
- [Touch commands](#touch-commands)
- [Loops](#loops)
- [Connect a Wi-Fi phone](#connect-a-wi-fi-phone)
- [Server status](#server-status)
- [Status codes](#status-codes)
- [Client examples](#client-examples)

## Basics

The default address is `http://<computer-ip>:8765`. The dashboard shows yours at the top. **API HELP** has commands filled in with your own address.

**Methods.** `GET` and `POST` do the same thing on every endpoint, so an action also works as a plain link or bookmark. Prefer `POST` for actions, because browsers and chat apps can open links on their own.

**Parameters.** Send them in the URL (`?delay=5&ip=1`) or as a JSON object in the body. If a name is in both, the body wins. For on/off options, `1`, `true` and `yes` mean on.

**Responses** are JSON, except for the empty reply to `OPTIONS`. Check the `ok` field to see whether the request worked.

**API key.** If one is set, every request needs it, as a header or a parameter. The header is better, because URLs often end up in logs and browser history.

```bash
curl -H 'X-API-Key: YOUR_KEY' http://192.168.1.10:8765/api/devices
```

```bash
curl 'http://192.168.1.10:8765/api/devices?key=YOUR_KEY'
```

**Limits.** Requests can be up to 1 MiB. Up to 64 actions and lookups run at once, and any more wait in a queue. Each connection carries one request.

## Endpoints

| Path | What it does |
|---|---|
| `/api/devices` | Lists phones |
| `/api/devices/{serial}/toggle` | Flips airplane mode |
| `/api/devices/{serial}/enable` | Turns airplane mode on |
| `/api/devices/{serial}/disable` | Turns airplane mode off |
| `/api/devices/{serial}/cycle` | On, wait, off |
| `/api/devices/{serial}/ip` | Checks the public IP now |
| `/api/devices/{serial}/url` | The page open in Chromium |
| `/api/urls/stream` | Sends every page change as it happens |
| `/api/devices/{serial}/{list, find, at}` | Reads what is on Chromium's screen |
| `/api/devices/{serial}/{tap, swipe, type}` | Taps, swipes or types in Chromium |
| `/api/loops` | Lists the saved loops |
| `/api/devices/{serial}/loop` | How the loop on this phone is doing |
| `/api/devices/{serial}/loop/{start, stop}` | Starts or stops a loop |
| `/api/all/{action}` | Runs any of the four actions on several phones |
| `/api/connect`, `/api/disconnect` | Connects or disconnects a Wi-Fi phone |
| `/api/health` | Server status |
| `/` or `/api` | Version and list of endpoints |

Paths are case-sensitive. A Wi-Fi phone's serial contains a colon, such as `192.168.1.50:5555`, and works as it is.

## Act on one phone

`POST /api/devices/{serial}/{toggle|enable|disable|cycle}`

| Parameter | Default | Meaning |
|---|---|---|
| `delay` | The Cycle wait setting | Seconds to stay in airplane mode. Only used by `cycle`. |
| `ip` | off | Wait for the phone's new public IP and include it. Applies when the action leaves airplane mode off. |
| `async` | off | Reply immediately, without waiting for the result. `ip` is ignored. |

```bash
curl -X POST 'http://localhost:8765/api/devices/FAKE3/cycle?delay=1&ip=1'
```

```json
{
    "action": "cycle",
    "airplane": false,
    "device": "Samsung SM-A546E",
    "duration_ms": 1090,
    "error": null,
    "method": "cmd connectivity",
    "ok": true,
    "public_ip": "106.192.3.200",
    "public_ip_before": "106.192.3.200",
    "serial": "FAKE3",
    "source": "api:127.0.0.1"
}
```

| Field | Meaning |
|---|---|
| `ok` | `true` if the phone confirmed the change |
| `airplane` | State after the action: `true` on, `false` off, `null` unknown |
| `duration_ms` | Time taken, including any wait behind another action on the same phone. The IP lookup is not included. |
| `error` | What went wrong, or `null` |
| `method` | How it was switched, or `null` if it failed |
| `public_ip_before` | Last known IP before the action, or `null` |
| `public_ip` | IP after the action. Only present with `ip=1`, when airplane mode ended up off. `null` if no address was found. |
| `device`, `serial`, `action`, `source` | The phone, the action, and who asked for it |

If the request is refused before it reaches the phone, only `ok`, `error`, `serial` and `action` are returned.

**A successful action can still have `"public_ip": null`.** It means airplane mode worked but the phone didn't get back online in time.

**Timeouts.** With `ip=1` the app keeps looking for about 30 seconds after airplane mode turns off, and a slow last attempt can add more. In a test on real phones without internet, most requests took 30–45 seconds, and overlapping requests to the same phone took up to 84 seconds. Give your client a timeout of at least 120 seconds, plus `delay`.

With `async=1` the reply is `202`. It only means the request was accepted, and is sent even if the serial is wrong. Check `last_ok` in `/api/devices` for the result.

```json
{
    "action": "cycle",
    "ok": true,
    "queued": true,
    "serial": "FAKE3"
}
```

## Act on several phones

`POST /api/all/{toggle|enable|disable|cycle}`

All chosen phones run at the same time.

| Parameter | Default | Meaning |
|---|---|---|
| `serials` | Every online phone | Serials separated by commas |
| `delay` | The Cycle wait setting | As above |
| `async` | off | As above |

`ip=1` is not supported here. Read the new addresses from `/api/devices` afterwards.

```bash
curl -X POST 'http://localhost:8765/api/all/enable?serials=FAKE1,FAKE4'
```

```json
{
    "action": "enable",
    "ok": false,
    "results": [
        {
            "action": "enable",
            "airplane": true,
            "device": "Realme RMX3782",
            "duration_ms": 28,
            "error": null,
            "method": "cmd connectivity",
            "ok": true,
            "public_ip_before": "106.192.1.200",
            "serial": "FAKE1",
            "source": "api:127.0.0.1"
        },
        {
            "action": "enable",
            "error": "device is unauthorized",
            "ok": false,
            "serial": "FAKE4"
        }
    ],
    "succeeded": 1,
    "total": 2
}
```

**If any phone fails, `ok` is `false` and the status code is `500`,** even though the others succeeded. Read `results` before retrying, especially with `toggle`, or you will flip the successful phones back. If no phones are online, `total` is `0` and `error` is `no online devices`.

## List phones

`GET /api/devices`

This returns what the app already knows, so it is fast and safe to call often. Phone details are refreshed every 4 seconds by default.

```json
{
    "devices": [
        {
            "actions_failed": 0,
            "actions_ok": 0,
            "airplane": false,
            "android": "14",
            "battery": 41,
            "busy": false,
            "charging": true,
            "last_action": "",
            "last_message": "",
            "last_ok": null,
            "manufacturer": "Realme",
            "model": "RMX3782",
            "online": true,
            "public_ip": "106.192.1.200",
            "public_ip_checking": false,
            "public_ip_error": null,
            "sdk": 34,
            "serial": "FAKE1",
            "state": "device",
            "title": "Realme RMX3782",
            "transport": "usb"
        }
    ],
    "ok": true
}
```

| Field | Meaning |
|---|---|
| `serial` | The ID to use in other requests |
| `title`, `manufacturer`, `model` | The phone's name. `title` is the one shown on the dashboard. |
| `state` | State from ADB: `device` (ready), `unauthorized`, `offline`, `no permissions` and others |
| `online` | `true` when `state` is `device` |
| `transport` | `usb` or `wifi` |
| `android`, `sdk` | Android version and API level |
| `battery`, `charging` | Percent, or `null` if unknown, and whether it is on power |
| `airplane` | `true` on, `false` off, `null` unknown |
| `busy` | An action is running |
| `public_ip` | Last known address, or `null` |
| `public_ip_checking` | A lookup is running |
| `public_ip_error` | Why the last lookup failed, or `null` |
| `last_action`, `last_ok`, `last_message` | The most recent action and its result |
| `actions_ok`, `actions_failed` | Totals since the app found the phone |

Online phones come first, then they are sorted by name.

## Check a public IP

`GET /api/devices/{serial}/ip`

Looks the address up on the phone and waits for the answer. For a value the app already has, use `/api/devices`.

```json
{
    "ok": true,
    "public_ip": "106.192.1.200",
    "serial": "FAKE1"
}
```

If the lookup fails, the status is **still `200`**, with `ok` set to `false`, `public_ip` set to `null`, and `error` set to `airplane mode is on` or `no internet connection`. An unknown serial returns `404`.

## Open page

These need the custom Chromium build, and **always an API key**. If none is set, the reply is `403`.

`GET /api/devices/{serial}/url`

```json
{
    "foreground": true,
    "incognito": false,
    "ok": true,
    "running": true,
    "serial": "SERIAL",
    "title": "Example Domain",
    "url": "https://example.com/"
}
```

| Field | Meaning |
|---|---|
| `running` | `false` if Chromium is closed or can't report its page |
| `foreground` | `true` if Chromium is in front on the phone |
| `url` | The address, up to 8192 characters, or `null` if no page is shown |
| `title` | The page's title, which often follows shortly after the address |
| `incognito` | `true` for an incognito tab |

If a key is set, `/api/devices` has the same fields for each phone, in `page`.

### Follow changes live

`GET /api/urls/stream`

The connection stays open. It sends the current page of every phone, then one line for each change. Add `?serial=SERIAL` for one phone only.

```bash
curl -N -H 'X-API-Key: YOUR_KEY' http://localhost:8765/api/urls/stream
```

```
data: {"foreground":true,"incognito":false,"running":true,"serial":"SERIAL","title":"Example Domain","url":"https://example.com/"}
```

Lines starting with `:` only keep the connection alive. The format is server-sent events, so a web page can use `new EventSource(".../api/urls/stream?key=YOUR_KEY")`. If changes follow each other very quickly, some in between may be left out, but the last one always arrives.

## Touch commands

`POST /api/devices/{serial}/{list|find|at|tap|swipe|type|tabs|tab|close_tab}`

These work only with the custom Chromium build that has touch commands, while it is open on the phone's screen. **They always need an API key.** If none is set, the reply is `403`.

| Command | Parameters | What it does |
|---|---|---|
| `list` | `all=1` to include what is off screen | Lists what can be tapped |
| `find` | `text`, optional `index`; or `element` | Reports where an element is |
| `at` | `x`, `y` | Reports what is at a point |
| `tap` | `text`, optional `index`; or `element`; or `x`, `y` | Taps an element, scrolling to it if needed, or a point |
| `swipe` | `direction`: `up` or `down` | Swipes once. `up` moves further down the page. |
| `type` | `text` | Types into the text box that has the focus |
| `tabs` | | Lists the open tabs in `tabs`, each with `number`, `id`, `title`, `url` and `current` |
| `tab` | `text`, optional `index`; or `number`; or `id` | Switches to the tab whose address or title has the text, or to the one with that place or id |
| `close_tab` | The same as `tab` | Closes that tab, without asking |

`index` picks one of several matches and starts at 1. `element` is the `id` of an element from `list` or `find`. Coordinates are screen pixels. `text` can have up to 500 characters on one line. Send it in the body, so it doesn't end up in logs.

```bash
curl -H 'X-API-Key: YOUR_KEY' http://localhost:8765/api/devices/SERIAL/list
```

```bash
curl -H 'X-API-Key: YOUR_KEY' http://localhost:8765/api/devices/SERIAL/tap -d '{"text": "Sign in"}'
```

```json
{
    "command": "tap",
    "device": "Realme RMX3782",
    "duration_ms": 2140,
    "error": null,
    "ok": true,
    "reply": "tap at 309,1644: 67 ms, no drift on link \"Sign in\", swipes: 1",
    "serial": "SERIAL",
    "source": "api:127.0.0.1"
}
```

`reply` is Chromium's own answer. `list` and `find` also return `elements`:

| Field | Meaning |
|---|---|
| `x`, `y` | A point to tap |
| `kind` | `link`, `button`, `text box`, `checkbox`, `option`, `Chromium button` and others |
| `name` | Its text, cut after 80 characters, or `null` |
| `id` | Its ID, such as `1f0c9a3e`, or `null` for plain text and with older Chromium builds. See [Tap an element by ID](user-guide.md#loops). |
| `areas` | One or more rectangles with `left`, `top`, `right`, `bottom` |
| `state` | `visible`, `covered`, `hidden` or `off screen` |
| `selected`, `disabled` | `true` or `false` |
| `line` | The line these were read from |

**Timing.** The reply comes when the phone has finished. Typing takes about 0.2 seconds per character. A `tap` by text can take 45 seconds. Commands for the same phone wait for each other, so allow at least 120 seconds.

**Errors.** `400` means a parameter is wrong. `409` means the phone or Chromium isn't ready, for example because Chromium is in the background. `500` means the command failed, for example because the text was not found.

There is no version of these commands for all phones at once.

## Loops

Runs [loops](user-guide.md#loops) made in the LOOPS window. They need an API key.

```bash
curl -H 'X-API-Key: YOUR_KEY' -X POST 'http://localhost:8765/api/devices/SERIAL/loop/start?name=My%20loop&rounds=5'
curl -H 'X-API-Key: YOUR_KEY' http://localhost:8765/api/devices/SERIAL/loop
curl -H 'X-API-Key: YOUR_KEY' -X POST http://localhost:8765/api/devices/SERIAL/loop/stop
```

`rounds` is optional and replaces the saved number. `0` means until stopped. Starting and stopping answer immediately with status 202, so ask for the status to see how it goes:

```json
{
  "ok": true,
  "serial": "SERIAL",
  "status": {
    "running": true, "loop": "My loop",
    "round": 2, "rounds": 5, "step": 4, "steps": 5,
    "doing": "Tap \"Check transaction\"", "skipped": 0, "condition": null,
    "results": ["done", "done", "done", "", ""], "pausing": false, "captcha": false,
    "ok": null, "error": null,
    "started": "2026-12-24T17:38:36", "ended": null,
    "step_started": "2026-12-24T17:39:10.214"
  }
}
```

When it has ended, `running` is false, `stopped` tells whether it was stopped on request, `ok` is true if every round was completed, and `error` holds the round, the step and the reason if it failed. `condition` is the answer of the last If, or `null` if there was none.

`results` has one entry per step, for the current round: `done`, `yes` or `no` for an If, `skipped`, `failed`, `stopped`, or empty if it didn't run. `pausing` is true between two rounds. `captcha` is true while the loop waits for a person to complete a CAPTCHA on the phone. While a step runs another loop, everything is still about the first loop, only `doing` says what the other one is doing: `"Login", round 1 of 2, step 3 of 5: Swipe up`.

| Status | Meaning |
|---|---|
| 400 | The loop has a mistake, or `rounds` is not a valid number |
| 403 | No API key is set in Settings |
| 404 | No such phone or loop |
| 409 | The phone is offline or already runs a loop, or there is nothing to stop |

`GET /api/loops` returns every loop with its steps, **including typed text and commands**. Loops can't be created or changed through the API.

## Connect a Wi-Fi phone

`POST /api/connect?address=192.168.1.50:5555`

`POST /api/disconnect?address=192.168.1.50:5555`

For `connect`, port 5555 is used if you leave it out. The reply has `ok` and `message`, which is ADB's own text. A failure returns `500`, and a missing address returns `400`. Read [Wi-Fi phones](user-guide.md#wi-fi-phones) before toggling one.

## Server status

`GET /api/health`

```json
{
    "devices": 4,
    "ok": true
}
```

`devices` counts every phone the app can see, including ones that aren't ready.

## Status codes

| Code | Meaning | What to do |
|---|---|---|
| `200` | Done | For `/ip`, also check `ok` |
| `202` | Accepted with `async=1` | Check the result later |
| `204` | Reply to a browser's `OPTIONS` check | Nothing |
| `400` | Unsupported method, broken request, or missing `address` | Fix the request |
| `401` | API key missing or wrong | Send the right key |
| `403` | Touch command or page address, but the server has no API key | Set a key in Settings |
| `404` | Unknown path or serial | Check `/api/devices` |
| `409` | The phone isn't ready, for example `device is unauthorized` | See [Troubleshooting](troubleshooting.md#phones) |
| `413` | Request larger than 1 MiB | Send less |
| `500` | The action failed on the phone, or on at least one phone in a group | Read `error` or `results` |

Errors look like this:

```json
{
    "action": "toggle",
    "error": "device is unauthorized",
    "ok": false,
    "serial": "FAKE4"
}
```

## Client examples

### Python

This uses only the standard library:

```python
import json
import urllib.request

BASE = "http://192.168.1.10:8765"
KEY = ""  # your API key, if you set one


def call(path, method="GET"):
    request = urllib.request.Request(BASE + path, method=method, headers={"X-API-Key": KEY})
    try:
        with urllib.request.urlopen(request, timeout=120) as response:
            return json.load(response)
    except urllib.error.HTTPError as error:
        return json.load(error)  # errors are JSON too


for phone in call("/api/devices")["devices"]:
    if not phone["online"]:
        continue
    result = call(f"/api/devices/{phone['serial']}/cycle?ip=1", "POST")
    if result["ok"]:
        print(phone["title"], result["public_ip_before"], "->", result.get("public_ip"))
    else:
        print(phone["title"], "failed:", result["error"])
```

### JavaScript

```js
const response = await fetch("http://192.168.1.10:8765/api/devices/SERIAL/toggle", {
  method: "POST",
  headers: { "X-API-Key": "YOUR_KEY" },
});
const result = await response.json();
console.log(result.ok, result.airplane);
```

### Cycle every phone each 10 minutes

Add this line with `crontab -e`:

```
*/10 * * * * curl -s -X POST http://localhost:8765/api/all/cycle >/dev/null
```
