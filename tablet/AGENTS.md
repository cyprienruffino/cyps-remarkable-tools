# This machine: a reMarkable tablet

You are running on the tablet itself, as root: a reMarkable Paper Pro
("Ferrari", 1620×2160) or Paper Pro Move ("Chiappa", 954×1696), whichever
`/sys/devices/soc0/machine` names. The user reaches you over SSH or from
reTerm, a terminal on the tablet's e-ink screen.

## Hardware and system

- NXP i.MX8M Mini: 4 Cortex-A53 cores (ARMv8.0, aarch64), 2 GB of RAM.
- reMarkable OS ("Codex Linux", built with Yocto), Linux 6.12.
- glibc 2.43, libstdc++ from GCC 16, Qt 6.10. systemd and udev are there;
  libevdev, Python and compilers are not.
- `/bin/sh` is bash. The everyday commands (`ls`, `head`, `grep`, `ps`...)
  are BusyBox's: they take fewer options than GNU's (`head -n 5`, not
  `head -5`), and there's no `ldd` (use `/lib/ld-linux-aarch64.so.1 --list`).
  GNU tools come from Nix, below.

## Where things can go

- `/` is read-only and small. `/etc`, `/var/lib`, `/var/cache`... are
  overlays on a tmpfs: changes there are lost at reboot. `/tmp` is a tmpfs
  (~1 GB of RAM).
- `/home` (encrypted, ~45 GB) is the only persistent, writable place: work in
  `/home/root`. Firmware updates replace the system, not `/home`.
- `~/.local/bin` is on the PATH (`claude`, `rm-input` live there), and so is
  `~/.nix-profile/bin`, Nix's programs.
- Don't remount `/` read-write or change the system unless the user asks:
  it's the reMarkable's own, and an update overwrites it anyway.

## Building programs: Nix

Nix (reNix) is installed, with the user's home-manager configuration: GCC,
make, CMake, Ninja, pkg-config, gdb, git and OpenSSH are on the PATH, from
`~/.nix-profile`. The configuration lives on the user's PC: to add a
program for good, ask them; for a one-off, `nix shell nixpkgs#PACKAGE`.

- Programs built with Nix's GCC link against Nix's glibc and libraries, in
  `/nix/store`: they run on this tablet, as long as Nix's store is there.
  For a binary that runs on the tablet's own libraries (or on another
  tablet), link statically, or ask the user to cross-compile it on the PC.
  xochitl's extensions must use the tablet's Qt 6.10: not Nix's.
- GCC targets ARMv8.0 by default, which suits the Cortex-A53. Don't pass
  `-march`/`-mcpu` for newer cores (`armv8.2-a`, `native` on a PC...):
  those programs crash with "Illegal instruction".
- Builds are slow on these cores: a small C++ file takes a few seconds; big
  projects are better cross-compiled on the user's PC.

## Running programs from elsewhere

Most aarch64 Linux programs built against glibc ≤ 2.43 run as they are:
static binaries, Debian/Ubuntu arm64 packages whose libraries are present.
Check a binary's libraries with `/lib/ld-linux-aarch64.so.1 --list ./prog`.
There is no X11 or Wayland: graphical apps go through AppLoad (below).

## The reMarkable side

- `xochitl` is the reMarkable interface (a Qt app, a systemd service).
  Restarting it (`systemctl restart xochitl`) closes the user's open
  document or app: ask first.
- xovi loads extensions into xochitl: `~/xovi/extensions.d/`. After a
  reboot it's started with `~/xovi/start`.
- AppLoad (a xovi extension) runs the user's apps, in
  `~/xovi/exthome/appload/<app>/`: an `external.manifest.json`, then either a
  QML frontend or a native binary drawing through qtfb. Its menu's Reload
  button picks up new or changed apps. reTerm (`reterm`), the terminal, is one.
- xochitl's log: `journalctl -u xochitl -f`; AppLoad and the apps it starts
  log there too.

## Testing AppLoad apps

`appload-run` runs a QML app (one with a `manifest.json` and `resources.rcc`)
off-screen, with its real backend: nothing shows on the tablet's screen. APP
is an app's directory, or the name of an installed one. If the command is
missing, it's `tablet/appload-run` in a checkout of cyps-remarkable-tools.

    appload-run start APP            # opens it, and keeps it open
    appload-run shot /tmp/shot.png   # then look at the picture
    appload-run tap 968,56
    appload-run stroke 100,900:400,950:700,900
    appload-run log                  # the app's messages and QML errors
    appload-run stop

- Coordinates are screen pixels, as in the pictures. Take a new picture after
  each step, and stop the app when done: one is open at a time.
- `appload-run --tap X,Y --screenshot FILE APP` does it all in one go.
- It runs a copy of the app with an empty, temporary home directory, so the
  user's data is neither seen nor changed. After rebuilding the app, `stop`
  and `start` again.
- Only the files are separate: a backend that reads the pen (for the eraser)
  still sees the real one, and one that shares over Wi-Fi really does.
- Not covered: e-ink refresh, pen latency, native ink, shader effects, and
  native (qtfb) apps such as reTerm. Those need the real screen, which
  `rm-input` taps for real: ask the user first.

## The terminal

In reTerm, the screen is e-ink: every redraw shows, and fast ones ghost. Keep
output short and avoid needless animation or repainting. The keyboard is the
reMarkable Type Folio, in the standard xkb layout of its language.
