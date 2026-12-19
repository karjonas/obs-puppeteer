# Changelog

Notable changes to OBS Puppeteer. Dates are release dates; this project follows
[semantic versioning](https://semver.org/), and anything below 1.0 may still
change shape between releases.

## 0.2.0 — 2026-12-19

- **Remember password**, off by default: saves the password once OBS accepts it
  and fills it in when that address is picked again. It goes in the system
  keychain, which the (i) next to the box names; on Linux without a keyring it is
  saved unencrypted, and the box says so. See the README's Security section.
- The LIVE time no longer restarts from zero when OBS loses the streaming service
  and reconnects; like the clock in OBS, it keeps counting until the stream stops.

## 0.1.1 — 2026-10-11

- When OBS quits, the app now retries quietly with one steady "Reconnecting…"
  message, instead of the connection form flickering on every attempt.
- A failed attempt to connect (a typo, or OBS not running) shows its error
  once instead of being retried every three seconds.
- The connection form no longer jumps when an error appears or clears.

## 0.1.0 — 2026-10-02

Initial release.

- Runs on Linux (AppImage) and Windows (single-file exe).
- Scenes, with live preview thumbnails, switched with one click.
- The current scene's sources, with visibility toggles.
- Audio inputs: mute, volume with a dB readout, and live level meters.
- Streaming and recording: start, stop, and how long each has been running.
- Studio Mode: preview and program side by side, a transition picker and a
  transition button.
- OBS info: FPS, CPU, bitrate and skipped frames.
- Remembers addresses that have connected before, and marks which are reachable.

### Known limitations

- The Windows executable is unsigned, so SmartScreen warns on first run.
- No macOS package yet. Building from source works; CI builds and tests it on
  macOS.
