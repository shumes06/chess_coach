# Chess_coach

A terminal chess trainer written in C, with **Coach Biscuit**, an opinionated orange tabby who reacts to every move, explains what went wrong, warns you about threats, gives graded hints, and reviews your games afterwards.

Biscuit's lines can be written live by a language model running **on your own Mac** (no cloud, no API key):

1. **Apple Intelligence** on macOS 26 (Tahoe) or later, through Apple's on-device model.
2. **Ollama** on any macOS version, with a small local model such as Llama 3.2.
3. If neither is available, a large set of built-in quips.

Chess_coach picks the first one that works. The chess facts are always computed by Chess_coach's own engine, so the coach never makes up moves.

## Build

```sh
make            # builds ./chess_coach, and ./chess_coach_llm if the macOS 26 SDK is available
./chess_coach
```

- The game is plain C11 with no dependencies (`cc`, `make`, libm).
- `chess_coach_llm` is a tiny Swift helper (one file, `llm/chess_coach_llm.swift`), because Apple only exposes its on-device model through the Swift `FoundationModels` framework. It needs Xcode 26 or Command Line Tools with the macOS 26 SDK (`xcode-select --install`). If it can't be built, everything else still works.
- To use Apple Intelligence: System Settings → Apple Intelligence & Siri → turn it on, and let the model finish downloading.

## Coach voice setup

**Ollama (works on macOS 14 Sonoma and later)**

```sh
brew install ollama          # or download the app from ollama.com
ollama serve                 # skip if the Ollama app is already running (menu bar llama)
ollama pull llama3.2         # ~2 GB, a good fit for quick coach lines
./chess_coach                      # the start screen should say "coach voice: Ollama: llama3.2 (local)"
```

Chess_coach picks the best small chat model you have installed (llama3.2, gemma3, qwen2.5, phi4-mini, ...). To choose one yourself, run `./chess_coach --ollama gemma3:4b` or set `CHESS_COACH_OLLAMA_MODEL`. `OLLAMA_HOST` is respected if your server isn't on `127.0.0.1:11434`. Chess_coach loads the model in the background at startup, so the first line or two may come from the built-in quips while it warms up.

**Apple Intelligence (macOS 26+)**

Install Xcode 26, turn on Apple Intelligence in System Settings, then run `make helper`. On older SDKs, `make` skips this step automatically.

## Features

**Play vs bots.** Ten levels, from *Yarnball* (~400, mostly random) up to *Big Cat* (full strength). Lower levels use shallow search plus noise, so they make human-looking mistakes. Bots play varied openings from a built-in book.

**Coach Biscuit during the game**
- Classifies every move: Brilliant `!!`, Great `!`, Best, Excellent, Good, Book, Inaccuracy `?!`, Mistake `?`, Miss, Blunder `??`.
- Explains why, from the engine: "Your knight on e5 can be taken: Black plays dxe5", "This allows mate in 2", "Nxe5 would have won a bishop", "Forks the queen and rook!"
- Offers a takeback after mistakes and blunders.
- Warns about the opponent's threats before you move, and tells you (without spoiling it) when the bot has blundered and there's something to find.
- Opening-principle tips: early queen moves, knights on the rim, moving the same piece twice, uncastled king.
- Names the opening as you play (Italian, Sicilian Najdorf, London, ...).

**Hints.** `hint` once gives the theme ("something is up for grabs"), twice highlights the piece, three times shows the move and line. `best` jumps straight to the answer.

**Ask the coach.** `ask why is my bishop bad?` sends your question plus the engine's facts to the local model.

**Game review** (`review` after a game, or any time):
- Accuracy for both sides, a rough game rating, and counts of each move class.
- Key moments list, eval graph, and move-by-move stepping with the engine's preferred move highlighted.
- **Retry**: at any inaccuracy, mistake or blunder, press `r` to try to find a better move yourself (three attempts, with a hint on the last).
- Save an annotated PGN.

**Analysis board.** Play both sides from the start or from any FEN; the coach comments on every move.

**PGN review.** Load any PGN (`./chess_coach --review game.pgn`, or from the menu) and get the full review for either side.

## In-game commands

| Command | What it does |
|---|---|
| `e4`, `Nf3`, `exd5`, `O-O`, `e7e8q` | make a move (SAN or coordinates) |
| `hint` | progressive hint (repeat for more) |
| `best` | show the best move and line |
| `threats` | what is the opponent threatening? |
| `undo` | take back your last move |
| `ask <question>` | ask the coach anything about the position |
| `review` | analyse the game so far |
| `flip`, `eval`, `theme` | flip board, toggle eval bar, cycle board colours |
| `save`, `fen` | write a PGN / show the FEN |
| `resign`, `menu`, `help` | |

## Options

```
--ascii          letters instead of chess glyphs
--no-color       no ANSI colours
--no-llm         built-in quips only
--apple          use only Apple Intelligence for the coach voice
--ollama [MODEL] use only Ollama (optionally a specific model)
--llm PATH       path to chess_coach_llm (default: next to chess_coach)
--big / --small  force board size (default: large in windows of at least 122x42)
--theme N        board theme
--review FILE    open a PGN straight into game review
--perft N        move-generator self-test
```

Settings (menu option 4) toggle the coach voice, takeback offers, threat warnings, blunder alerts, chattiness, coach analysis time, theme, piece style, eval bar and board size.

## How it fits together

```
src/chess.c   board, legal move generation (perft-verified), SAN/FEN, static exchange eval
src/engine.c  alpha-beta + quiescence, transposition table, null-move, LMR, PSTs; bot levels
src/book.c    named opening lines, indexed by position
src/game.c    game record, analysis cache, PGN read/write
src/coach.c   move classification, fact extraction, quips, hints, threats, LLM prompts
src/llm.c     backend selection; pipes to the chess_coach_llm helper (line protocol, timeouts, auto-restart)
src/ollama.c  Ollama backend: tiny HTTP client over POSIX sockets, JSON in/out, model auto-pick
src/ui.c      256-colour board, eval bar, coach panel, eval graph
src/main.c    menus, play loop, review mode
llm/chess_coach_llm.swift   Apple Foundation Models bridge
```

The coach's personality line comes from the LLM (or the quip pool); the line underneath it in blue is computed directly from the engine, so you can always trust it.

Move classification follows the same idea as chess.com and Lichess: each move is scored by how much it lowers your expected score (win %) compared with the engine's best move. Brilliant = a sound sacrifice that is also the best move. Great = the only move that keeps your position. Miss = failing to punish your opponent's mistake.

`make test` runs the move-generator perft suite.
