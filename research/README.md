# Research apps

Small AppLoad apps that explore what xochitl exposes to apps. They found
how [xochitl-helpers](https://github.com/cyprienruffino/xochitl-helpers)'
`NativeInk.qml` and `Library.qml` work, and are kept for digging further.

To try one, pack and install it like any app:

```sh
cd research/ink-probe && rcc --binary -o resources.rcc application.qrc
ssh remarkable mkdir -p /home/root/xovi/exthome/appload/ink-probe
scp manifest.json resources.rcc remarkable:/home/root/xovi/exthome/appload/ink-probe/
```

then tap Reload in AppLoad's menu.

## The apps

- **ink-probe** creates xochitl's own pen input surface inside an app and
  logs what the pen manager does with it (`journalctl -u xochitl | grep
  PROBE`). Needs xochitl-helpers' xovi extension.
- **pen-debug-log** turns on xochitl's pen debug messages until it
  restarts, to see what a real notebook does with the pen.
- **library-probe** imports `/home/root/probe-import.pdf` into My files
  through xochitl's `DocumentImporter`, and tries `PlatformHelpers`.
  Needs no extension.

## What they found

Native ink:

1. The pen types are QML types xochitl registers: `PenInputSurface`,
   `PenInputLineHandler` and `SceneView` in `com.remarkable`,
   `ScenePenInputHandler` in `xofm.libs.devicesceneview`, `ScreenDriver` in
   `xofm.modules.devicesceneview`. An app can create them.
2. The live `PenInput` is the `penInput` property of xochitl's main window
   item (`legacydevice/window/main`), up the `parent` chain from the app.
3. `setTransform()` needs a real `QTransform`, which QML can't create:
   xochitl-helpers' extension provides them.
4. Inside AppLoad's window, the pen manager finds no area to draw in and
   hands the pen to the UI as a mouse. A surface moved onto the main window
   item gets the ink.
5. `strokeCompleted(Line)` gives the tool (eraser included) and the
   bounding box, but not the points: apps record them from the digitizer.
6. Notebooks don't use `PenInput.setFilterEvents()`. With xochitl's debug
   logging on, a stroke logs `begin stroke`, `New StrokeRenderer`, its
   points, then `end stroke`.

The library:

- Importing works live: `importFromUrls(urls, "")` imports into My files,
  and the `imported` signal carries the new document. xochitl's `finished`
  signal comes before the per-file `imported` and `failed` ones.
- `PlatformHelpers` is undefined on the tablet, so there's no export from
  an app.

Reading or listing xochitl's `qrc:` resources from an app crashes xochitl.
