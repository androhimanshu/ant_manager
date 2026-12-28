# Ant Manager

Ant Manager is a Linux desktop app that turns **airplane mode** on and off on many Android phones at once. You can do it from a dashboard, or by sending a request to the app's built-in HTTP server. It is written in C++ with Qt 6 and controls the phones over **ADB**, without root.

![Dashboard with six phones wired to a laptop in the centre](docs/images/dashboard.png)

- **Network map dashboard:** your computer in the centre, phones on both sides. Red means airplane mode is on, green means it is off. Moving arrows (`<<<<<` or `>>>>>`) show which phone is running a command.
- **HTTP API:** other programs can toggle one phone, several, or all of them.
- **Public IP:** shows the address websites see for each phone, and gets a new one with a single "cycle" command on most mobile networks.
- **Many phones at once:** different phones are handled in parallel. Requests for the same phone wait their turn.
- **Live page address:** shows which page is open in the custom Chromium build on each phone, and streams every change to other programs.
- **Several live screens:** shows the screens of the phones you choose next to each other.
- **Touch control:** shows the phone's screen live, where you tap and swipe with the mouse. Lists what is on the screen of the custom Chromium build, and types there.
- **Schedule:** starts loops by themselves at set times.
- **Phone notifications:** tells your own phone when a loop fails or needs you.
- **Loops:** saved lists of steps, such as open, tap, type and wait, that run on a phone again and again.
- **Sounds:** different ones for success and failure, which you can change or replace with your own files.

## Quick start

1. Install the build tools and ADB (Ubuntu/Debian):

   ```bash
   sudo apt install build-essential cmake qt6-base-dev libavcodec-dev adb
   ```

2. On each phone (Android 10 or later), turn on **Developer options → USB debugging**, plug it in, and accept the "Allow USB debugging?" prompt.

3. Start the app. The first run builds it:

   ```bash
   ./run.sh
   ```

4. Toggle a phone by clicking it, or from a terminal. Replace `SERIAL` with the serial shown in the phone's box:

   ```bash
   curl -X POST http://localhost:8765/api/devices/SERIAL/toggle
   ```

> **Security:** by default the server accepts requests from any device on your network, with no key. Set an API key in Settings if you don't trust everyone on it. See [Security](docs/user-guide.md#security).

## Documentation

| Guide | What it covers |
|---|---|
| [User guide](docs/user-guide.md) | Installing, preparing phones, the dashboard, settings, running without a window, security |
| [API reference](docs/api.md) | Every endpoint, option, response field and error code, with examples |
| [How it works](docs/how-it-works.md) | ADB commands, public IP lookup, threads, source layout, changing the code |
| [Troubleshooting](docs/troubleshooting.md) | Fixes for common problems, and known limits |
| [Tests](tests/README.md) | Running the tests, with simulated phones or a real one |
