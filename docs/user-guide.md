# User guide

- [Requirements](#requirements)
- [Install](#install)
- [Prepare a phone](#prepare-a-phone)
- [Start the app](#start-the-app)
- [The dashboard](#the-dashboard)
- [Actions](#actions)
- [Public IP](#public-ip)
- [Open page](#open-page)
- [Touch control](#touch-control)
- [Several live screens](#several-live-screens)
- [Loops](#loops)
- [Sounds](#sounds)
- [Phone notifications](#phone-notifications)
- [Settings](#settings)
- [Run without a window](#run-without-a-window)
- [Wi-Fi phones](#wi-fi-phones)
- [Managing many phones](#managing-many-phones)
- [Security](#security)
- [Update or remove](#update-or-remove)

## Requirements

| | Needed |
|---|---|
| Computer | Linux with a C++17 compiler, CMake 3.21 or later, Qt 6.2 or later, and `adb` |
| Phones | Android 10 or later, with USB debugging on. Root is not needed. |
| Video (optional) | `libavcodec-dev`, before you build. Without it, the [live screen](#live-screen) shows only a few pictures a second. |
| Sound (optional) | One of `pw-play`, `paplay` or `aplay`. Most desktops already have one. |

## Install

On Ubuntu or Debian:

```bash
sudo apt install build-essential cmake qt6-base-dev libavcodec-dev adb
```

The app builds itself the first time you run it. To build without starting it:

```bash
./build.sh
```

The program is created at `build/ant-manager`.

To add Ant Manager to your applications menu:

```bash
./install-desktop.sh
```

The menu entry points to this folder. If you move the folder, run the script again.

## Prepare a phone

1. Open **Settings → About phone** and tap **Build number** seven times. This turns on Developer options.
2. Open **Developer options** and turn on **USB debugging**. The menu's location varies by brand.
3. Connect the phone with a USB cable that carries data. Some cables only charge.
4. Unlock the phone and accept **Allow USB debugging?** Tick **Always allow from this computer** so it doesn't ask again.
5. Check that the computer sees it:

   ```bash
   adb devices
   ```

   The phone should be listed with the word `device`. If it says `unauthorized`, repeat step 4.

The app finds new phones by itself within a few seconds.

## Start the app

```bash
./run.sh
```

`run.sh` rebuilds the app first if any source file has changed. The API server starts with the window unless you turn that off in Settings. Closing the window also stops the server.

## The dashboard

### Header

The header shows how many phones are online and in airplane mode, the server address, and the number of API requests since launch.

| Button | What it does |
|---|---|
| COPY URL | Copies the server address |
| STOP SERVER / START SERVER | Turns the API server off or on. The dashboard keeps working either way. |
| API HELP | Shows ready-to-use `curl` commands with your address, key and a real serial |
| RUN HISTORY | Shows [how loops went](#run-history) |
| SCHEDULE | Starts [loops at set times](#schedule) |
| LOOPS | Opens [loops](#loops) |
| SETTINGS | Opens [Settings](#settings) |

### All phones bar

**ON**, **OFF**, **TOGGLE** and **CYCLE** act on every online phone at the same time, without asking for confirmation. TOGGLE flips each phone separately, so phones in different states stay different.

**RUN LOOP** starts a [loop](#loops) on several phones at once, and **STOP LOOPS** stops all running ones. **SCREENS** shows the [live screens of several phones](#several-live-screens).

This bar also has a box for adding a [Wi-Fi phone](#wi-fi-phones), a **RESCAN** button that looks for phones immediately, and the **Beep** switch.

### Network map

Your computer is in the centre and phones are wired to it on both sides. A new phone joins the side with fewer phones. When there are too many to fit, the map adds columns if the window is wide enough, then scrolls. The laptop stays in view.

| Phone and wire | Meaning |
|---|---|
| Red, airplane symbol, "ON" | Airplane mode is on |
| Green, signal bars, "OFF" | Airplane mode is off |
| Grey, "?", dashed wire | The phone can't be read. The box says what to do. |
| Moving arrows, `<<<<<` or `>>>>>` | A command is running on this phone. The arrows point from the computer to the phone, and stay for at least 1 second so you can see quick commands. If more than 12 phones scrolled out of view are busy, their wires stay plain. |
| Yellow wire with pulsing clock | A loop is running on this phone but is waiting (between steps or during a **Wait** step). The clock hand sweeps around to show time passing, and the wire glows amber. No arrows are shown while waiting. |

Green only means that airplane mode is off. A green phone can still have no internet, and its IP display will say so.

### Phone box

Each box shows the phone's name, the [page open in Chromium](#open-page), serial number, connection type, Android version, public IP and last result. The battery level is on the phone icon, and "+" means it is charging. While a loop runs, a cyan **Round X** or **Round X/Y** badge appears below the page address, showing the current round (and total rounds, if set).

| Click | Result |
|---|---|
| Phone icon or TOGGLE | Switches airplane mode |
| CYCLE | Turns airplane mode on, waits, then turns it off |
| Public IP | Checks the address again |
| TOUCH | Opens [touch control](#touch-control) for this phone |
| LOOP | Lists your [loops](#loops). Click one to run it on this phone. While a loop runs, this is **STOP**. |

Hover over an amber message or the IP display for more detail.

### Toast notifications

After certain actions (server start/stop, settings saved, Wi-Fi phone added, loop started), a toast notification slides in near the top of the window, shows briefly, then fades out. Toasts are green for success and amber for warnings or errors. They don't interrupt your workflow and disappear on their own.

### Log

The log lists phones coming and going, actions, IP changes and API requests. It is not saved to a file. **CLEAR** empties it.

## Actions

| Action | What it does |
|---|---|
| Toggle | Reads the current state and switches to the opposite |
| Enable (ON) | Turns airplane mode on |
| Disable (OFF) | Turns airplane mode off |
| Cycle | On, wait, off. The wait is 3 seconds unless you change it. |

Each action counts as successful only after the phone itself confirms the new state. If it doesn't confirm within about 3 seconds, the action is reported as failed.

## Public IP

The public IP is the address websites see for that phone. The phone looks it up itself, so it reflects the phone's own connection, not the computer's.

It is checked when a phone is found, after airplane mode turns off (retrying for about 30 seconds while the network returns), and then about once a minute. If a check fails, the app tries again after about 20 seconds. Each check uses a small amount of the phone's data.

| Display | Meaning |
|---|---|
| An address in green | The current public IP |
| `CHECKING` | A routine check is running |
| `CONNECTING` | Waiting for the network after airplane mode |
| `NO SIGNAL` | Airplane mode is on |
| `NO INTERNET` | The phone has no working connection |
| `IP UNKNOWN` | The lookup services gave no usable answer |
| `----` | Not checked yet, or the phone is not available |

**Getting a new IP:** cycle a phone that uses mobile data. The mobile operator chooses the address, so a new one is likely but not guaranteed. If you often get the same one, try a longer cycle wait. A phone on Wi-Fi shares the router's address, which cycling the phone does not change.

### IP history

The app doesn't save public IPs by itself. The **Store IP** step of a [loop](#loops) looks up the phone's current address and saves it with the time and the phone. If it is the last one stored for that phone, nothing is added. Only IPv4 addresses are looked up. The step fails if the address can't be found, for example in airplane mode.

Each entry is deleted 36 hours after it was stored, whatever happens to the others. Entries that run out while the app is closed are deleted when it starts.

**IP HISTORY** at the top of the dashboard lists them, newest first, with the time each has left. Choose a phone to see only its addresses. **DELETE HISTORY** deletes those of all phones.

The history is in `~/.local/share/ant_manager/ip-history.csv`, which **OPEN FILE** opens in your spreadsheet app. Only your user account can read it. It isn't available through the API.

## Open page

The line under a phone's name is the address of the page open in Chromium. It changes as soon as the page or tab does. Hover over it for the title and the full address. It needs the custom Chromium build.

| Display | Meaning |
|---|---|
| An address in blue | Chromium is in front and shows this page |
| An address in grey | Chromium is open in the background |
| `No page open` | Chromium shows no page, for example in the tab switcher |
| `Chromium not connected` | Chromium is closed, or is a build without this feature |

After Chromium starts, it can take about 2 seconds for the address to appear. Pages in incognito tabs are shown too. Addresses are not written to the log or to a file.

## Touch control

**TOUCH** opens a window with the phone's screen on the left, and what can be tapped in Chromium on the right.

### Live screen

The mouse works as a finger on the picture:

| Mouse | On the phone |
|---|---|
| Click | Taps there |
| Drag | Swipes. In Chromium, swipes go only up and down, and Chromium decides how far. |
| Wheel | Moves the page |
| BACK, HOME, WAKE | Presses the key. WAKE turns the screen on, but doesn't unlock the phone. |

While the custom Chromium build is in front, Chromium does the tapping and swiping, as in loops. Everywhere else, such as on the home screen, Android's own `input` command does it. To type, use **TYPE** on the right, not the phone's keyboard in the picture. It only works in Chromium.

- **Untick Touch with the mouse to only watch.** Clicks, the wheel and the three buttons then do nothing. Ant Manager remembers this for all phones.
- **It is a video with up to about 60 pictures a second,** without sound. The number is shown below it. It is low while little moves, as the phone only sends what changes.
- **If the phone can't send video,** you see single pictures instead, about 2 a second. That is so while its screen is off, for example. Video is tried again after a while. If it never appears, install `libavcodec-dev` and run `./build.sh`.
- The video restarts every 3 minutes and when you turn the phone, which takes about half a second.
- The colours are those of the phone's display, so they are warmer while its Night Light is on.
- Untick **Live** to stop it, as it uses the phone's battery and processor. It also stops while the window is minimized. Nothing is saved.
- **Mark elements** frames what is in the list, as it was when the list was last read.
- Some apps, such as those of banks, don't allow pictures. The screen is black then.
- A click while a command is running waits for it. Only the last one is kept.
- You can watch a loop with it. Clicks then get in its way.

### List of elements

This works only with the custom Chromium build that has touch commands, and Chromium must be open on the phone's screen.

| Control | What it does |
|---|---|
| READ SCREEN | Lists the links, buttons and text boxes. Tick **Include what is off screen** for the rest of the page. |
| TAP SELECTED, or a double-click | Taps the selected row, scrolling to it first if needed |
| SWIPE UP, SWIPE DOWN | Moves further down or up the page |
| TAP TEXT | Finds a button or link by its text, scrolls to it and taps it |
| TYPE | Types into the text box that has the focus. Tap the text box first. |

The list is read again about a second after each tap, swipe or typed text. If the page takes longer to load, press READ SCREEN.

A row without a name, or with the same name as another row, is tapped at the position in the list. It must be on screen.

The log shows what was tapped, but never the text you typed. Airplane mode and touch commands for the same phone wait for each other.

## Several live screens

**SCREENS**, in the bar for all phones, shows the live screens of several phones next to each other, for example to watch loops run. Above each screen are the phone's name and what its loop is doing.

| Control | What it does |
|---|---|
| Live | Turns all the screens on or off |
| Touch with the mouse | Clicks, drags and the wheel then work on each picture, as in the [live screen](#live-screen), and each phone gets **BACK**, **HOME** and **WAKE**. It is off at first, so that a stray click doesn't disturb a loop. |
| Phones at once | How many phones to show at a time, 1 to 12 |
| The list of phones | Tick those to show. **ALL** and **NONE** tick or untick every phone that is online. |
| PREVIOUS, NEXT | The other phones, if you ticked more than are shown at once |
| TOUCH | Opens [touch control](#touch-control) for that phone |

- Ant Manager remembers your choices. A phone that it hasn't seen before is ticked.
- Phones that go offline disappear, and come back once they are online again.
- **The more phones, the smaller the videos,** so that the computer keeps up: up to 60 pictures a second for one or two phones, 30 for three to six, and 20 for more. If it is still slow, show fewer at once.
- The checkboxes here don't change those in the TOUCH window.
- If a screen stays frozen although the phone is in use, untick **Live** and tick it again. Some phones can stop sending video when two recordings of them start at the same moment.

## Loops

A loop is a list of steps that runs on a phone from top to bottom, a set number of times or until you stop it. Like touch control, it needs the custom Chromium build. **LOOPS** opens the window.

1. Press **NEW** and give the loop a name.
2. Press **ADD STEP**, or the Insert key in the list, for each instruction. The steps are in groups; to find one, type a word such as `tab`, then click it or press Enter. New steps go below the selected one. An amber step still needs something filled in.
3. Select a step to change it. **TEST THIS STEP** runs only that step.
4. Set the number of rounds, or tick **Until I stop it**.
5. Choose the phone and press **START**. This also saves the loop.

| Step | What it does |
|---|---|
| Open an address | Empties the loop's tab, opens the address and waits until the page has a title |
| Open a random address | The same with one address from a list, chosen at random each time. Separate the addresses with commas or spaces. |
| Tap text | Finds something by its text, scrolls to it and taps it. **Match** chooses between several with the same text. |
| Tap an element by ID | Finds one certain element, scrolls to it and taps a random point in it. See below. |
| Tap an area | Taps a random point in an element or a frame. See below. |
| Tap coordinates | Taps a point on the screen. It moves with scrolling, the keyboard and the screen size, so prefer text. |
| Swipe | Up moves further down the page |
| Type | Types into the text box that has the focus. Tap the text box first. |
| Press a key | Back or Enter, only while Chromium is in front |
| Wait | Waits a fixed time |
| Wait for a page | Waits until the address contains a text |
| Wait for text | Waits until a text is on the page, on or off screen |
| Run a command | Runs a command on this computer. See [below](#commands). |
| Play a sound | Plays a [sound](#sounds) on this computer, one or more times, and waits until it ends or a [more important sound](#sounds) replaces it. It plays even when **Beep** is off. |
| Switch to a tab | Shows another open tab, found by a part of its address or title, or by its number in the tab overview. **PICK FROM OPEN TABS** lists those of the phone that you choose there. |
| Close a tab | Closes an open tab, found like the one to switch to. See below. |
| Close the open tab | Closes the tab that the phone shows at that moment. It is **Close a tab** with **Find by** set to **The open tab**. |
| Give the open tab an ID | Gives the tab that the phone shows an ID of your own, for example after a tap opened it. See **Tab ID** below. |
| Set a variable | Keeps a value for other steps. See [Variables](#variables). |
| Store IP | Adds the phone's public IP to the [IP history](#ip-history) |
| Wait for the battery | Waits until the phone's battery has reached a level, for up to 6 hours |
| Wait for a person at a CAPTCHA | If a CAPTCHA is on the screen, waits until you have completed it on the phone, for 5 minutes by default. Else it goes on at once. |
| Stop the loop | Ends the run here, also that of a loop that runs this one. Use it in an If. |
| Rerun the loop | Starts the loop again from the first step. See below. |
| Run another loop | Runs another saved loop and waits until it has finished. See below. |
| If / else | Runs different steps depending on the page. See below. |

**To rearrange steps,** drag them, or use **UP** and **DOWN** (Alt+Up, Alt+Down). While you drag, the other steps slide apart to show where it will land; Esc puts it back. Dragging an **If** takes along everything in it. Its **Else** and **End if** move alone, so that you can change which steps belong to it.

To avoid moving steps by accident, untick **Drag steps** below the list. Dragging then does nothing, while **UP** and **DOWN** still work. Ant Manager remembers the choice.

**To move several steps at once,** select them first, then drag any one of them:

- **Ctrl+click** adds a step to the selection or takes it out. **Shift+click** selects everything up to that step, and Ctrl+A all steps.
- Steps that are apart gather under the mouse, and land one below the other in the same order.
- **UP**, **DOWN**, **DUPLICATE** and **REMOVE** also work on all selected steps. One **UNDO** takes it back.
- A click on one of them, without dragging, selects only that step. The fields on the right are always for one step; the line above them says which.

**To name a step,** select it and fill in **Name** at the top right, or press F2. The steps, the dashboard, the log and the run history then show that name. The field shows the default name in grey, such as `Tap "Send"`; empty it to use that one again. In the list of steps, point at a named step to see what it does.

**UNDO** and **REDO** (Ctrl+Z, Ctrl+Shift+Z) go back and forth through all changes of the loop since you opened it, also after saving. Typing in one field counts as one change.

**DUPLICATE** (Ctrl+D) adds a copy of the selected steps below them. For an If, it copies the whole If with the steps in it.

**Rerun the loop** skips the rest of the steps and starts again at round 1, after the pause between rounds. Variables keep their values. **At most** limits how often this step does so in one run; after that, the loop goes on with the next step. Put it in an If to rerun only when something went wrong.

**Run another loop** runs a saved loop on the same phone, for all of its own rounds. The next step starts only when it has finished.

- If the other loop fails, this step fails, and **If it fails** decides what happens next. **STOP** stops both.
- The two share their variables, so one can use what the other sets. `{loop}` and `{round}` are those of the loop whose step is running.
- The other loop can run further loops, but not one that is already running it. It needs a number of rounds, as **Until I stop it** would never finish.
- A run uses the loops as they were saved when it started.
- When you rename a loop, the loops that run it are updated.

**PICK FROM SCREEN** shows a picture of the phone's screen. With several phones connected, choose which one in **Phone** at the top. That phone is then also the one for **TEST THIS STEP** and **START**. Click what the step should use; the list next to it also has what is off screen. For a tap, what can be tapped has a frame, and the right **Match** is filled in. Something without a text, such as an icon, becomes **Tap an element by ID**. For the steps that need a text, you can click any text on the page. **READ AGAIN** takes a new picture after you changed something on the phone. **ADD STEP → Tap something on the screen…** adds a tap this way.

**Tap an element by ID** is for things without a text, and for one of many with the same text, such as one of ten "Add to cart" buttons. Chromium gives each element an ID like `1f0c9a3e`, which **PICK FROM SCREEN** fills in, also for elements that are off screen.

- The ID stays the same when the page loads again, moves or gets a new layout. It is made from what the element is: its text, its address, and, if others are the same, the text next to it.
- When that changes, so does the ID. The step then fails instead of tapping something else, and you have to pick the element again.
- An ID ending in a number, such as `1f0c9a3e-2`, means "the second of those that look the same". It can become another element when there are more or fewer of them.
- For something with a text of its own, **Tap text** is simpler, and easier to read in the list of steps.

It needs a Chromium build with element IDs. With an older one, **PICK FROM SCREEN** says so.

**Tap an area** taps a different, random point each time. With **PICK FROM SCREEN**, click any element, with or without a text, or drag a frame around anything else. The points keep away from the edges and corners.

- **An element:** the step looks for the same kind of element at that place, follows it if it moved a little, and avoids parts that something covers. If it isn't there any more, the step fails instead of tapping something else.
- **A frame:** the step taps in it, whatever is there.

The step doesn't scroll. For things with a text, **Tap text** is better: it finds them anywhere on the page, and taps a random point in them too.

**Close pop-ups** has the buttons of pop-ups that can get in the way, such as `No thanks; Close offer`. Before each step that taps, types, swipes or looks for a text, the loop taps those that are on the screen. If a step fails and a pop-up turns out to be there, it closes it and tries the step again. The text must be the whole text of the button, so `Close` doesn't tap `Close account`; capitals don't matter. Loops that this one runs do the same. Each text takes a moment to look for, so list only what you need.

To switch by position, set **Find by** to **Its number**: 1 is the first tab in the tab overview, 2 the second, and so on. If there are fewer tabs, the step fails.

**Switch to a tab** finds only tabs that are open: the incognito ones if you are in incognito, else the others. Prefer the address, as numbers change when tabs are opened or closed. A tab that wasn't used for a while loads again, so add a **Wait for** step. The next **Open an address** goes back to the loop's own tab first. This step needs a Chromium build with the `TAB` command.

**Tab ID** in **Open an address** and **Open a random address** gives the tab a name of your own, such as `news`. Leave it empty if you don't need it.

```text
1.  Open https://example.com in the tab "news"
2.  Open https://example.org in the tab "mail"
3.  Switch to the tab with ID "news"
4.  Close the tab with ID "mail"
```

- An address with a tab ID opens in a tab of its own. Without one, each address replaces the one before in the loop's tab.
- To switch to the tab or close it, set **Find by** to **The ID you gave it**. It is still the same tab when its page, title or place changes.
- **Give the open tab an ID** does the same for a tab that is already open, such as one that a tap opened. Wait for its page first, with **Wait for a page**, or the tab before could get the ID. Giving an ID again moves it to the new tab.
- It doesn't protect the loop's own tab: the next **Open an address** without a tab ID still uses that. Fill in **Tab ID** in the step that opens it instead.
- **If a tab is open**, with **Find by** set to **The ID you gave it**, checks for the tab first, for example to open it only when it isn't there.
- Opening another address with the same ID uses the same tab again, if it is still open.
- Capitals don't matter, and variables work: with `page {round}`, every round has its own tab. Close those, or they add up.
- Each phone has its own IDs. All loops share them, and Ant Manager forgets them when it closes. The tabs then stay open. It also can't know if you clear Chromium's data: restart it then.

**Close a tab** closes one tab, without asking. It finds the tab in the same way.

- **The open tab** closes the one that is shown, whatever its address. That can be the loop's own tab, or one that a tap opened.
- If several tabs match, it closes only the one that **Match** says, normally the first. If none does, the step fails; choose **skip** if the tab isn't always there.
- If it was the open tab, Chromium shows another one.
- The loop can close its own tab too. The next **Open an address** then uses a new one.
- There is no undo button, but normal tabs are still under *Recent tabs* in Chromium's menu.

It needs a Chromium build with the `CLOSE_TAB` command. With an older one, the step says `no answer from Chromium`.

After a tap that loads something, add a **Wait for** step. The next step then starts as soon as the page is ready. Choose a text that isn't on the page before.

**If it fails** decides what happens when a step doesn't work: stop the loop, try twice more, or skip the step. The loop always stops if the phone is disconnected. The reason is shown in the window and in the log.

### If / else

**ADD STEP → If / else** adds three rows: **If**, **Else** and **End if**. For example, to go back whenever a tap leads to example.com:

```text
2.  Tap "Next"
3.  If the site is "example.com"
4.        Press Back
5.  Else
6.  End if
```

To put a step in a part, select the **If** or **Else** row, or a step in it, and press **ADD STEP**. A part without steps does nothing. An If can contain another If.

| If | True when |
|---|---|
| The site is in the list | The page belongs to one of the sites, including parts such as `m.example.com`. `notexample.com` doesn't count. Only the name matters: `example.com` and `example.com/anything` are the same, on the page and in this field. Enter one site, or several separated by commas. |
| The site is not in the list | A website is open that is none of the listed sites. Blank pages and files on the phone don't count. |
| The address has, or doesn't have | The text is, or isn't, anywhere in the address |
| The title has | The text is in the title of the page |
| The page shows | The text is on the page, on or off screen |
| The page doesn't show | The text isn't on the page, or is gone, such as "Loading" |
| An element ID is on the page | The element with this [ID](#loops) is on the page, on or off screen. **PICK FROM SCREEN** fills in the ID. |
| An element ID isn't on the page | The element isn't on the page, or is gone. If its text changed, it has another ID and counts as gone. |
| Chromium is in front | Chromium is what the phone shows |
| The step before failed | The last step failed, and is set to **Skip the step** |
| The round is | It is one of the rounds, such as `1`, `4-6` or `every 10`. Separate several with commas. |
| The time is | This computer's clock is in the range, such as `09:00-17:30` or `22:00-06:00`. The end isn't included. |
| A command succeeds | A [command](#commands) ends with exit code 0 |
| A tab is open | There is such a tab, also one that isn't shown. See below. |
| A tab isn't open | There is no such tab. If Chromium doesn't answer, both of these are no. |
| The battery is below | The phone's battery has less than this percentage. If the level is unknown, the answer is no. |
| A CAPTCHA appears | One that Ant Manager recognizes is on the screen and not completed yet. See below. |
| A variable | A [variable](#variables) compares to a value in the way you choose, such as **is at least** `5` |

**ADD STEP → If a tab is open**, or **If a tab is not open**, checks whether a tab exists, without switching to it. **Find by** says how to look for it:

- **Address or title:** any tab with this text in its address or title, ignoring capitals. **PICK FROM OPEN TABS** fills it in. Only the first 300 characters of each address are compared.
- **Its number:** there are at least this many tabs, or fewer for **not open**.
- **The ID you gave it:** a step gave a tab this ID, and it is still open.

For example, to use a tab again instead of opening another one:

```text
1.  If a tab with "example.com" is open
2.        Switch to the tab with "example.com"
3.  Else
4.        Open https://example.com
5.  End if
```

It answers at once. If a tap opens the tab, add a **Wait** step in front. Like the other tab steps, it sees only the incognito tabs while you are in incognito, and otherwise only the normal ones.

**ADD STEP → If an element ID appears** sets up the If for reacting to one certain element, also one without a text. For example, to close a banner only when it is there:

```text
3.  If the button "Close" with ID 1f0c9a3e is on the page
4.        Tap the button "Close" with ID 1f0c9a3e
5.  Else
6.  End if
```

To pick the element, it has to be on the phone's page at that moment. **Wait up to** is how long the If waits for it to appear. This needs a Chromium build with element IDs; with an older one, neither condition is ever true.

**ADD STEP → If a CAPTCHA appears** adds an If with the step that waits for you:

```text
3.  If a CAPTCHA appears
4.        Wait for a person at a CAPTCHA
5.  Else
6.  End if
```

Add your own steps before or after the wait, such as **Play a sound** or **Run a command**. If nobody completes the CAPTCHA in time, the loop stops, unless you set the wait to be skipped.

- Loops only notice a CAPTCHA where you put this If, or the wait on its own. Put it where one can appear, such as after opening a page.
- While it waits, the loop does nothing on the phone and keeps the screen on. The dashboard and the LOOPS window show the time left, and a [sound](#sounds) plays at once and then every minute. Ant Manager never taps or solves a CAPTCHA itself.
- Complete it on the phone. The loop notices when it is ticked or gone, and goes on. If it doesn't notice, press **CONTINUE** in that phone's box on the dashboard, or in the LOOPS window with that phone chosen. On the dashboard, it takes the place of **TOGGLE** and **CYCLE** during the wait.
- It knows the usual boxes of reCAPTCHA, hCaptcha and Cloudflare by their English names, and Cloudflare's page "Just a moment...". It doesn't notice those in other languages, or other kinds, such as letters in a picture.
- It needs a recent Chromium build. Older ones don't report that a box is ticked, and miss everything on pages that have their form in a frame (`<fieldset>`).

To need two conditions at once, put an If inside another If.

A new page takes a moment to open, so the If waits for its condition for up to **Wait up to**, 5 seconds by default. As soon as it is true, the steps under If run. If it isn't true by then, the steps under Else run. The whole time passes before every Else, so shorten it if that is too slow. The step before, the round, the time and the battery are answered at once, and a command when it ends.

**ADD STEP → If the site is not in a list** adds an If that is set up for leaving unexpected sites:

```text
3.  If the site is not in "mysite.com, example.org"
4.        Press Back
5.  Else
6.  End if
```

List every site that is fine, including the one the loop starts on. Some links pass through another site for a moment before they reach the expected one. If that sets it off too early, put a short **Wait** before the If.

A condition that is already true on the old page counts immediately. **TEST THIS STEP** on an If shows the answer for the page that is open now. Removing one of the three rows removes all three, but keeps the steps in between.

### Variables

A variable keeps a value under a name. **Set a variable** gives it one:

| Set to | The value becomes |
|---|---|
| This text | The text. It can contain other variables. |
| Its value plus a number | The old value plus the number. Use it to count. Without a value yet, it starts at 0. A negative number subtracts. |
| The next of a list | One item of a list separated by commas: the first in round 1, the second in round 2, and so on. After the last it starts again. |
| What the page shows | The text after another text on the page. See below. |
| The output of a command | What a [command](#commands) writes. If the command fails, the variable keeps its old value and the step fails. |

**What the page shows** reads a price, a status or a result. In **After**, enter the text in front of it: if the page shows `Total: 25 EUR`, then `Total:` gives `25 EUR`. If nothing follows in the same text, it takes the text to the right of it on the same line, which has to be on the screen. It never takes what is below. The step waits until there is a value and fails if none comes within **Give up after**. Check with **TEST THIS STEP** that it reads what you expect. Chromium cuts texts after 80 characters. What was typed into a text box can't be read, and a value with an IP address is refused.

To use a value, write the name in braces in the text of any other step, or press **INSERT VARIABLE**. For example, with a variable `city`:

- Type: `Weather in {city}`
- Open an address: `https://example.com/search?q={city}`. Spaces and special characters are encoded for you, except in a variable at the very start of the address.
- Wait for text: `Results for {city}`

These are always there, and you can't set them: `{round}`, `{loop}`, `{phone}` (its name), `{serial_no}` (its adb serial number, also as `{serial}`), `{url}` and `{title}` of the open page, `{date}` such as 2026-12-25, and `{time}` such as 14:05. `{random_site}` is the site that **Open a random address** chose last, such as `example.com`.

To check that a random address really led to its own site, enter `{random_site}` in **If the site is in a list** or **If the site is not in a list**. You can add other sites that are fine too: `{random_site}, example.org`.

**If → A variable** compares a value: whether it **is equal to**, **is not equal to**, is less or more than, or has something. **ADD STEP → If a variable is equal to** and **is not equal to** are shortcuts for it. To compare with another variable, write its name in braces as the value, such as `{other}`. Leave the value empty to check whether the variable has none. Two numbers are compared as numbers, anything else as text, ignoring capitals. Text is never less or more than something.

Good to know:

- Variables keep their values from round to round. Every run starts without any, and each phone has its own.
- A variable without a value counts as empty. A step whose text ends up empty fails.
- Names have letters, digits and `_`, and capitals don't matter.
- To write `{city}` itself, write `{{city}}`. Other braces need nothing special.
- In commands, use `"$ANT_CITY"` instead of `{city}`. **INSERT VARIABLE** does this for you.
- The LOOPS window shows the values below the progress bar. **TEST THIS STEP** uses those of the last run. Values aren't saved, and the API doesn't give them out.

### Commands

**Run a command** runs a line in `bash` on this computer, in your home folder, and waits until it ends. For example, to note each round in a file:

```bash
echo "$(date) round $ANT_ROUND: $ANT_URL" >> ~/loop-log.txt
```

The command can use these variables:

| Variable | Contents |
|---|---|
| `ANT_URL`, `ANT_TITLE` | The page open in Chromium |
| `ANT_ROUND`, `ANT_LOOP` | The round and the name of the loop |
| `ANT_PHONE`, `ANT_DATE`, `ANT_TIME` | The phone's name, and the date and time |
| `ANT_SERIAL_NO` | The adb serial number of the phone, for example for `adb -s "$ANT_SERIAL_NO" ...`. Also as `ANT_SERIAL` |

Your own [variables](#variables) are there too, with `ANT_` and capitals: `count` is `ANT_COUNT`.

Always put them in double quotes, as in `"$ANT_URL"`. Never use them with `eval` or `bash -c`: a website chooses its own address and title, and could put commands in them.

The step fails if the exit code isn't 0, or if the command takes longer than **Give up after**. It is then ended, together with the programs it started. **STOP** and closing the app end it too. What it writes is in the log. Commands can't ask questions, so `sudo` with a password doesn't work. To leave a program running, end the line with `> /dev/null 2>&1 &`.

**Commands can do anything you can,** such as deleting your files. Read the steps of a loop you got from someone else before you start it. The API can't create or change loops, but whoever has the key can start the ones you saved.

### Examples

`examples/` has a test page and loops that use it. The page runs on this computer and reaches the phones through adb, so it works without internet and nobody else can open it. Start it with Python 3 and leave it running:

```bash
./examples/start-test-page.sh
```

Copy the loops, then open **LOOPS** again:

```bash
mkdir -p ~/.config/ant_manager/loops && cp -n examples/loops/*.json ~/.config/ant_manager/loops/
```

| Loop | Shows how to |
|---|---|
| Example 1 | Press Back if a button opened another site, and go on if it didn't |
| Example 2 | Close a pop-up that only appears sometimes |
| Example 3 | Fill in a form and wait for the answer |
| Example 4 | Try up to twice more if the result is a failure, with an If inside an If |
| Example 5 | Load a long list, then scroll through it |
| Example 6 | Press Back on every site that isn't in a list |
| Example 7 | Run a command that notes each round in `/tmp/ant-example.txt` |
| Example 8 | Use a failed step, text that disappears, every second round and a command as conditions |
| Example 9 | Play one sound when the check succeeds and another when it doesn't |
| Example 10 | Take a name from a list each round, use it in a form, and count the checks that passed |

The page behaves at random, so the rounds take different paths.

`http://localhost:8123/captcha.html` shows Cloudflare's CAPTCHA with its official test keys, for trying out [If a CAPTCHA appears](#if--else). Add `?auto` for one that verifies by itself, `?ask` for one that asks for a tick, or `?fail` for one that always fails. Unlike the rest, it needs internet, as the CAPTCHA comes from Cloudflare.

`http://localhost:8123/apps.html` has one link of each kind that opens another app, for trying out **Ant config → Open links in other apps** in the browser.

### Import and export

**EXPORT** saves this loop, or all loops, to a file. Loops that they run are included. **IMPORT** adds the loops of such a file. It never replaces a loop that you have: if yours is different, the new one is called `Name (2)`. Read imported loops before you start them, as they can [run commands](#commands) on your computer. The file has everything in the steps, also typed text.

### Running

While a loop runs, the window shows how far it is:

| Mark | Meaning |
|---|---|
| Green row, ▶ | This step is running, with the time it has taken so far |
| ✓ | Done in this round. An If also says **yes**. |
| Arrow, **no** | The If wasn't true, so it went on at the Else |
| –, **skipped** | It failed, and is set to be skipped |
| ✕, **failed** | The loop stopped here. The reason is at the bottom. |

The panel at the bottom shows the current step, the round, the total time and a progress bar. For a loop without a last round, the bar shows the current round. A ▶ in the list of loops marks those that are running. The phone's box on the dashboard names the current step too.

You can look at or change other loops meanwhile. If you change the one that is running, its marks disappear, as the run goes on with the old steps.

You don't need the LOOPS window to run a saved loop:

- **On one phone:** press **LOOP** in its box and click the loop.
- **On several phones:** press **RUN LOOP** in the bar at the top, choose the loop and tick the phones. You can also choose another number of rounds for this run.

Every phone runs the loop at its own pace. If it fails on one, the others go on. Phones can run different loops too, but only one each. To see the steps of a run, open **LOOPS** and choose the phone.

**STOP** lets the current step finish first. Closing the app stops all loops. Changing a loop doesn't affect one that is running.

### Schedule

**SCHEDULE** in the main window starts loops by themselves. **ADD** one and choose:

| | |
|---|---|
| Loop | A saved loop. It runs with the number of rounds that is saved in it. |
| At | One or more times, such as `09:00, 18:30` |
| Every | A number of minutes, all day or only between two times, such as `09:00-17:00` or `22:00-06:00`. It counts from the first of these times, or from midnight. The last one is not included: with every 60 minutes, 09:00-17:00 starts the loop at 16:00 for the last time. |
| Days | The days on which it starts |
| Phones | Those you tick, or every phone that is connected at that time |

The list shows when each one starts next. Untick **On** to pause one. **DELETE** removes it from the schedule and leaves the loop as it is.

- **Ant Manager must be open,** in a window or [without one](#run-without-a-window). If both run, only one of them starts the loops.
- **The phone must be connected and unlocked, with the screen on.** Ant Manager can't turn the screen on or unlock it.
- A loop doesn't start on a phone where another one is still running. With **Every**, this is only noted in the log. With **At**, it counts as a failure, with the sound for a failed loop.
- If the computer was off or asleep at that time, the loop isn't started later. After sleep, the log says so.
- If you rename a loop, the schedule follows. If you delete one, its schedule stays and fails until you delete it too.

### Screen

While a loop runs, Ant Manager keeps the phone's screen on, as Android would otherwise turn it off after its usual time, and the loop would stop. This changes no setting on the phone. When the loop ends, the usual time applies again, at the latest two minutes after Ant Manager itself was closed or crashed.

- The phone must be unlocked and its screen on when the loop starts. Ant Manager can't turn the screen on, and the power button still turns it off.
- A screen that is on for hours uses a lot of battery, so keep the phone charging during long loops.
- It needs a Chromium build with the `AWAKE` command. With an older one, the log says so. Then set a long screen timeout on the phone.

### Run history

**RUN HISTORY** in the main window lists the last 200 runs: when, which loop and phone, how long it took, and how it went. For a run that failed, it shows the reason and a picture of the phone's screen at that moment. **TEST THIS STEP** is not listed.

The pictures show whatever was on the screen. They stay on this computer, in `~/.local/share/ant_manager/runs`, where only your user can read them. To keep none, turn off **Keep a picture of the screen when a loop fails** in Settings. **DELETE HISTORY** deletes the list and all pictures.

### Files

Loops are files in `~/.config/ant_manager/loops`, which you can copy or back up. The schedule is in `~/.config/ant_manager/schedule.json`. **Typed text is saved in them unencrypted, so don't put passwords in loops.** It is not written to the log.

If Chromium doesn't report the number of its tab, a loop that types leaves about one more open tab per round. See [Troubleshooting](troubleshooting.md#loops).

## Sounds

Choose the sounds in **SETTINGS**. **PLAY** lets you hear each one before you save.

| Event | Standard sound |
|---|---|
| Airplane mode changed (on, off or cycle) | Rise: two rising tones |
| Airplane mode failed | Alert: quick falling tones |
| Loop finished | Chime: four rising tones |
| Loop failed | Alarm: about a second of fast high and low tones |
| CAPTCHA needs a person | Double beep, at once and every minute until it is done |
| Phone connected | None |
| Phone disconnected | None |

The other built-in sounds are Ping and Low buzz. **Choose a file…** uses your own sound, such as a WAV, OGG or FLAC file. Keep the file where it is: if it is missing, the standard sound plays instead. Whether MP3 works depends on your player, and `aplay` plays only WAV and ignores the volume.

Only one sound plays at a time. If several happen together, the most important one wins:

1. CAPTCHA needs a person
2. Loop failed
3. Airplane mode failed
4. Phone disconnected
5. Loop finished
6. A **Play a sound** step
7. Airplane mode changed
8. Phone connected

It cuts off a less important sound that is already playing. Sounds that are less or equally important are skipped, not played later. A sound for an event is cut off after a minute, so that a long file doesn't hold back the others.

An action on all phones plays one sound at the end. It plays the failure sound if any phone failed. A loop you stop yourself makes no sound. If no sound player is installed, the app falls back to the terminal bell.

## Phone notifications

Ant Manager can send a message to your own phone, wherever it is, when a loop needs you. It uses [ntfy](https://ntfy.sh), a free app that needs no account. This is off until you set it up:

1. Install **ntfy** on your phone, from Google Play, F-Droid or the App Store.
2. In Ant Manager, open **SETTINGS** and press the button beside **Phone notifications**.
3. In the ntfy app, press **+** and subscribe to the topic that the window shows.
4. Press **SEND A TEST**. The message should arrive in a few seconds.
5. Tick **Send notifications to my phone** and press **SAVE**.

| Message | Standard |
|---|---|
| A loop failed, or the [schedule](#schedule) could not start it | On |
| A loop waits for a person at a CAPTCHA. Once for each one, not every minute | On |
| A loop finished | Off |

**TEST THIS STEP** and loops that you or a **Stop the loop** step stopped send none. If the server can't be reached, Ant Manager tries three more times, 20 seconds apart. After that, the log says so.

**Privacy:** the messages have the name of the loop and of the phone, and are readable for whoever runs the server. If the schedule could not start a loop, they also say why. **Include the step and the reason** adds the failed step, which can have texts and addresses of the page. A topic is like a password: anyone who knows it can read your messages and send you some. Press **NEW** to change it. To keep everything on your own computer, run your own ntfy server and enter its address.

## Settings

| Setting | Name in file | Default | Notes |
|---|---|---|---|
| Listen on address | `host` | `0.0.0.0` | `0.0.0.0` accepts requests from the whole network. `127.0.0.1` accepts them only from this computer. |
| Port | `port` | `8765` | 1–65535 |
| API key | `api_key` | empty | Empty means no key is needed |
| Cycle wait | `cycle_delay` | `3` | Seconds, 0–120 |
| Check phones every | `poll_interval` | `4` | Seconds, 1–120. Raise it if you have hundreds of phones. |
| Play sounds | `sound` | `true` | Same as the Beep switch |
| Volume | `sound_volume` | `100` | 0–100, for all sounds of this app |
| The six events | `sounds` | empty | Only those you changed. See [Sounds](#sounds). |
| Keep a picture of the screen when a loop fails | `failure_pictures` | `true` | For the [run history](#run-history) |
| Phone notifications | `notify` | off | See [Phone notifications](#phone-notifications) |
| Touch with the mouse, in the [live screen](#live-screen) | `live_touch` | `true` | |
| Choices in the [SCREENS](#several-live-screens) window | `screens` | 4 at once, live, no touching | `hidden` has the serial numbers of the phones you unticked |
| Start the API server on launch | `autostart_server` | `true` | Applies to the dashboard only |

Changes apply when you press Save. If the address, port or key changed, a running server restarts.

Settings are stored in `~/.config/ant_manager/config.json`:

```json
{
    "api_key": "",
    "autostart_server": true,
    "cycle_delay": 3,
    "drag_steps": true,
    "failure_pictures": true,
    "host": "0.0.0.0",
    "live_touch": true,
    "notify": {
        "failed": true,
        "finished": false,
        "on": false,
        "person": true,
        "reason": false,
        "server": "https://ntfy.sh",
        "topic": ""
    },
    "poll_interval": 4,
    "port": 8765,
    "screens": {
        "at_once": 4,
        "hidden": [],
        "live": true,
        "touch": false
    },
    "sound": true,
    "sound_volume": 100,
    "sounds": {}
}
```

The file appears the first time you save a setting. Edit it only while the app is closed. The API key and the topic are stored as plain text, which only your user can read.

## Run without a window

Headless mode runs only the API server, phone monitoring, the [schedule](#schedule) and [phone notifications](#phone-notifications). It needs no display, but Qt must still be installed.

```bash
./run.sh --headless
```

| Option | Meaning |
|---|---|
| `--headless` | Run without a window |
| `--port <port>` | Use this port |
| `--host <host>` | Listen on this address |
| `--api-key <key>` | Require this key |
| `--help`, `--version` | Show help or the version |

`--port`, `--host` and `--api-key` override the settings file for that run only. They have **no effect on the dashboard**, which always uses Settings. A key given with `--api-key` is visible to other users of the computer in the process list, so the settings file is the safer place for it.

Log lines go to the terminal. Press Ctrl+C to stop.

### Start automatically

To run the server in the background whenever you log in, create `~/.config/systemd/user/ant-manager.service`. Change the path to match your folder:

```ini
[Unit]
Description=Ant Manager API server

[Service]
ExecStart=/home/YOU/Projects/ant_manager/build/ant-manager --headless
Restart=on-failure

[Install]
WantedBy=default.target
```

Then turn it on:

```bash
systemctl --user enable --now ant-manager
```

To read its log:

```bash
journalctl --user -u ant-manager -f
```

While this service runs, the dashboard can't use the same port. Stop the service first, or give one of them a different port.

## Wi-Fi phones

Type the phone's address into the box in the bar and press **ADD**. Port 5555 is assumed if you leave it out. The phone must already accept ADB over Wi-Fi. To set that up, connect it by USB once and run:

```bash
adb -s SERIAL tcpip 5555
```

**Use USB for phones you toggle.** Airplane mode usually turns Wi-Fi off, which cuts the ADB connection. The app then can't confirm the change, and can't turn airplane mode off again. If that happens, turn it off on the phone itself.

## Managing many phones

The app has no fixed limit. It was tested with 200 simulated phones, and with 3 real phones at once.

- **USB:** each USB controller supports a limited number of devices. People commonly report 15–30 phones per controller, but it varies. PCIe USB cards add controllers.
- **Power:** use powered USB hubs.
- **Computer load:** every scan runs `adb` once for each phone. With hundreds of phones, increase **Check phones every**.

## Security

Anyone who can reach the server can control airplane mode on your phones, see their serial numbers and public IPs, and make your computer connect to ADB addresses. With an API key set, anyone who has the key can also see their addresses, run your loops, including their commands, and read and use the pages open in Chromium, including ones where the phone is signed in. Without a key, the server refuses touch commands and loops, and doesn't give out page addresses. To protect it:

- **Set an API key** if others use your network.
- **Listen only on this computer** if nothing else needs access: set the address to `127.0.0.1`.
- **Don't expose the port to the internet.** The server uses plain HTTP, so the key and all data travel unencrypted. For remote access, use a VPN or an SSH tunnel.
- **Be careful with web pages.** The server allows requests from any website (CORS), and actions also work as plain links. Without a key, a page opened on your network could trigger one, even if the server only listens on `127.0.0.1`.

If a firewall blocks other computers, you can allow only your local network. Change the range to match yours:

```bash
sudo ufw allow from 192.168.1.0/24 to any port 8765 proto tcp
```

## Update or remove

After changing or updating the source, run `./run.sh` again. It rebuilds what changed.

To remove Ant Manager, delete this folder and:

| Item | Location |
|---|---|
| Settings | `~/.config/ant_manager/` |
| IP history | `~/.local/share/ant_manager/` |
| Menu entry | `~/.local/share/applications/ant-manager.desktop` |
| Generated sounds | `~/.cache/ant_manager/` |
| Background service, if you made one | Run `systemctl --user disable --now ant-manager`, then delete the service file |

Nothing is installed on the phones.
