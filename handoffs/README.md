# Handoffs

Where each reMarkable project stands, how to work on it, and what to do next.
State as of 15 Dec 2026. All projects target the Paper Pro family on OS 3.x
with [xovi](https://github.com/asivery/xovi) and
[AppLoad](https://github.com/asivery/rm-appload), and are tested on a Paper
Pro Move.

| Project | Status | Handoff |
| --- | --- | --- |
| [reScoreable](https://github.com/cyprienruffino/reScoreable) | Live, v0.4.1 + unreleased work | [rescoreable.md](rescoreable.md) |
| [Dice & Life](https://github.com/cyprienruffino/remarkable-dice) | Live, no releases | [dice.md](dice.md) |
| This SDK | Live | [sdk.md](sdk.md) |
| [reTerm](https://github.com/cyprienruffino/reTerm) | Live, on the Pro (Move untested) | its [README](https://github.com/cyprienruffino/reTerm#readme) |
| [reChords](https://github.com/cyprienruffino/reChords) | Live, on both (Move untested by hand) | its [README](https://github.com/cyprienruffino/reChords#readme) |
| [reCrossable](https://github.com/cyprienruffino/recrossable), [Sudoku](https://github.com/cyprienruffino/remarkable-sudoku), [templates](https://github.com/cyprienruffino/remarkable-templates) | Done, idle | [other-apps.md](other-apps.md) |

## The dev loop, for every AppLoad app

1. Build inside `nix develop` from this repo (see [sdk.md](sdk.md)).
2. Check the frontend on the PC: `appload-run --delay 3000 --screenshot out.png dist-pc/<app>`.
   **Deploy only if it prints no QML error** (`syntax error`, `unavailable`):
   a broken frontend shows as a blank app on the tablet.
3. Kill the running backend: `ssh remarkable 'kill $(pidof entry)'`.
4. `rm-deploy dist/<app>`.
5. **Tap Reload in AppLoad's menu.** AppLoad keeps the old `resources.rcc`
   until then, so the new backend runs with the old UI and features look
   broken when they aren't.

Reloading with `rm-input` (Move coordinates, 954×1696):

```sh
rm-input swipe 477 3 477 700 400   # show the window bar
rm-input tap 915 38                # its X, right away: it hides fast
rm-input tap 860 55                # Reload
rm-input tap 576 210               # reopen the app (reScoreable's icon here)
```

## Device gotchas

- Don't restart xochitl while an AppLoad app is open: it can crash in
  AppLoad's shutdown and reboot the tablet. A reboot turns xovi off; run
  `/home/root/xovi/start` and wait ~35 s.
- Don't take a screenshot (`rm-screenshot`) within ~30 s of xochitl starting:
  rm-shot segfaults xochitl.
- Take a fresh screenshot right before every `rm-input tap`. Taps from a
  stale screenshot land on the wrong thing (once, a private notebook).
- Never send an AppLoad app code that lists or reads xochitl's `qrc:`
  resources: it crashes xochitl.
- The main window's `applicationID` in `ui/main.qml` must match
  `manifest.json`'s id. `appload-run` ignores it, so a mismatch only breaks
  the tablet.
- Logs: `journalctl -u xochitl` on the tablet, or `rm-logs [pattern]`.
