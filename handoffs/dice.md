# Dice & Life

**Status: Live.** No tagged releases; `main` is what runs on the tablet.

Life counters, dice, and a Magic: The Gathering match tracker (1v1, best of
three, 20 life).

- Repo: <https://github.com/cyprienruffino/remarkable-dice>
- AppLoad id: `dice` (`rm-deploy dist/dice`)
- Data on the tablet: `~/.local/share/dice/`

## Games (the match tracker)

Replaced the old Notes page on 13 Dec 2026.

- [ui/Matches.qml](https://github.com/cyprienruffino/remarkable-dice/blob/main/ui/Matches.qml):
  decks with their records, a deck's matches, the new-match form (deck,
  opponent, toss), and Share over Wi-Fi.
- [ui/Tracker.qml](https://github.com/cyprienruffino/remarkable-dice/blob/main/ui/Tracker.qml):
  a game: life on top, pen notes below, mulligans and who's on the play as
  buttons.
- [backend/http_share.h](https://github.com/cyprienruffino/remarkable-dice/blob/main/backend/http_share.h)
  and [backend/share_page.h](https://github.com/cyprienruffino/remarkable-dice/blob/main/backend/share_page.h):
  the Wi-Fi page to browse matches and download them (JSON, SVG notes, CSV,
  everything as a zip).

Files:

| Path | Content |
| --- | --- |
| `decks/<deck>/<date> vs <opponent>.json` | a match: toss, games, life history, mulligans, result |
| `decks/<deck>/… - game N.svg` | a game's handwritten notes (read back from the SVG polylines) |
| `matches.csv` | every match, one row each, for spreadsheets |

## Next

Nothing pending. Ideas if asked: stats per opposing deck, play/draw win
rates.

## Watch out for

- The backend is plain C++ with no JSON library. It only lists, reads,
  writes and moves files by path; the QML side does all the JSON.
- Its QML engine has no `Array.flatMap`: use `reduce`/`concat`.
- Use `send(…, MSG_NOSIGNAL)` in the HTTP server, or a closed browser tab
  kills the backend with SIGPIPE.
- `QDirIterator` name filters also hide folders: filter files by suffix
  instead.
