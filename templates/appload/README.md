# My App

An [AppLoad](https://github.com/asivery/rm-appload) application for the reMarkable Paper Pro family.

- `ui/`: the QML frontend, loaded by AppLoad inside xochitl
- `backend/`: the backend process, talking to the frontend over AppLoad's
  socket through `appload.h`
- `xochitl-helpers/`: [xochitl-helpers](https://github.com/cyprienruffino/xochitl-helpers),
  a git submodule: AppLoad's protocol (`appload.h`), native ink
  (`NativeInk.qml`, `pen_strokes.h`), importing files (`Library.qml`) and
  sharing over Wi-Fi (`http_share.h`)

To rename it, change `myapp` in `manifest.json`, `ui/main.qml`, `CMakeLists.txt`
and `.github/workflows/release.yml`.

## Building

First, once, add the helpers (a template can't bring a submodule):

```sh
git init && git submodule add https://github.com/cyprienruffino/xochitl-helpers.git
```

In `nix develop`:

```sh
# On the PC, with the backend, at the Paper Pro Move's resolution
cmake -B build-pc -G Ninja && cmake --build build-pc
cmake --install build-pc --prefix dist-pc/myapp
appload-run dist-pc/myapp

# On the tablet
cmake -B build-rm -G Ninja -DCMAKE_TOOLCHAIN_FILE=$RM_TOOLCHAIN_FILE && cmake --build build-rm
cmake --install build-rm --prefix dist/myapp
rm-deploy dist/myapp
rm-logs myapp
```

## Releasing

Publishing a release on GitHub runs `.github/workflows/release.yml`, which
builds the app for the tablets and attaches it to the release, as
`myapp-aarch64.tar.gz`. Without Nix or reNix, it installs from a PC in one
command, with the tablet in developer mode and xovi and AppLoad installed on
it (over USB, the tablet is `10.11.99.1`; replace `OWNER/REPO`):

```sh
curl -L https://github.com/OWNER/REPO/releases/latest/download/myapp-aarch64.tar.gz | ssh root@10.11.99.1 'tar -xzf - -C /home/root/xovi/exthome/appload/'
```

then tap **Reload** in AppLoad's menu.
