# How it works

This guide is for anyone who wants to understand or change the code.

- [Overview](#overview)
- [ADB commands](#adb-commands)
- [What happens during a cycle](#what-happens-during-a-cycle)
- [Scanning for phones](#scanning-for-phones)
- [Public IP lookup](#public-ip-lookup)
- [Open page](#open-page)
- [Touch commands](#touch-commands)
- [Threads](#threads)
- [HTTP server](#http-server)
- [Dashboard](#dashboard)
- [Source files](#source-files)
- [Making changes](#making-changes)
- [Testing without phones](#testing-without-phones)

## Overview

```
 Dashboard (MainWindow) ──┐
                          ├──► DeviceManager ──► Adb ──► adb ──► phones
 HTTP client ─► ApiServer ┘         │
                                    └──► signals: phone list, log, results
```

`DeviceManager` holds everything known about the phones. The dashboard and the API both call it, so they behave the same way and always agree. `Adb` is the only part that runs `adb`.

## ADB commands

| Purpose | Command |
|---|---|
| Find phones | `adb devices -l` |
| Read airplane mode | `settings get global airplane_mode_on` (`1` is on, `0` is off) |
| Turn it on | `cmd connectivity airplane-mode enable` |
| Turn it off | `cmd connectivity airplane-mode disable` |
| Name and version | `getprop` for `ro.product.manufacturer`, `ro.product.model`, `ro.build.version.release` and `ro.build.version.sdk` |
| Battery | `dumpsys battery` |
| Open page | `adb forward tcp:0 localabstract:org.chromium.chrome_page` |
| Picture of the screen | `exec-out screencap -p` |
| Live screen | `exec-out screenrecord --output-format=h264 -`, or `screencap` if that doesn't work |
| How the phone is held, during the live screen | `dumpsys window displays`, every second |
| Touching outside Chromium, in the TOUCH window | `input tap`, `input swipe`, `input keyevent` |
| Touch commands | `am broadcast -a org.chromium.chrome.browser.TAP` and `LIST`, `FIND`, `AT`, `SWIPE`, `TYPE` |

`cmd connectivity airplane-mode` needs Android 10 or later. There is deliberately no fallback that uses root or older methods.

The command can report success without changing anything, so its output isn't trusted. After each change the app reads the setting back every 0.3 seconds for up to 3 seconds. The action succeeds only if the phone reports the new state.

## What happens during a cycle

1. The request arrives from the dashboard or the API.
2. If the phone is unknown, the API scans once more, then returns `404` if it still isn't there. If it isn't ready, the API returns `409`.
3. The action waits for that phone's lock, so two actions never overlap on one phone.
4. The phone is marked busy. Its wire turns into arrows moving towards the phone.
5. Airplane mode turns on and is confirmed. The phone turns red.
6. The app waits for `delay` seconds.
7. Airplane mode turns off and is confirmed. The phone turns green.
8. The lock is released, the result is logged and the sound plays.
9. The app looks for the new public IP for about 30 seconds. With `ip=1` the API waits for this before replying.

If step 7 fails, the phone may still be in airplane mode. The action is reported as failed, with the real state in `airplane`.

## Scanning for phones

A timer starts a scan every `poll_interval` seconds. If the previous scan is still running, the new one is skipped.

A scan lists phones, adds new ones, removes missing ones, and reads the details of every ready phone in parallel. All details come from one shell command per phone, split by a marker, `__ANT_SEP__`. Busy phones are skipped so a scan can't overwrite the state of an action in progress. That is why `runAction` marks the phone as in airplane mode itself during a cycle.

## Public IP lookup

The lookup runs on the phone, so the answer is the phone's own address. It tries these services in order over plain HTTP and IPv4, and stops at the first valid address:

1. `api.ipify.org`
2. `ipv4.icanhazip.com`
3. `checkip.amazonaws.com`

It uses `curl` if the phone has it, otherwise `toybox nc`. `nc` quits as soon as its input ends, so the script holds the input open for 4 seconds. This makes lookups slower on phones without `curl`.

| Rule | Value |
|---|---|
| Recheck a known address | After 60 seconds |
| Retry after a failure | After 20 seconds |
| Keep trying after airplane mode turns off | About 30 seconds, with a 2-second pause between attempts |
| Longest single attempt | 45 seconds |

Only one lookup runs per phone at a time. A second caller waits and shares the result if it was successful. A lookup that fails because airplane mode came on is not logged as a fault.

## Open page

`PageReporter` in the custom Chromium build listens on a local socket that only adb can reach. It sends one line of JSON when a client connects, and one after each change of address, title or tab. An empty line every 10 seconds shows that the connection works.

`PageWatcher` keeps one connection to each online phone, through a port that `adb forward` opens on this computer. If the connection ends, it tries again every 2 seconds. It runs on the main thread, but never waits for anything. The result goes to `DeviceManager::setPage`, which tells the dashboard and the API.

The port only accepts connections from this computer, but any program on it can use it. Closing the window removes it. If the app ends in another way, the port stays until the phone is unplugged, and is reused next time.

## Touch commands

Chromium does the work. The custom build receives broadcasts, which only adb may send, and returns its answer as the broadcast's result. Its own guide is `docs/element_finder.md` in the Chromium source.

`Touch::shellCommand` checks the parameters and builds the command. Text is always quoted for the phone's shell, because otherwise text in an API request could run any command on the phone. `Touch::parseReply` and `Touch::parseElements` read the answer.

The broadcasts use Android's foreground queue (`-f 0x10000000`), because other apps can block the usual one for minutes. Android then expects an answer within 10 seconds. If a command takes longer, such as scrolling down a long page, Chromium answers `working` and a number, and `Touch::run` asks for the rest with `WAIT`.

`DeviceManager::touch` holds the phone's lock, so airplane mode can't change in the middle of a tap. Chromium answers when a tap, swipe or typing starts and refuses commands until it ends, so the lock is kept for the time given in the answer.

Closing the app waits for a running command, which can take up to 65 seconds if Chromium is still searching for something to tap.

## Loops

`Loop` is a list of steps with its JSON form and checks. `LoopStore` keeps loops as files. `LoopRunner` runs each on its own thread and uses the same `DeviceManager` methods as the rest of the app. The phone's lock is held for one step at a time, so other commands can run between steps.

**If / else:** steps are a flat list, in which `if`, `else` and `end_if` mark the blocks. `Loop::blocks` matches them, finds mistakes and tells the runner where to continue.

**Opening an address** first loads `about:blank`. Otherwise the next step could find what it looks for on the old page, such as the result of the previous round. The page counts as loaded when `PageWatcher` reports a title for it.

**Reading from the page:** `LoopRunner::readPage` finds the label with `FIND`. If no text follows it there, it asks with `AT` what is at a few points to its right.

**Keeping the screen on:** Chromium's own taps don't count as use of the phone. While a loop runs, `LoopRunner::keepAwake` therefore asks Chromium every 30 seconds to keep the screen on for the next 120 seconds.

**Undo:** the loops window keeps copies of the whole loop. Every change ends in `LoopsDialog::setDirty`, which stores the one before.

**Reusing one tab:** Chromium reuses the tab it opened for the same application id, but forgets the id once text is typed in the tab. The runner therefore remembers the tab's number from `PageWatcher` and names it when opening the next page. Chromium also checks the address, so it never overwrites another tab.

## Threads

| Where | Runs | Limit |
|---|---|---|
| Main thread | Window, HTTP sockets, timers | 1 |
| `DeviceManager::m_pool` | Dashboard actions and scans | 64 |
| `DeviceManager::m_ipPool` | Automatic public IP lookups | 64 |
| `LoopRunner::m_pool` | Running loops | 256 |
| `ApiServer::m_pool` | API actions and lookups | 64 |
| Temporary `std::thread`s | One per phone during a scan or a group action | One per phone |

The threads spend nearly all their time waiting for `adb`, so a large number is cheap.

**IP lookups have their own pool for a reason.** They can wait 30 seconds or more. When they shared a pool with scans and actions, cycling 100 phones stopped the dashboard updating for 24 seconds.

Rules to follow:

- **Never call a blocking method on the main thread.** `refresh`, `perform`, `performMany`, `checkPublicIp` and everything in `Adb` that runs a command block. Use the `Async` versions.
- `m_lock` protects the phone list. Hold it briefly, and never while running `adb`.
- Each phone has its own lock, held for a whole action.
- `DeviceManager` sends signals from worker threads. Qt delivers them on the main thread when the receiver lives there.
- `Device` is copied, never shared.
- The window merges changes that arrive within 40 ms into one redraw, so a burst from hundreds of phones can't freeze it.

**Closing the app** sets `m_stopping`. Cycles in progress skip the rest of their wait and turn airplane mode off, and IP retries stop. The process ends once those commands finish, usually within a few seconds. Queued actions that haven't started are dropped. This applies to closing the window. Ctrl+C in headless mode ends the program at once.

## HTTP server

`ApiServer` is a small HTTP/1.1 server built on `QTcpServer`. It reads one request, replies and closes the connection. Only `/api/urls/stream` keeps it open. There is no TLS, keep-alive or chunked request support.

Quick requests are answered on the main thread. Actions and lookups run on the pool, and the reply is sent back on the main thread. If the client disconnects early, the action still finishes.

## Dashboard

`MainWindow` receives the full phone list whenever something changes and passes it to `NetworkView`, which adds, updates or removes `PhoneModule` boxes. `NetworkView` draws the laptop and wires itself.

While a phone is busy, `arrowsAlong` replaces its wire with arrows pointing at the phone: `<<<<<` on the left side, `>>>>>` on the right. They use the same red or green as the wire. A timer moves them every 50 ms (125 ms when more than 30 phones are busy) and stops when no phone is active. `PhoneModule::showsActivity` keeps them visible for at least 1 second, because a toggle can finish too quickly to notice. This affects only the drawing, so the buttons work again as soon as the command ends.

Colours, fonts and the style sheet are in `Theme`. Red means airplane mode on, green means off, grey means unknown, and amber means something needs attention. Symbols and text repeat the state, so colour is never the only cue. The font is B612, included under the Open Font License.

## Source files

| File | Contents |
|---|---|
| `src/main.cpp` | Start-up, command-line options, headless mode |
| `src/Adb.*` | Every `adb` command |
| `src/Device.*` | Data for one phone, and its JSON form |
| `src/DeviceManager.*` | Phone list, actions, scans, IP checks |
| `src/Touch.*` | Touch commands: builds them, and reads Chromium's answers |
| `src/PageWatcher.*` | Follows the page open in Chromium on each phone |
| `src/Variables.*` | Variables of loops: names, use in texts, comparing |
| `src/Loop.*` | Loops, their steps and their files |
| `src/LoopRunner.*` | Runs loops |
| `src/ApiServer.*` | HTTP server and routes |
| `src/Notifier.*` | Messages to people's own phones, sent to an ntfy server |
| `src/Schedule.*` | When loops start by themselves, and the file with it |
| `src/Scheduler.*` | Looks at the clock every 2 seconds and starts what is due. Holds `schedule.json.lock`, so that only one Ant Manager does |
| `src/IpHistory.*` | The public addresses that loops stored |
| `src/RunHistory.*` | How past loops went, with pictures of failures |
| `src/Config.*` | Settings file |
| `src/Sound.*` | The built-in sounds, which sound each event has, and playing them |
| `src/ui/MainWindow.*` | Window, header, log |
| `src/ui/NetworkView.*` | Network map: layout, laptop, wires |
| `src/ui/PhoneModule.*` | One phone's box |
| `src/ui/Widgets.*` | Phone icon, IP display, panel background |
| `src/ui/LiveScreen.*` | The live screen of one phone: plays the video, or asks for pictures, and decides how to touch |
| `src/ui/TouchDialog.*` | Touch control window, with the live screen |
| `src/ui/ScreensDialog.*` | SCREENS window: the live screens of several phones |
| `src/ScreenVideo.*` | The live screen as a video. Decodes it with FFmpeg's libavcodec on a thread of its own |
| `src/ui/LoopsDialog.*` | Loops window |
| `src/ui/RunLoopDialog.*` | Chooses a loop and the phones to run it on |
| `src/ui/SoundPicker.*` | Chooses a built-in sound or a file, in the settings and in a loop |
| `src/ui/NotifyDialog.*` | Window to set up phone notifications |
| `src/ui/ScheduleDialog.*` | SCHEDULE window |
| `src/ui/IpHistoryDialog.*` | IP history window |
| `src/ui/RunHistoryDialog.*` | Run history window |
| `src/ui/ScreenPicker.*` | The phone's screen, to choose something by clicking |
| `src/ui/StepDelegate.*` | Draws a step in the loops window, and how it went |
| `src/ui/SettingsDialog.*` | Settings window |
| `src/ui/Theme.*` | Colours, fonts, style sheet |
| `resources/` | Fonts and their licence, small images |
| `examples/` | Test page for loops, and loops that use it |
| `legacy-python/` | The earlier Python version, not used |

## Making changes

New source files must be added to `CMakeLists.txt`.

**Add a setting:** add the field in `Config.h`, read and write it in `Config.cpp`, and add a control in `SettingsDialog`.

**Add an action:** add its name to `kActions`, handle it in `runAction`, and add its busy text in `perform`. The API accepts it automatically. Add a button in `PhoneModule` or `MainWindow` if needed, and update `endpoints()` in `ApiServer.cpp`.

**Add a phone detail:** add a command to `deviceInfo` in `Adb.cpp` and update the field count there. Then add it to `Adb::Info`, `Device`, `Device::toJson` and the copy step in `refresh`.

**Change the IP services:** edit the list in `publicIp` in `Adb.cpp`. A service must return only an IPv4 address, over plain HTTP.

## Testing without phones

The app runs whichever `adb` comes first in `PATH`, so a small script can stand in for real phones. Save this as `/tmp/fakeadb/adb` and make it executable:

```bash
#!/usr/bin/env bash
# Pretends to be three phones: FAKE1, FAKE2 and FAKE3.
if [ "$1" = devices ]; then
  echo "List of devices attached"
  for i in 1 2 3; do echo "FAKE$i device usb:1-$i model:Phone_$i"; done
  exit
fi
[ "$1" = -s ] && { serial=$2; shift 2; }
state=/tmp/fakeadb/$serial
[ -f "$state" ] || echo 0 > "$state"
s=__ANT_SEP__
case "$2" in
  *"airplane-mode enable"*)  echo 1 > "$state" ;;
  *"airplane-mode disable"*) echo 0 > "$state" ;;
  "settings get global airplane_mode_on") cat "$state" ;;
  *getprop*) printf '%s\n' Fake $s "Phone $serial" $s 14 $s 34 $s "$(cat "$state")" $s "  level: 80" $s "USB powered: true" ;;
  *ipify*) sleep 1; echo "IP:203.0.113.$((RANDOM % 250 + 1))" ;;
esac
```

Then start the app with it. This uses port 8899, so it can run next to the normal app:

```bash
PATH=/tmp/fakeadb:$PATH ./run.sh --headless --host 127.0.0.1 --port 8899
```

Leave out the options to see the fake phones on the dashboard.
