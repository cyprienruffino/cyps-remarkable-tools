# reScoreable

**Status: Live.** Latest release
[v0.4.1](https://github.com/cyprienruffino/reScoreable/releases/tag/v0.4.1)
(3 Dec 2026). Three commits on `main` are unreleased.

A score editor for the reMarkable: write notes with the pen, edit chord
grids, read and turn pages hands-free. Opens and exports MuseScore,
MusicXML, MEI, MIDI and iReal Pro. Built for a bass player who reads jazz
charts.

- Repo: <https://github.com/cyprienruffino/reScoreable>
- AppLoad id: `rescoreable` (installed in
  `/home/root/xovi/exthome/appload/rescoreable`)
- Data on the tablet: `~/.local/share/score/` (`scores/`, `ireal/`, `ink/`,
  `settings.json`, `trash/`)

## Architecture

- **Backend** ([backend/](https://github.com/cyprienruffino/reScoreable/tree/main/backend)), C++:
  - [score.cpp](https://github.com/cyprienruffino/reScoreable/blob/main/backend/score.cpp):
    the score model. An MEI document edited by `xml:id`, with undo snapshots.
    MEI is the native file format.
  - [engraver.cpp](https://github.com/cyprienruffino/reScoreable/blob/main/backend/engraver.cpp):
    Verovio 6.4.1 (submodule, built static) renders SVG; the tablet's own Qt
    draws it. Each page is drawn from a one-page excerpt with the full
    layout's system breaks, and the full layout is redone on a background
    thread after edits. Edits take ~150 ms, page turns ~100 ms
    (`/tmp/score/timing.log`).
  - [mscz/](https://github.com/cyprienruffino/reScoreable/tree/main/backend/mscz):
    MEI ↔ MuseScore (1–4) and MusicXML conversion.
  - [ireal.cpp](https://github.com/cyprienruffino/reScoreable/blob/main/backend/ireal.cpp):
    iReal Pro `irealb://` links and libraries, fetched from the web on the
    tablet.
  - [handwriting/](https://github.com/cyprienruffino/reScoreable/tree/main/backend/handwriting):
    reads chords written in the grid (spelling decoder + small CNN, plain C++).
  - [share.cpp](https://github.com/cyprienruffino/reScoreable/blob/main/backend/share.cpp):
    the Wi-Fi page on port 8080.
- **Frontend** ([ui/](https://github.com/cyprienruffino/reScoreable/tree/main/ui)),
  QML. [Editor.qml](https://github.com/cyprienruffino/reScoreable/blob/main/ui/Editor.qml)
  is the score view; [ChordGrid.qml](https://github.com/cyprienruffino/reScoreable/blob/main/ui/ChordGrid.qml)
  the chord grid.
- Commands go from QML to `handleCommand()` in
  [main.cpp](https://github.com/cyprienruffino/reScoreable/blob/main/backend/main.cpp),
  by `action` name.

## Build and test

```sh
nix develop -c cmake --build build-pc && nix develop -c ctest --test-dir build-pc   # 7 suites
nix develop -c cmake --build build-rm/app                                           # tablet build
```

After a Nix update the tablet build points at a stale toolchain; reconfigure
with `cmake --fresh -B build-rm/app -G Ninja -DCMAKE_TOOLCHAIN_FILE=$RM_TOOLCHAIN_FILE -DRM_TABLET=ON`.

Release recipe: build, then
`(cd dist && tar --owner=0 --group=0 -czf rescoreable-X-aarch64.tar.gz rescoreable)`,
`sha256sum` into `SHA256SUMS`, `gh release create vX --target main`.
Releases are made only when asked.

## Unreleased on main

| Commit | Change |
| --- | --- |
| [b068a16](https://github.com/cyprienruffino/reScoreable/commit/b068a16) | Grid PDF shows `%`; Δ, ø and ° chords shown without the 7 |
| [062e6f1](https://github.com/cyprienruffino/reScoreable/commit/062e6f1) | Grid: 4, 6 or 8 measures a row (View panel), bigger chords |
| [53e7190](https://github.com/cyprienruffino/reScoreable/commit/53e7190) | Section marks (A, B…) can be set and removed |

## Next

1. Release v0.4.2 with the three commits above, when asked.
2. No feature list is pending: the original idea list is done, and new
   features come from use at gigs and rehearsals.

## Watch out for

- The backend's main loop is `poll()`, not Qt's. Anything async from Qt
  (`QNetworkAccessManager`) must run on a thread with its own `QEventLoop`,
  picked up in `idle()`.
- In `handleCommand()`, an edit that returns no selection is treated as
  "nothing changed": no save, no redraw, no grid update. Return the current
  selection from edits that don't select anything.
- `appload-run` taps are unreliable early on (the window resizes after
  start). For scripted PC tests, a temporary QML `Timer` works better. Pen
  flows need the tablet (`rm-input pen`).
- Qt sets the C locale: never use `std::to_string` or `sscanf` for SVG numbers.
- Verovio quirks: a `pgHead` needs `func="first"` or `"all"`; excerpts can't
  hide a meter (strip it); excerpts after the first system need `labelAbbr`
  as their label.
- The MuseScore CLI clashes with the Nix glibc: `unset LD_LIBRARY_PATH`
  first.
- Display-only chord spelling (Δ, ø, ° without the 7) lives in
  `Score::shownChord`. The grid JSON carries both `text` (shown) and
  `symbol` (as written).
