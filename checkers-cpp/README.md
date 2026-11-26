# Checkers C++

A complete Standard American/English Checkers (8×8) desktop game written in C++17 using the native Windows Win32 & GDI+ API (zero external dependencies).

## Features
- **Complete Standard American Checkers Rules**
  - 8×8 dark-square setup (Red moves first)
  - Mandatory captures and step-by-step forced multi-jumps
  - King promotion on back rank (terminating a man's multi-jump turn as required by official rules)
  - Kings move and capture in all 4 diagonal directions
  - Win detection (no remaining pieces or no legal moves) & Draw detection (threefold repetition & 40-move no-progress rule)
- **Game Modes**
  - **Player vs AI**: Choose Easy, Medium, or Hard difficulty, and play as Red (1st) or Black (2nd)
  - **2 Players (Local)**: Pass-and-play on the same board
- **Minimax + Alpha-Beta AI**
  - Iterative deepening with transposition table, capture quiescence, move ordering, and endgame king-chase heuristic
  - Runs asynchronously on a background thread so the UI never freezes
- **Native Windows GUI**
  - Double-buffered anti-aliased GDI+ wooden board, 3D pieces, and gold King crowns
  - Legal move dots, mandatory-capture rings, last-move & hint highlights, scrollable move history
  - Undo move, Hint, Flip Board, and keyboard shortcuts (`N` New Game, `Z` Undo, `H` Hint, `F` Flip)

## Build & Run
Run `build.bat` or compile with MSYS2 MinGW `g++`:

```bat
build.bat
```

Then launch `build\checkers.exe`.
