# cyps-remarkable-tools

Tools and libs for developing apps for the reMarkable Paper Pro family (Paper Pro,
Paper Pro Move), mainly [AppLoad](https://github.com/asivery/rm-appload) apps.
Enabled by a Nix flake

## Dev shell

```sh
nix develop github:cyprienruffino/nix-remarkable-sdk
```

It provides:

- `aarch64-unknown-linux-gnu-gcc`/`g++`, a cross compiler for the tablet, and
  `$RM_TOOLCHAIN_FILE`, a CMake toolchain file using it:
  ```sh
  cmake -B build -DCMAKE_TOOLCHAIN_FILE=$RM_TOOLCHAIN_FILE
  ```
  Binaries use the device's dynamic linker and link libstdc++ statically, so
  they only depend on the device's glibc. nixpkgs is pinned to a release whose
  glibc (2.40) is older than reMarkable OS's (2.43 on 3.29).
- `rcc`, `qml` and `qmltestrunner` (Qt 6), to pack, preview and test AppLoad
  QML frontends on a PC.
- `cmake`, `ninja`, `pkg-config` and `python3`.
- `appload-run`, `rm-deploy`, `rm-logs`, `rm-screenshot` and `rm-input`, below.
- `rm-setup-claude` and `rm-setup-debian`, to work on the tablet itself, below.

## Starting an app

```sh
nix flake init -t github:cyprienruffino/nix-remarkable-sdk
```

creates an AppLoad app with a QML frontend and a C++ backend, see its README.
`backend/appload.h` is a header-only client for AppLoad's backend protocol.

## Running apps on a PC

`appload-run <app directory>` stands in for AppLoad: it provides the
`net.asivery.AppLoad` QML module, starts the app's real backend over the same
socket protocol, and shows the frontend at the Paper Pro Move's resolution
(`--size pro` for the Paper Pro, or `WIDTHxHEIGHT`). Apps can use some of
xochitl's own QML modules, which `appload-run` replaces with stand-ins that do
nothing (see `appload-run/stubs`):

- `xofm.libs.epaper`: `ScreenModeItem { mode: ScreenModeItem.Pen }` makes the
  area it covers refresh with the fast, low latency waveform xochitl uses for
  ink, e.g. over a drawing area.

For testing, `--tap X,Y` clicks and `--stroke X1,Y1:X2,Y2:...` drags like a
pen (both repeatable) before `--screenshot file.png` saves the window and quits; with `QT_QPA_PLATFORM=offscreen` it needs no
display:

```sh
QT_QPA_PLATFORM=offscreen appload-run --tap 477,890 --screenshot shot.png dist-pc/myapp
```

With `--control SOCKET` the app stays open and takes commands, so that each
can depend on what the last one did: `appload-run --send SOCKET tap 477,890`,
`stroke X1,Y1:X2,Y2:...`, `screenshot shot.png` or `quit`.

On the tablet itself, [tablet/appload-run](tablet/appload-run) wraps all this
to test QML apps off-screen, e.g. from a Claude Code session: see "Testing
AppLoad apps" in [tablet/AGENTS.md](tablet/AGENTS.md). It needs a checkout of
this repo on the tablet and, in Debian, `qt6-base-dev` and
`qt6-declarative-dev`. From the checkout, install it with
`ln -s "$PWD/tablet/appload-run" ~/.local/bin/`.

To use it from a project's own flake, take
`inputs.remarkable-sdk.devShells.${system}.default`.

## Native ink

`templates/appload/ui/NativeInk.qml` lets apps write with the pen as fast as
in a notebook, using xochitl's own pen pipeline (`PenInputSurface` and
`ScenePenInputHandler`, which AppLoad apps can create). It needs the rm-sdk
extension, and falls back to drawing with the mouse elsewhere, e.g. in
`appload-run`.

xochitl draws the ink live but doesn't give the strokes to apps, so the app's
backend records them from the digitizer with `templates/appload/backend/pen_strokes.h`
and passes them to `NativeInk.addScreenStroke()`, which keeps and draws them;
the eraser end erases the ink it passes over. See Dice & Life's match tracker
(its notes) for a complete example. `pen_strokes.h` maps the pen to the
tablet's own screen, Paper Pro or Move, unless given a size.

Without the extension, `NativeInk` falls back to the pen as a mouse, which
draws too: the app must then drop the backend's strokes, or each is drawn
twice. The template's `main.qml` shows the check (whether `import RmSdk`
works).

What it took, for the curious: xochitl's pen manager only routes the pen to
input surfaces on its main window item (the one with a `penInput` property),
so `NativeInk` puts its surface there, over itself, instead of inside AppLoad's
window, where the manager finds no area to draw in and hands the pen to the UI
as a mouse. The surface and handler also need `setTransform()` with real
`QTransform`s, which is why the extension exists. `Logging.setFilterRules()`
with `rm.peninput`, `rm.digitizer` and `rm.stroke` shows the whole pipeline.

## Sharing over Wi-Fi

`templates/appload/backend/http_share.h` serves an app's files to browsers on
the same Wi-Fi, from the backend: a small HTTP server on plain sockets (no
Qt), polled with AppLoad's socket, answering each request at once through a
handler of yours. It comes with the tablet's Wi-Fi address (for the URL to
show) and a zip writer, to download everything at once.

```cpp
#include "http_share.h"

share::Server server;
const std::string url = server.start([](const std::string &path, const std::string &query) {
    if (path == "/") {
        return share::Server::Response { "200 OK", "text/html; charset=utf-8", "<h1>Hello</h1>" };
    }
    return share::Server::Response { "404 Not Found", "text/plain", "Not found" };
});
// url: "http://192.168.1.17:8080" (8081 or 8082 if taken), "" if it couldn't listen

// In the backend's poll loop, beside AppLoad's socket (poll skips the -1 of a stopped server):
pollfd fds[2] = { { appload.fd(), POLLIN, 0 }, { server.fd(), POLLIN, 0 } };
poll(fds, 2, -1);
if (fds[1].revents & POLLIN) {
    server.accept();
}
```

A `Response` can set `filename` for the browser to save it rather than show
it. Keep the handler's paths inside the app's folder: Dice & Life's (its
match tracker's Share over Wi-Fi) serves `/file/<path>` only for paths under
`~/.local/share/dice`, and a page drawn by the browser from a JSON
endpoint. Tell users to type the `http://`: without it, browsers try `https://`.

## Importing files into the library

`templates/appload/ui/Library.qml` imports PDFs and EPUBs from the tablet's
filesystem into My files (or a folder), and they appear right away, without
restarting xochitl. It needs nothing but xochitl: it calls xochitl's own
`DocumentImporter` (QML module `xofm.libs.library`), which handles dropped
files.

```qml
Library {
    id: library
    onImported: (documentId, name) => console.log("imported", name, documentId)
    onFailed: path => console.log("couldn't import", path)
}
// library.importFiles(["/home/root/some.pdf"])     // "" or no folder id: My files
```

A document's original file stays in xochitl's folder, at
`library.documentFile(documentId, "pdf")`, for the backend to read. The ink
written on it is stored separately: there's no on-tablet way yet to export a
PDF with the ink drawn in (xochitl's `PlatformHelpers.exportFile()` is
desktop-only, and its export menu only targets the cloud and integrations).
Adding files to xochitl's folder directly only shows them after a restart.

## The rm-sdk xovi extension

`xovi/rm-sdk` is a small [xovi](https://github.com/asivery/xovi) extension
adding helpers to xochitl's QML, for AppLoad apps to use with xochitl's own
types. It's built with `nix build .#rm-sdk-extension` and installed with
`rm-deploy-extension result/rm-sdk.so`. It provides:

- `import RmSdk`, `Transforms.identity()` and `Transforms.fromValues(m11, m12,
  m21, m22, dx, dy)`: QTransform values, which QML can't create, for xochitl
  types that need them.
- `Inspector.describe(object)`: any object's classes, typed properties, and
  method and signal signatures, from Qt's metadata, to see how xochitl's own
  types work.
- `Logging.setFilterRules(rules)`: switches logging categories while xochitl
  runs, e.g. `"rm.peninput.debug=true"` to see xochitl's own debug messages.

Extensions are compiled with the cross compiler against the host Qt's headers,
which match the tablet's Qt version (6.10); their Qt symbols resolve against
the Qt xochitl has loaded, so they don't link to it. The `.xovi` metadata
xovi expects is written by hand in `xovi-meta.cpp`.

`appload-run` has a stand-in for `RmSdk`, so apps using it still load on a PC.

## Tablet helpers

Both use the `remarkable` ssh host, set `RM_HOST` to use another one.

- `rm-deploy [--restart] <app directory>` installs an AppLoad app directory
  as `/home/root/xovi/exthome/appload/<directory name>`. Tap Reload in
  AppLoad's menu to load it: until then AppLoad keeps using the app's previous
  frontend, even when reopening it. It doesn't restart xochitl unless asked to:
  restarting it while an AppLoad app is open can crash it.
- `rm-logs [pattern]` follows xochitl's logs, where AppLoad and its apps log,
  optionally filtered.
- `rm-deploy-extension <extension.so>` installs a xovi extension and restarts
  xochitl to load it. A broken extension crashes xochitl on every start, so it
  refuses to run while an AppLoad app is open, checks that xochitl came back
  with xovi, and removes the extension again if it didn't.
- `rm-screenshot [output.png]` takes a screenshot of the tablet and copies it
  here. It needs the [rm-shot](https://github.com/rmitchellscott/rm-shot) xovi
  extension, and refuses to run until xochitl has been up for 30s: rm-shot
  crashes xochitl when asked for a screenshot while it's starting.
- `rm-input tap X Y`, `rm-input swipe X1 Y1 X2 Y2 [ms]` and
  `rm-input pen X1,Y1 X2,Y2 ... [/ X1,Y1 ...]` (`/` lifting the pen between
  strokes, for letters like P) simulate a finger or the pen, in screen
  pixels, by writing events to the touchscreen and digitizer, which xochitl
  handles like real ones. With `rm-screenshot`, that's enough to drive the
  tablet remotely, e.g. to open an app from AppLoad's menu and test it.
  Take a fresh screenshot before each tap: the screen may have changed.
  Taps mirror what a real finger sends, which `rm-input record [touch|pen]`
  prints for comparison. To close a fullscreen AppLoad app, swipe down from
  the top center (`rm-input swipe 477 0 477 250`) and tap the X right away,
  before AppLoad's title bar hides again. The screen size follows the
  tablet's model (Paper Pro or Move).
- `rm-input key KEY[+KEY...] ...` and `rm-input type TEXT` press keys on the
  Type Folio, which must be attached: xochitl reads them with its own layout
  and AppLoad forwards them to the app, like real keys. `key` names keys by
  their Linux names, so by their position: `esc`, `enter`, `space`,
  `ctrl+c`, `shift+a`, `altgr+e`, `leftbrace`, `backslash`... On a French
  folio `a` is the key printed Q, and `backslash` is the `<>` key. `type`
  types letters, digits, spaces and newlines, finding their keys in the
  folio's language; other characters need `key`. The kernel drops codes the
  folio doesn't declare (such as `102nd`), and `rm-input record
  key` prints what the real keys send.

They're also available without the dev shell:

```sh
nix run github:cyprienruffino/nix-remarkable-sdk#rm-deploy -- dist/myapp
```

## Working on the tablet itself

The tablet is plain aarch64 Linux with glibc (2.43 on OS 3.29), so it can run
Claude Code and build programs for itself. Two commands set that up over ssh,
from the PC; both can be run again, to update or repair.

- `rm-setup-claude [VERSION]` installs Claude Code: Anthropic's stock
  `linux-arm64` build runs as it is (unlike on Android, where it needs a glibc
  loader and patches). It downloads the latest version or VERSION, checks it
  against the release's manifest, and copies it to `~/.local/bin/claude`
  (skipped when the tablet already has it). It also installs
  [tablet/AGENTS.md](tablet/AGENTS.md) as `~/.claude/AGENTS.md`, imported by
  `~/.claude/CLAUDE.md`: what the tablet is, where files can go, BusyBox's
  quirks, how to build programs, and AppLoad. Then log in once, over ssh where
  copy-paste works: `ssh remarkable`, `claude`, `/login`, and open the URL it
  gives on any device. The login is kept in `~/.claude`, and works in reTerm
  too. Without a browser at all, `claude setup-token` on the PC gives a token
  for `CLAUDE_CODE_OAUTH_TOKEN` on the tablet.
- `rm-setup-debian [PACKAGE...]` sets up a Debian 13 chroot in `/home/debian`,
  from Debian's official arm64 image (`DEBIAN_IMAGE` to change it), with a C/C++
  toolchain by default (`build-essential cmake ninja-build pkg-config git
  openssh-client gdb`) or the PACKAGEs given. It installs
  [tablet/debian](tablet/debian) as the `debian` command: `debian` opens a shell
  in Debian, `debian CMD` runs one
  command there. `/home/root` is shared at the same path, and `debian` starts
  in the current directory: edit outside, build inside, run anywhere. Programs
  built there run on the tablet outside the chroot, since Debian's glibc
  (2.41) is older than the tablet's; the command checks that. GCC 14
  compiles a small C++ file in a few seconds on the Cortex-A53: big projects
  are better cross-compiled on the PC.

  It also installs [tablet/git](tablet/git), which runs Debian's `git`, `ssh`,
  `scp`, `sftp`, `ssh-keygen` and `ssh-keyscan` from the tablet's own shell,
  with its `~/.ssh` and `~/.gitconfig`. They only see files under
  `/home/root`. Aliases in `~/.bashrc` put `ssh` and `scp` before Dropbear's.

Nothing touches the read-only system: `/home` survives firmware updates, and
the chroot's mounts are redone by `debian` after a reboot. To remove it all:
reboot, then delete `/home/debian`, `~/.local/bin/debian`, the `git`, `ssh`,
`scp`, `sftp`, `ssh-keygen` and `ssh-keyscan` next to it, their aliases in
`~/.bashrc`, `~/.local/bin/claude` and `~/.claude`.

## Handoffs

[handoffs/](handoffs) has where each project stands (reScoreable, Dice & Life,
this SDK, the other apps), how to work on it, and what to do next.
