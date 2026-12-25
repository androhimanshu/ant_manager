# Tests

## With simulated phones

```bash
tests/run.sh
```

This builds the tests into `build/tests` and runs them, in about a minute and a half once they are built. They need no phone. They use a stand-in for `adb` and settings of their own, so they can't reach your phones or change your loops.

| Suite | Tests |
|---|---|
| `variables` | Comparing values, variables in texts, and storing and checking steps |
| `loops` | Running loops: opening pages, If and Else, failing steps, comparing variables, rerunning, running other loops, switching tabs, sounds, several phones |
| `window` | The LOOPS window: dragging and its animation, duplicating, keys, the shortcuts in ADD STEP, and the marks of a running loop |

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

It compares variables, switches tabs, reruns a loop, runs a loop in a loop, and runs Examples 8 to 10 on the page in `examples/page`. Example 9 plays short sounds. It uses a copy of Ant Manager with settings of its own, and leaves a tab with the test page open.

## Not tested

Airplane mode, the IP history, the HTTP API and the other windows have no tests yet.
