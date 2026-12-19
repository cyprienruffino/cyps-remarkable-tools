# This SDK (cyps-remarkable-tools)

**Status: Live.** Shared tooling for every reMarkable project. Improve it
whenever it's limiting; reusable pieces from the apps belong here.

## What `nix develop` gives

- An aarch64 cross gcc, with `$RM_TOOLCHAIN_FILE` for CMake.
- Host Qt 6 `rcc`, `qml` and `qmltestrunner`.
- [scripts/](../scripts): `rm-deploy`, `rm-logs`, `rm-input` (tap, swipe,
  pen, eraser, folio keys) and `rm-screenshot`, all through the `remarkable`
  ssh host (or `RM_HOST=root@10.11.99.1` over USB).
- [appload-run](../appload-run): runs an AppLoad app on the PC with its real
  backend, with `--tap`, `--screenshot` and `--size pro`.
- `rm-setup-claude` and `rm-setup-debian`: Claude Code on the tablet (with
  [tablet/AGENTS.md](../tablet/AGENTS.md) for it), and a Debian chroot to build
  programs there (`debian make`...). See the README's "Working on the tablet
  itself"; set up on the Paper Pro, not yet on the Move.

nixpkgs is pinned to nixos-25.11: its glibc must not be newer than the
tablet's.

## The AppLoad template

`nix flake init -t` gives [templates/appload](../templates/appload). Files
apps copy in:

| File | What it does |
| --- | --- |
| [backend/appload.h](../templates/appload/backend/appload.h) | the socket protocol with the frontend |
| [backend/pen_strokes.h](../templates/appload/backend/pen_strokes.h) | records pen points from the digitizer |
| [backend/http_share.h](../templates/appload/backend/http_share.h) | Wi-Fi HTTP server + zip, plain sockets (from Dice & Life) |
| [ui/NativeInk.qml](../templates/appload/ui/NativeInk.qml) | xochitl's own ink inside an app |
| [ui/Library.qml](../templates/appload/ui/Library.qml) | imports files into the reMarkable library |

## Native ink

How [NativeInk.qml](../templates/appload/ui/NativeInk.qml) works, found in
[research/ink-probe](../research/ink-probe):

- A `PenInputSurface { handler: ScenePenInputHandler }` reparented onto
  xochitl's main window item (objectName `legacydevice/window/main`).
  Inside AppLoad's window the pen is treated as a mouse.
- Identity transforms on the surface and handler (`xovi/rm-sdk`'s `RmSdk`),
  then `manager.registerInput(surface)`. No `setFilterEvents`.
- `strokeCompleted(Line)` gives the tool and bounding box but no points, so
  the backend records them ([pen_strokes.h](../templates/appload/backend/pen_strokes.h)).
- The eraser draws a grey trace; the app does the erasing itself.
- Move digitizer to screen: x × 954/6760, y × 1696/11960, no rotation.

## Next

Nothing pending. Candidates to move here from the apps: reScoreable's
handwriting reader (chords and digits), and its Wi-Fi share page.
