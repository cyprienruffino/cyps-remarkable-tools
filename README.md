# remarkable-tools

Tools for developing [AppLoad](https://github.com/asivery/rm-appload) apps
for the reMarkable Paper Pro and Paper Pro Move, from a Linux PC:

- a dev shell with a cross compiler for the tablet and Qt's tools;
- a template for a new app, with a QML frontend and a C++ backend;
- `appload-run`, which runs an app on the PC, backend included;
- commands to install apps on the tablet, follow its logs, take
  screenshots and simulate touches, pen strokes and keys.

It's a Nix flake.

## Installing

On NixOS, in your flake:

```nix
inputs.remarkable-tools.url = "github:cyprienruffino/remarkable-tools";

# in nixosSystem's modules:
remarkable-tools.nixosModules.default
{ programs.remarkable-tools.enable = true; }
```

Elsewhere, the overlay (`remarkable-tools.overlays.default`) adds
`pkgs.remarkable-tools` and each tool by name. To try them without
installing:

```sh
nix shell github:cyprienruffino/remarkable-tools
```

The commands that talk to the tablet use SSH, as the host `remarkable`
(set `RM_HOST` to use another, e.g. `RM_HOST=root@10.11.99.1` over USB).
xovi and AppLoad must be installed on the tablet.

## Starting an app

```sh
nix flake init -t github:cyprienruffino/remarkable-tools
```

creates an app with a QML frontend and a C++ backend, using
[xochitl-helpers](https://github.com/cyprienruffino/xochitl-helpers) for
AppLoad's protocol, native ink, importing files and sharing over Wi-Fi. Its
README says how to build and install it.

## The dev shell

```sh
nix develop github:cyprienruffino/remarkable-tools
```

or, in a project's own flake, `remarkable-tools.devShells.${system}.default`.
It has:

- `aarch64-unknown-linux-gnu-gcc` and `g++`, and `$RM_TOOLCHAIN_FILE` for
  CMake (`cmake -B build -DCMAKE_TOOLCHAIN_FILE=$RM_TOOLCHAIN_FILE`).
  Binaries use the tablet's dynamic linker and link libstdc++ statically, so
  they only need the tablet's glibc;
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

## On the tablet

The tablet runs Linux on aarch64 with glibc, so it can run Claude Code and
build programs itself.

- [tablet/AGENTS.md](tablet/AGENTS.md) describes the tablet to an agent
  running there: the system, where files can go, BusyBox's quirks, building
  programs, AppLoad, testing apps.
- [tablet/appload-run](tablet/appload-run) runs a QML app off-screen on the
  tablet, to test it from there.
- `rm-setup-claude [VERSION]` installs Claude Code on the tablet from the
  PC, with AGENTS.md, without a package manager.

With [reNix](https://github.com/cyprienruffino/reNix), the flake gives them
to a tablet's home-manager configuration instead:

```nix
remarkable.packages = remarkable-tools.renixPackages;
home.packages = [ config.remarkable.packages.appload-run.package pkgs.claude-code ];
home.file.".claude/CLAUDE.md".source = "${remarkable-tools}/tablet/AGENTS.md";
```

## Research

[research/](research) has the small apps that worked out how xochitl's ink
and library can be used from an app, kept for reference.
