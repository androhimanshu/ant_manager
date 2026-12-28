# Troubleshooting

The log on the right of the dashboard usually gives the exact reason for a problem. In headless mode it is printed in the terminal.

- [Building and starting](#building-and-starting)
- [Phones](#phones)
- [Airplane mode](#airplane-mode)
- [Public IP](#public-ip)
- [Open page](#open-page)
- [Touch control](#touch-control)
- [Loops](#loops)
- [API server](#api-server)
- [Sound](#sound)
- [Known limits](#known-limits)

## Building and starting

**"cmake is missing", or CMake can't find Qt6**

Install the build tools:

```bash
sudo apt install build-essential cmake qt6-base-dev libavcodec-dev
```

If the build still fails after a system upgrade, delete the `build` folder and run `./build.sh` again. The folder contains only generated files.

**"adb not found"**

```bash
sudo apt install adb
```

Then restart the app, because it looks for `adb` only once.

**"could not connect to display"**

You are on a computer without a desktop, or connected over SSH. Use `./run.sh --headless`.

## Phones

First check what ADB sees:

```bash
adb devices -l
```

| Result | Fix |
|---|---|
| Phone not listed | Try another cable (some only charge), another USB port, and check that USB debugging is on |
| `unauthorized` | Unlock the phone and accept the prompt. If there is none, unplug it, choose **Revoke USB debugging authorizations** in Developer options, and plug it in again. |
| `offline` | Unplug the phone and plug it in again. If that fails, restart ADB as shown below. |
| `no permissions` | Your user can't access the USB device. See below. |

Restart ADB. This briefly disconnects every phone:

```bash
adb kill-server
```

The app starts it again on the next scan.

**"no permissions".** On Ubuntu or Debian, install the USB rules, add yourself to the `plugdev` group, then log out and back in:

```bash
sudo apt install android-sdk-platform-tools-common
```

```bash
sudo usermod -aG plugdev $USER
```

**Phones keep disconnecting.** This is usually a cable or power problem. Use a powered USB hub and shorter cables.

## Airplane mode

**"cmd connectivity airplane-mode … failed"**

The phone didn't confirm the change. The message includes the phone's own explanation, if it gave one.

- The phone may be older than Android 10, which isn't supported.
- Some manufacturers restrict what ADB may change. Look in Developer options for a setting such as **USB debugging (Security settings)** and turn it on.
- Run the command yourself to see the full answer:

  ```bash
  adb -s SERIAL shell cmd connectivity airplane-mode enable
  ```

**A phone is stuck in airplane mode**

This can happen if a headless server is stopped during a cycle, or a cable is unplugged.

Press TOGGLE, or run:

```bash
adb -s SERIAL shell cmd connectivity airplane-mode disable
```

A Wi-Fi phone can't be reached this way. Turn airplane mode off on the phone itself.

**A phone stays grey**

The app can't read it. The box says why. See [Phones](#phones).

## Public IP

**`NO INTERNET` on a phone with airplane mode off**

The phone really couldn't reach the internet. Hover over the display for the reason, then check:

- Does it have a SIM with working mobile data, or a Wi-Fi network in range?
- Does it use **another phone's hotspot**? Cycling the phone that provides the hotspot disconnects every phone using it. This happened in testing, and the second phone took about 2 minutes to reconnect.
- After airplane mode, some phones need more than 30 seconds. The app keeps rechecking about every 20 seconds.

To test the phone yourself (not every phone has `curl`):

```bash
adb -s SERIAL shell curl -4 http://api.ipify.org
```

**The IP doesn't change after a cycle**

- On mobile data, the operator may give the same address back. Try a longer wait, such as `delay=10`.
- On Wi-Fi, the address belongs to the router, so cycling a phone doesn't change it.

**Two phones show the same IP**

They share a connection: the same Wi-Fi, one phone's hotspot, or an address the mobile operator shares between customers.

**`IP UNKNOWN`**

The phone is online but the lookup services gave no usable answer. The network may block them, or show a sign-in page.

## Open page

**`Chromium not connected`**: open Chromium on the phone and wait a few seconds. If it stays, it is a build without this feature.

## Touch control

| Message | Fix |
|---|---|
| `no answer from Chromium` | Open Chromium on the phone. If it is open, it is a build without touch commands. |
| `Chromium is not in the foreground` | Bring it to the front and unlock the phone |
| `the previous command is still in progress` | Another program is sending commands to the phone. Try again. |
| `"..." was not found` | Press READ SCREEN to see the names on the page |
| `text has characters that cannot be typed` | Emoji and most non-Latin scripts are not supported |
| `touch commands need an API key` | Set a key in Settings. The TOUCH window works without one. |

## Loops

The messages under [Touch control](#touch-control) apply too.

| Problem | Fix |
|---|---|
| `Chromium did not open` | Unlock the phone. If the phone's box never shows an address, it is a build that doesn't report its page. |
| `the page did not load within ...` | Raise **Give up after**, or let the step try again. |
| `gave up after ...` | The text or address didn't appear in time. Check the spelling on the phone. |
| `the page shows it, but no text after it` | The value isn't to the right of that text. Choose another text in front of it. |
| `what is next to it can only be read on the screen` | Swipe to it in a step before. |
| It stops at a pop-up | Enter the text of its button in **Close pop-ups**. |
| You can't tell why a loop failed | **RUN HISTORY** has the reason and a picture of the screen. |
| `there is no element with the id ...` | The page or the element changed. Pick it again. If that happens often, use **Tap text** or **Tap an area**. |
| `this Chromium build has no element IDs` | Install a newer build of it. |
| A loop stops after some minutes with `Chromium is not in the foreground` | The screen turned off. See [Screen](user-guide.md#screen). |
| It taps the wrong thing | Several things have the same text. Use **PICK FROM SCREEN**, which finds the right **Match**. |
| A new tab is left open every round | The loop types text, and the Chromium build doesn't report tab numbers. Use a build that does. |

## API server

**"API server could not use port 8765"**

Another program is using the port, often a second copy of Ant Manager. Find it, or choose another port in Settings:

```bash
ss -ltnp | grep 8765
```

**It works on this computer but not from others**

1. Use the address shown at the top of the dashboard, not `localhost`.
2. In Settings, check that **Listen on address** is `0.0.0.0`.
3. Allow the port through the firewall. See [Security](user-guide.md#security).
4. Make sure both are on the same network. Guest Wi-Fi often separates devices.

**`401`**: send the key from Settings in the `X-API-Key` header.

**`409`**: the phone is connected but not ready. See [Phones](#phones).

**`500` from `/api/all/...`**: at least one phone failed. Look in `results` for which one.

**Requests with `ip=1` time out**: set your client's timeout to at least 120 seconds.

**`--port` does nothing**: it only works together with `--headless`. For the dashboard, use Settings.

## Sound

Check that **Beep** is on and the computer isn't muted. The app needs `pw-play`, `paplay` or `aplay`. To install one:

```bash
sudo apt install pulseaudio-utils
```

Restart the app afterwards. A headless server started outside your desktop session may have no access to sound.

## Known limits

- Android 10 or later only.
- Airplane mode usually disconnects phones connected over Wi-Fi.
- Only IPv4 public addresses are shown.
- The API uses HTTP, not HTTPS.
- The log and the action counts are lost when the app closes.
- A new public IP after a cycle depends on the mobile operator and can't be guaranteed.
