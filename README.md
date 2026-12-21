# reNix-devtools

Tools for developing [AppLoad](https://github.com/asivery/rm-appload) apps
for the reMarkable Paper Pro and Paper Pro Move, on Linux or macOS:

- a dev shell with a cross compiler for the tablet and Qt's tools;
- a template for a new app, with a QML frontend and a C++ backend;
- `appload-run`, which runs an app on the PC, backend included;
- commands to install apps on the tablet, follow its logs, take
  screenshots and simulate touches, pen strokes and keys.

It's a Nix flake, the development side of
[reNix](https://github.com/cyprienruffino/reNix), which installs the apps
on the tablet. The tools themselves don't need reNix on the tablet: only
xovi and AppLoad.

## Installing

The tools come with [Nix](https://nixos.org/download/), which installs on
any Linux distribution and on macOS, next to the system's own packages:

```sh
sh <(curl -L https://nixos.org/nix/install) --daemon
```

Then enable flakes, once: add `experimental-features = nix-command flakes`
to `~/.config/nix/nix.conf`. (The
[Determinate Systems installer](https://github.com/DeterminateSystems/nix-installer)
does both in one step.)

To try the tools without installing them:

```sh
nix shell github:cyprienruffino/reNix-devtools
```

To install them in your user's profile:

```sh
nix profile add github:cyprienruffino/reNix-devtools
```

(`nix profile install` with older versions of Nix.) Or, if you manage your
system or home with Nix, add the flake as an input
(`inputs.renix-devtools.url =
"github:cyprienruffino/reNix-devtools"`) and import its module:

- home-manager, on any Linux or macOS:
  `renix-devtools.homeModules.default`;
- nix-darwin: `renix-devtools.darwinModules.default`;
- NixOS: `renix-devtools.nixosModules.default`;

then set `programs.renix-devtools.enable = true;`. The overlay
(`renix-devtools.overlays.default`) adds
`pkgs.renix-devtools` and each tool by name.

The commands that talk to the tablet use SSH, as the host `remarkable`
(set `RM_HOST` to use another, e.g. `RM_HOST=root@10.11.99.1` over USB).
xovi and AppLoad must be installed on the tablet.

## Starting an app

```sh
nix flake init -t github:cyprienruffino/reNix-devtools
```

creates an app with a QML frontend and a C++ backend, using
[xochitl-helpers](https://github.com/cyprienruffino/xochitl-helpers) for
AppLoad's protocol, native ink, importing files and sharing over Wi-Fi. Its
README says how to build and install it.

## The dev shell

```sh
nix develop github:cyprienruffino/reNix-devtools
```

or, in a project's own flake, `renix-devtools.devShells.${system}.default`.
It has:

- a cross compiler for the tablet, and `$RM_TOOLCHAIN_FILE` for CMake
  (`cmake -B build -DCMAKE_TOOLCHAIN_FILE=$RM_TOOLCHAIN_FILE`). On Linux
  it's GCC (`aarch64-unknown-linux-gnu-gcc` and `g++`); on macOS, clang and
  lld (`aarch64-remarkable-linux-gnu-clang` and `clang++`), with the same
  glibc and libstdc++. Binaries use the tablet's dynamic linker and link
  libstdc++ statically, so they only need the tablet's glibc;
- Qt 6's `rcc`, `qml` and `qmltestrunner`, to pack, preview and test QML;
- CMake, Ninja, pkg-config and Python;
- the tools below.

## Running an app on the PC

```sh
appload-run dist-pc/myapp
```

stands in for AppLoad: it provides the `net.asivery.AppLoad` QML module,
starts the app's backend over AppLoad's socket protocol, and shows the
frontend at the Paper Pro Move's resolution (`--size pro` for the Paper Pro,
or `WIDTHxHEIGHT`). xochitl's own QML modules that apps may use, and
xochitl-helpers' extension, are replaced by stand-ins that do nothing.

On macOS, which has no `SOCK_SEQPACKET` Unix sockets, `appload-run` and
backends built with xochitl-helpers' `appload.h` carry the same messages
over a stream socket instead. A backend built for the PC must also avoid
Linux-only APIs; xochitl-helpers' headers already do (there, `pen_strokes.h`
finds no digitizer).

To test without a display:

```sh
QT_QPA_PLATFORM=offscreen appload-run --tap 477,890 --screenshot shot.png dist-pc/myapp
```

`--tap X,Y` clicks and `--stroke X1,Y1:X2,Y2:...` drags like a pen, before
`--screenshot` saves the window and quits. With `--control SOCKET` the app
stays open and takes commands one at a time: `appload-run --send SOCKET tap
477,890`, `stroke ...`, `screenshot shot.png`, `quit`.

## Working with the tablet

- **`rm-deploy [--restart] DIR`** installs an app folder as
  `~/xovi/exthome/appload/<name>`. Tap Reload in AppLoad's menu to load it.
  It only restarts xochitl if asked: restarting it while an app is open can
  crash it.
- **`rm-deploy-extension FILE.so`** installs a xovi extension and restarts
  xochitl to load it. It refuses while an app is open, and removes the
  extension again if xochitl doesn't come back.
- **`rm-logs [PATTERN]`** follows xochitl's log, where AppLoad and its apps
  log.
- **`rm-screenshot [FILE.png]`** takes a screenshot. It needs the
  [rm-shot](https://github.com/rmitchellscott/rm-shot) extension, and waits
  until xochitl has been up for 30 s, since rm-shot crashes it before.
- **`rm-input`** simulates input, in screen pixels, through the tablet's own
  input devices, so xochitl handles it like the real thing:
  - `rm-input tap X Y`, `rm-input swipe X1 Y1 X2 Y2 [MS]`;
  - `rm-input pen X1,Y1 X2,Y2 ... [/ X1,Y1 ...]`, a pen stroke (`/` lifts
    the pen);
  - `rm-input key KEY[+KEY...]` and `rm-input type TEXT`, on an attached
    Type Folio. Keys have their Linux names, so they go by position: on a
    French folio, `a` is the key printed Q;
  - `rm-input record [touch|pen|key]` prints what the real devices send.

  With `rm-screenshot`, that's enough to drive the tablet remotely. Take a
  fresh screenshot before each tap, since the screen may have changed. To
  close a fullscreen app, swipe down from the top center and tap the X
  before the title bar hides again.

## A development loop

1. Build in the dev shell, for the PC and for the tablet.
2. Run it on the PC, e.g.
   `appload-run --delay 3000 --screenshot out.png dist-pc/myapp`, and check
   it prints no QML error: a frontend that doesn't load shows as a blank app
   on the tablet.
3. Stop the app's running backend: `ssh remarkable 'kill $(pidof entry)'`.
4. `rm-deploy dist/myapp`, then Reload in AppLoad's menu. Until then AppLoad
   keeps the old frontend, with the new backend.

Pitfalls:

- An app that lists or reads xochitl's `qrc:` resources crashes xochitl.
- The window's `applicationID` in `main.qml` must match `manifest.json`'s
  id. `appload-run` doesn't check it.
- The QML engine has no `Array.flatMap`.
- A backend serving HTTP must use `send(…, MSG_NOSIGNAL)`, or a closed
  browser tab kills it with SIGPIPE.

## Releasing an app

Building takes Nix, but installing a release doesn't: the reusable workflow
[appload-release.yml](.github/workflows/appload-release.yml) builds an app
in its repository's dev shell when a release is published on GitHub, and
attaches it to the release as `NAME-aarch64.tar.gz`, with `SHA256SUMS`. Its
header shows the workflow to add to an app's repository; the template has
it. Then anyone installs the latest release from a PC with:

```sh
curl -L https://github.com/OWNER/REPO/releases/latest/download/NAME-aarch64.tar.gz | ssh root@10.11.99.1 'tar -xzf - -C /home/root/xovi/exthome/appload/'
```

and taps Reload in AppLoad's menu.

## On the tablet

[tablet/appload-run](tablet/appload-run) runs a QML app off-screen on the
tablet itself, to test it there (from a terminal, or an agent running on
the tablet). With [reNix](https://github.com/cyprienruffino/reNix), add it
to a tablet's home-manager configuration:

```nix
remarkable.packages = renix-devtools.renixPackages;
home.packages = [ config.remarkable.packages.appload-run.package ];
```
