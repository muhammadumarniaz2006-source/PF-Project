#include "CheckersEngine.hpp"

#include <algorithm>
#include <sstream>

namespace checkers {

namespace {

constexpr uint64_t splitmix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

struct ZobristTable {
    uint64_t pieceSquare[5][8][8]{};
    uint64_t blackTurn = 0;

    ZobristTable() {
        uint64_t seed = 0x123456789ABCDEF0ULL;
        for (int pc = 1; pc < 5; ++pc) {
            for (int r = 0; r < 8; ++r) {
                for (int c = 0; c < 8; ++c) {
                    seed = splitmix64(seed);
                    pieceSquare[pc][r][c] = seed;
                }
            }
        }
        blackTurn = splitmix64(seed);
    }
};

const ZobristTable& zobrist() {
    static const ZobristTable table;
    return table;
}

bool containsPos(const std::vector<Pos>& vec, Pos p) {
    return std::find(vec.begin(), vec.end(), p) != vec.end();
}

int promoRowFor(Player p) {
    return (p == Player::Red) ? 0 : 7;
}

}  // namespace

std::string posToNotation(Pos p) {
    if (!p.isValid()) return "??";
    char file = static_cast<char>('a' + p.c);
    char rank = static_cast<char>('8' - p.r);
    return std::string{file, rank};
}

std::string Move::toNotation() const {
    if (path.empty()) return "";
    std::ostringstream oss;
    const char sep = isCapture() ? 'x' : '-';
    for (size_t i = 0; i < path.size(); ++i) {
        if (i > 0) oss << sep;
        oss << posToNotation(path[i]);
    }
    if (promotes) oss << "(K)";
    return oss.str();
}

CheckersBoard::CheckersBoard() {
    reset();
}

void CheckersBoard::clear() {
    for (auto& row : grid_) {
        row.fill(Piece::Empty);
    }
    turn_ = Player::Red;
    noProgressPlies_ = 0;
    history_.clear();
}

void CheckersBoard::reset() {
    clear();
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            if (!Pos{r, c}.isDark()) continue;
            if (r < 3) {
                grid_[r][c] = Piece::BlackMan;
            } else if (r > 4) {
                grid_[r][c] = Piece::RedMan;
            }
        }
    }
    turn_ = Player::Red;
    noProgressPlies_ = 0;
    recordCurrentHash();
}

uint64_t CheckersBoard::hash() const {
    const auto& z = zobrist();
    uint64_t h = 0;
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            int idx = static_cast<int>(grid_[r][c]);
            if (idx != 0) {
                h ^= z.pieceSquare[idx][r][c];
            }
        }
    }
    if (turn_ == Player::Black) {
        h ^= z.blackTurn;
    }
    return h;
}

void CheckersBoard::recordCurrentHash() {
    history_.push_back(hash());
}

void CheckersBoard::clearHistory() {
    history_.clear();
}

int CheckersBoard::repetitionCount(uint64_t h) const {
    return static_cast<int>(std::count(history_.begin(), history_.end(), h));
}

void CheckersBoard::generateCapturesFrom(Pos origin,
                                         Pos cur,
                                         Piece movingPiece,
                                         std::vector<Pos>& path,
                                         std::vector<Pos>& captured,
                                         std::vector<Move>& out) const {
    static constexpr int drs[4] = {-1, -1, 1, 1};
    static constexpr int dcs[4] = {-1, 1, -1, 1};

    const Player owner = isRed(movingPiece) ? Player::Red : Player::Black;
    const bool king = isKing(movingPiece);
    const int forwardDr = (owner == Player::Red) ? -1 : 1;

    bool foundContinuation = false;

    for (int i = 0; i < 4; ++i) {
        const int dr = drs[i];
        const int dc = dcs[i];
        if (!king && dr != forwardDr) continue;

        Pos mid{cur.r + dr, cur.c + dc};
        Pos land{cur.r + 2 * dr, cur.c + 2 * dc};
        if (!land.isValid()) continue;

        Piece midPc = grid_[mid.r][mid.c];
        if (midPc == Piece::Empty || belongsTo(midPc, owner)) continue;
        if (containsPos(captured, mid)) continue;

        // Landing square must be empty (or the origin square vacated by the moving piece)
        Piece landPc = grid_[land.r][land.c];
        if (landPc != Piece::Empty && land != origin) continue;

        foundContinuation = true;
        path.push_back(land);
        captured.push_back(mid);

        // Standard American Checkers: reaching the king row as a man promotes and ends the turn immediately
        if (!king && land.r == promoRowFor(owner)) {
            Move m;
            m.path = path;
            m.captured = captured;
            m.promotes = true;
            out.push_back(std::move(m));
        } else {
            generateCapturesFrom(origin, land, movingPiece, path, captured, out);
        }

        captured.pop_back();
        path.pop_back();
    }

    if (!foundContinuation && !captured.empty()) {
        Move m;
        m.path = path;
        m.captured = captured;
        m.promotes = false;
        out.push_back(std::move(m));
    }
}

void CheckersBoard::generateSimpleMovesFrom(Pos p, Piece pc, std::vector<Move>& out) const {
    static constexpr int drs[4] = {-1, -1, 1, 1};
    static constexpr int dcs[4] = {-1, 1, -1, 1};

    const Player owner = isRed(pc) ? Player::Red : Player::Black;
    const bool king = isKing(pc);
    const int forwardDr = (owner == Player::Red) ? -1 : 1;

    for (int i = 0; i < 4; ++i) {
        const int dr = drs[i];
        const int dc = dcs[i];
        if (!king && dr != forwardDr) continue;

        Pos dst{p.r + dr, p.c + dc};
        if (!dst.isValid()) continue;
        if (grid_[dst.r][dst.c] != Piece::Empty) continue;

        Move m;
        m.path = {p, dst};
        m.promotes = (!king && dst.r == promoRowFor(owner));
        out.push_back(std::move(m));
    }
}

std::vector<Move> CheckersBoard::getLegalMoves() const {
    std::vector<Move> captures;
    std::vector<Pos> path;
    std::vector<Pos> captured;

    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            Piece pc = grid_[r][c];
            if (!belongsTo(pc, turn_)) continue;
            Pos start{r, c};
            path.clear();
            captured.clear();
            path.push_back(start);
            generateCapturesFrom(start, start, pc, path, captured, captures);
        }
    }

    // Mandatory capture rule
    if (!captures.empty()) {
        return captures;
    }

    std::vector<Move> simpleMoves;
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            Piece pc = grid_[r][c];
            if (!belongsTo(pc, turn_)) continue;
            generateSimpleMovesFrom(Pos{r, c}, pc, simpleMoves);
        }
    }
    return simpleMoves;
}

void CheckersBoard::applyMove(const Move& m) {
    Pos src = m.start();
    Pos dst = m.end();
    Piece pc = grid_[src.r][src.c];
    bool wasMan = !isKing(pc);

    grid_[src.r][src.c] = Piece::Empty;
    for (const Pos& cap : m.captured) {
        grid_[cap.r][cap.c] = Piece::Empty;
    }

    if (m.promotes) {
        pc = promotePiece(pc);
    }
    grid_[dst.r][dst.c] = pc;

    if (m.isCapture() || wasMan) {
        noProgressPlies_ = 0;
    } else {
        ++noProgressPlies_;
    }

    turn_ = opponentOf(turn_);
    recordCurrentHash();
}

GameResult CheckersBoard::getResult() const {
    if (countPieces(Player::Red) == 0) return GameResult::BlackWins;
    if (countPieces(Player::Black) == 0) return GameResult::RedWins;

    if (getLegalMoves().empty()) {
        return (turn_ == Player::Red) ? GameResult::BlackWins : GameResult::RedWins;
    }

    if (noProgressPlies_ >= 80) {
        return GameResult::Draw;
    }

    if (!history_.empty() && repetitionCount(history_.back()) >= 3) {
        return GameResult::Draw;
    }

    return GameResult::Ongoing;
}

int CheckersBoard::countPieces(Player p) const {
    int count = 0;
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            if (belongsTo(grid_[r][c], p)) ++count;
        }
    }
    return count;
}

int CheckersBoard::countKings(Player p) const {
    int count = 0;
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            Piece pc = grid_[r][c];
            if (belongsTo(pc, p) && isKing(pc)) ++count;
        }
    }
    return count;
}

// ---------------- GameSession ----------------

GameSession::GameSession() {
    reset();
}

void GameSession::reset() {
    board_.reset();
    undoStack_.clear();
    clearSelection();
    refreshLegalMoves();
    result_ = board_.getResult();
}

void GameSession::refreshLegalMoves() {
    legalMoves_ = board_.getLegalMoves();
}

bool GameSession::hasAnyMandatoryCapture() const {
    return !legalMoves_.empty() && legalMoves_.front().isCapture();
}

void GameSession::clearSelection() {
    midJumpActive_ = false;
    selected_ = Pos{};
    activeCandidates_.clear();
    stepIndex_ = 0;
    validTargets_.clear();
    midJumpCapturedSoFar_.clear();
}

void GameSession::updateValidTargets() {
    validTargets_.clear();
    for (const Move& m : activeCandidates_) {
        if (stepIndex_ < m.path.size()) {
            Pos nxt = m.path[stepIndex_];
            if (!containsPos(validTargets_, nxt)) {
                validTargets_.push_back(nxt);
            }
        }
    }
}

bool GameSession::handleSquareClick(Pos p, Move* completedMove) {
    if (result_ != GameResult::Ongoing || !p.isValid()) return false;

    // 1. Check if clicked square is a valid next destination for current selection
    if (selected_.isValid() && containsPos(validTargets_, p)) {
        if (!midJumpActive_) {
            preJumpBoard_ = board_;
        }

        std::vector<Move> filtered;
        for (const Move& m : activeCandidates_) {
            if (stepIndex_ < m.path.size() && m.path[stepIndex_] == p) {
                filtered.push_back(m);
            }
        }
        activeCandidates_ = std::move(filtered);

        if (activeCandidates_.empty()) {
            clearSelection();
            return false;
        }

        // Check if move is complete (no further hops in remaining candidates)
        if (stepIndex_ + 1 == activeCandidates_.front().path.size()) {
            Move chosen = activeCandidates_.front();
            board_ = preJumpBoard_;
            applyCompleteMove(chosen);
            if (completedMove) *completedMove = chosen;
            return true;
        }

        // Otherwise, advance mid-jump visually on board_
        midJumpActive_ = true;
        Pos prevPos = activeCandidates_.front().path[stepIndex_ - 1];
        Pos capPos = activeCandidates_.front().captured[stepIndex_ - 1];
        Piece movingPc = board_.at(prevPos);
        board_.set(prevPos, Piece::Empty);
        board_.set(capPos, Piece::Empty);
        board_.set(p, movingPc);

        selected_ = p;
        ++stepIndex_;
        updateValidTargets();
        return false;
    }

    // 2. During a forced multi-jump, player cannot switch pieces
    if (midJumpActive_) {
        return false;
    }

    // 3. Clicking the already-selected square deselects it
    if (selected_ == p) {
        clearSelection();
        return false;
    }

    // 4. Select a piece belonging to the current player that has legal moves
    Piece pc = board_.at(p);
    if (belongsTo(pc, board_.turn())) {
        std::vector<Move> candidates;
        for (const Move& m : legalMoves_) {
            if (m.start() == p) {
                candidates.push_back(m);
            }
        }
        if (!candidates.empty()) {
            selected_ = p;
            activeCandidates_ = std::move(candidates);
            stepIndex_ = 1;
            updateValidTargets();
            return false;
        }
    }

    // 5. Clicking empty/invalid square clears selection
    clearSelection();
    return false;
}

void GameSession::applyCompleteMove(const Move& m) {
    MoveRecord rec;
    rec.boardBefore = board_;
    rec.move = m;
    rec.notation = m.toNotation();
    undoStack_.push_back(std::move(rec));

    board_.applyMove(m);
    clearSelection();
    refreshLegalMoves();
    result_ = board_.getResult();
}

bool GameSession::undo(int plies) {
    if (midJumpActive_) {
        board_ = preJumpBoard_;
        clearSelection();
        refreshLegalMoves();
        result_ = board_.getResult();
        return true;
    }

    if (undoStack_.empty() || plies <= 0) return false;

    int undone = 0;
    while (undone < plies && !undoStack_.empty()) {
        board_ = undoStack_.back().boardBefore;
        undoStack_.pop_back();
        ++undone;
    }

    clearSelection();
    refreshLegalMoves();
    result_ = board_.getResult();
    return undone > 0;
}

}  // namespace checkers
