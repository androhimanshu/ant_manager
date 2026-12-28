# Tests

## With simulated phones

```bash
tests/run.sh
```

This builds the tests into `build/tests` and runs them, in about six minutes once they are built. They need no phone. They use a stand-in for `adb` and settings of their own, so they can't reach your phones or change your loops.

| Suite | Tests |
|---|---|
| `variables` | Comparing values, variables in texts, storing and checking steps, and importing and exporting loops |
| `manager` | Airplane mode, the IP history and the HTTP API |
| `loops` | Running loops: opening pages, If and Else, failing steps, comparing variables, tapping areas and by ID, waiting for an ID, keeping the screen on, reading from the page, pop-ups, waiting for a person at a CAPTCHA, the battery, the run history, rerunning, running other loops, switching and closing tabs, sounds, several phones |
| `schedule` | Starting loops at set times, and the SCHEDULE window |
| `notifier` | Phone notifications, sent to a server of the test instead of ntfy.sh |
| `window` | The LOOPS window: undoing, picking from the screen, dragging and its animation, duplicating, keys, choosing steps in ADD STEP, and the marks of a running loop. Also the live screen in the TOUCH window, and the SCREENS window |

To run one suite, or one test of it:

```bash
tests/run.sh window
build/tests/tests/ant-tests window drag
```

The tests are built with checks for memory errors, which end them at once.

`fake/` is the simulated phone: `bin/adb` takes the place of adb, `phone.py` answers as Chromium does, and `pages.py` reports the open page. If the app sends something new to Chromium, teach it to `phone.py`.

## On a real phone

```bash
tests/on-phone.py
```

This takes a few minutes. The phone must be connected and unlocked, with the custom Chromium installed. Build Ant Manager first, and stop your own loops on the phone.

It compares variables, switches and closes tabs, reruns a loop, runs a loop in a loop, reads from the page, closes a pop-up, scrolls while the keyboard is open, and runs Examples 8 to 10 on the page in `examples/page`. Example 9 plays short sounds. It uses a copy of Ant Manager with settings of its own, and closes the tabs that it opened.

## Not tested

CAPTCHAs of real websites: the simulated phone only shows a box with the same name. Most of the dashboard and the settings window, notifications through the real ntfy.sh, and the file dialogs of IMPORT and EXPORT. Airplane mode and the HTTP API are only tested with simulated phones.
