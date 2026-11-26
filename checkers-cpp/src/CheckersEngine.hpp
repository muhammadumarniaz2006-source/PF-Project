#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace checkers {

struct Pos {
    int r = -1;
    int c = -1;

    bool isValid() const { return r >= 0 && r < 8 && c >= 0 && c < 8; }
    bool isDark() const { return ((r + c) & 1) == 1; }
    bool operator==(const Pos& o) const { return r == o.r && c == o.c; }
    bool operator!=(const Pos& o) const { return !(*this == o); }
};

enum class Piece : uint8_t {
    Empty = 0,
    RedMan = 1,
    RedKing = 2,
    BlackMan = 3,
    BlackKing = 4
};

enum class Player : uint8_t {
    Red = 0,
    Black = 1
};

enum class GameResult : uint8_t {
    Ongoing = 0,
    RedWins = 1,
    BlackWins = 2,
    Draw = 3
};

inline Player opponentOf(Player p) {
    return (p == Player::Red) ? Player::Black : Player::Red;
}

inline bool isRed(Piece pc) {
    return pc == Piece::RedMan || pc == Piece::RedKing;
}

inline bool isBlack(Piece pc) {
    return pc == Piece::BlackMan || pc == Piece::BlackKing;
}

inline bool isKing(Piece pc) {
    return pc == Piece::RedKing || pc == Piece::BlackKing;
}

inline bool belongsTo(Piece pc, Player p) {
    return (p == Player::Red) ? isRed(pc) : isBlack(pc);
}

inline Piece promotePiece(Piece pc) {
    if (pc == Piece::RedMan) return Piece::RedKing;
    if (pc == Piece::BlackMan) return Piece::BlackKing;
    return pc;
}

struct Move {
    std::vector<Pos> path;      // [start, hop1, ..., end]
    std::vector<Pos> captured;  // Captured opponent coordinates in jump order
    bool promotes = false;

    bool isCapture() const { return !captured.empty(); }
    Pos start() const { return path.empty() ? Pos{} : path.front(); }
    Pos end() const { return path.empty() ? Pos{} : path.back(); }

    std::string toNotation() const;
};

std::string posToNotation(Pos p);

class CheckersBoard {
public:
    CheckersBoard();

    void reset();
    void clear();

    Piece at(int r, int c) const { return grid_[r][c]; }
    Piece at(Pos p) const { return grid_[p.r][p.c]; }
    void set(int r, int c, Piece pc) { grid_[r][c] = pc; }
    void set(Pos p, Piece pc) { grid_[p.r][p.c] = pc; }

    Player turn() const { return turn_; }
    void setTurn(Player p) { turn_ = p; }

    int noProgressPlies() const { return noProgressPlies_; }
    void setNoProgressPlies(int n) { noProgressPlies_ = n; }

    uint64_t hash() const;
    void recordCurrentHash();
    void clearHistory();
    int repetitionCount(uint64_t h) const;

    // Generates all legal moves for the current turn (mandatory capture enforced).
    std::vector<Move> getLegalMoves() const;

    // Applies a legal move, updates turn, promotion, counters, and hash history.
    void applyMove(const Move& m);

    // Evaluates game state (Ongoing, RedWins, BlackWins, Draw).
    GameResult getResult() const;

    // Piece counts
    int countPieces(Player p) const;
    int countKings(Player p) const;

    const std::array<std::array<Piece, 8>, 8>& grid() const { return grid_; }

private:
    std::array<std::array<Piece, 8>, 8> grid_{};
    Player turn_ = Player::Red;
    int noProgressPlies_ = 0;
    std::vector<uint64_t> history_;

    void generateCapturesFrom(Pos origin,
                              Pos cur,
                              Piece movingPiece,
                              std::vector<Pos>& path,
                              std::vector<Pos>& captured,
                              std::vector<Move>& out) const;
    void generateSimpleMovesFrom(Pos p, Piece pc, std::vector<Move>& out) const;
};

// High-level game session supporting interactive step-by-step multi-jumps and Undo.
struct MoveRecord {
    CheckersBoard boardBefore;
    Move move;
    std::string notation;
};

class GameSession {
public:
    GameSession();

    void reset();
    const CheckersBoard& board() const { return board_; }
    GameResult result() const { return result_; }

    // Interactive selection & step-by-step move execution for GUI
    bool isMidJump() const { return midJumpActive_; }
    Pos selectedPos() const { return selected_; }
    const std::vector<Pos>& validTargets() const { return validTargets_; }
    bool hasAnyMandatoryCapture() const;

    // Handles a human click on square p. Returns true if a full move was completed.
    bool handleSquareClick(Pos p, Move* completedMove = nullptr);

    // Directly applies a complete move (used by AI).
    void applyCompleteMove(const Move& m);

    bool canUndo() const { return !undoStack_.empty(); }
    // Undoes 1 ply (or 2 plies if requested, e.g., back to human turn in PvAI).
    bool undo(int plies = 1);

    const std::vector<MoveRecord>& history() const { return undoStack_; }
    const Move* lastMove() const {
        return undoStack_.empty() ? nullptr : &undoStack_.back().move;
    }

private:
    CheckersBoard board_;
    GameResult result_ = GameResult::Ongoing;
    std::vector<Move> legalMoves_;
    std::vector<MoveRecord> undoStack_;

    // Interactive multi-jump state
    bool midJumpActive_ = false;
    Pos selected_{};
    std::vector<Move> activeCandidates_;
    size_t stepIndex_ = 0;  // Current hop index in candidate.path
    std::vector<Pos> validTargets_;
    CheckersBoard preJumpBoard_;
    std::vector<Pos> midJumpCapturedSoFar_;

    void refreshLegalMoves();
    void clearSelection();
    void updateValidTargets();
};

}  // namespace checkers
