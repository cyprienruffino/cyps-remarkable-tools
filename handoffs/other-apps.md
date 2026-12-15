# Other apps

Finished and idle. Pick them up only if something breaks after an OS update.

## reCrossable

**Status: Done.** <https://github.com/cyprienruffino/recrossable>

A crossword game: write letters in the squares with the pen. Crosswords
from [CWC](http://cwordc.sourceforge.net/), letters read by a small
[dlib](http://dlib.net/) neural net.

## Sudoku

**Status: Done.** <https://github.com/cyprienruffino/remarkable-sudoku>

Write numbers with the pen or tap the keypad. Three levels, each with a
unique solution. The game in progress is saved in
`~/.local/share/sudoku/game`.

## Notebook templates

**Status: Done.** <https://github.com/cyprienruffino/remarkable-templates>

A chord grid notebook template. `install.sh` copies the templates to
`~/.local/share/custom-templates` and adds a xovi pre-start hook that
bind-mounts them over `/usr/share/remarkable/templates`.

Watch out for: xochitl caches templates. After changing one, restart
xochitl and test in a **new** notebook; an old one shows a stale page.

## vellum

[vellum-dev/vellum](https://github.com/vellum-dev/vellum) is someone else's
project and closes PRs opened by agents: prepare changes locally and let
Cyprien commit and open them.
