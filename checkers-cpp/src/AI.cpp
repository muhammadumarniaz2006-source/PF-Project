#include "AI.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <random>

namespace checkers {

namespace {

constexpr int kInf = 1000000;
constexpr int kWinScore = 100000;

int manhattan(Pos a, Pos b) {
    return std::abs(a.r - b.r) + std::abs(a.c - b.c);
}

int scoreMoveHeuristic(const Move& m, Pos ttStart, Pos ttEnd) {
    if (m.start() == ttStart && m.end() == ttEnd) {
        return 100000;
    }
    int score = 0;
    if (m.isCapture()) {
        score += 10000 + static_cast<int>(m.captured.size()) * 500;
    }
    if (m.promotes) {
        score += 2000;
    }
    // Prefer central destination squares
    Pos dst = m.end();
    if (dst.r >= 2 && dst.r <= 5 && dst.c >= 2 && dst.c <= 5) {
        score += 40;
    }
    return score;
}

}  // namespace

CheckersAI::CheckersAI() : tt_(kTTSize) {}

void CheckersAI::clearTT() {
    std::fill(tt_.begin(), tt_.end(), TTEntry{});
}

int CheckersAI::evaluate(const CheckersBoard& board) {
    int redScore = 0;
    int blackScore = 0;

    int redMen = 0, redKings = 0;
    int blackMen = 0, blackKings = 0;

    std::vector<Pos> redPositions;
    std::vector<Pos> blackPositions;
    redPositions.reserve(12);
    blackPositions.reserve(12);

    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            Piece pc = board.at(r, c);
            if (pc == Piece::Empty) continue;

            const bool inCenter4 = (r >= 2 && r <= 5 && c >= 2 && c <= 5);
            const bool inCenter2 = (r >= 3 && r <= 4 && c >= 3 && c <= 4);
            const bool onEdge = (c == 0 || c == 7);

            switch (pc) {
                case Piece::RedMan: {
                    ++redMen;
                    redPositions.push_back(Pos{r, c});
                    int val = 100;
                    val += (7 - r) * 4;  // Advancement toward row 0
                    if (inCenter4) val += 8;
                    if (inCenter2) val += 6;
                    if (r == 7) val += 10;  // Back-row guard
                    if (onEdge) val += 4;
                    redScore += val;
                    break;
                }
                case Piece::RedKing: {
                    ++redKings;
                    redPositions.push_back(Pos{r, c});
                    int val = 185;
                    if (inCenter4) val += 14;
                    if (inCenter2) val += 8;
                    redScore += val;
                    break;
                }
                case Piece::BlackMan: {
                    ++blackMen;
                    blackPositions.push_back(Pos{r, c});
                    int val = 100;
                    val += r * 4;  // Advancement toward row 7
                    if (inCenter4) val += 8;
                    if (inCenter2) val += 6;
                    if (r == 0) val += 10;  // Back-row guard
                    if (onEdge) val += 4;
                    blackScore += val;
                    break;
                }
                case Piece::BlackKing: {
                    ++blackKings;
                    blackPositions.push_back(Pos{r, c});
                    int val = 185;
                    if (inCenter4) val += 14;
                    if (inCenter2) val += 8;
                    blackScore += val;
                    break;
                }
                default:
                    break;
            }
        }
    }

    if (redMen + redKings == 0) {
        return (board.turn() == Player::Red) ? -kWinScore : kWinScore;
    }
    if (blackMen + blackKings == 0) {
        return (board.turn() == Player::Black) ? -kWinScore : kWinScore;
    }

    int eval = redScore - blackScore;

    // Endgame chase heuristic: encourage winning side to close distance to opponent pieces
    int totalPieces = redMen + redKings + blackMen + blackKings;
    if (totalPieces <= 6 && std::abs(eval) >= 120) {
        int distSum = 0;
        for (const Pos& rp : redPositions) {
            for (const Pos& bp : blackPositions) {
                distSum += manhattan(rp, bp);
            }
        }
        int avgFactor = distSum * 2;
        if (eval > 0) {
            eval -= avgFactor;  // Red wants smaller distance
        } else {
            eval += avgFactor;  // Black wants smaller distance
        }
    }

    return (board.turn() == Player::Red) ? eval : -eval;
}

AIResult CheckersAI::chooseMove(const CheckersBoard& board,
                                Difficulty difficulty,
                                const std::atomic<bool>* cancelFlag) {
    AIResult out;
    std::vector<Move> rootMoves = board.getLegalMoves();
    if (rootMoves.empty()) {
        return out;
    }
    if (rootMoves.size() == 1) {
        out.bestMove = rootMoves.front();
        out.hasMove = true;
        out.depthReached = 1;
        out.nodes = 1;
        return out;
    }

    int maxDepth = 5;
    int timeBudgetMs = 400;
    switch (difficulty) {
        case Difficulty::Easy:
            maxDepth = 2;
            timeBudgetMs = 150;
            break;
        case Difficulty::Medium:
            maxDepth = 5;
            timeBudgetMs = 450;
            break;
        case Difficulty::Hard:
            maxDepth = 10;
            timeBudgetMs = 950;
            break;
    }

    clearTT();

    const auto startTime = std::chrono::steady_clock::now();
    bool timeUp = false;
    uint64_t totalNodes = 0;

    auto checkStop = [&]() -> bool {
        if (timeUp) return true;
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
            timeUp = true;
            return true;
        }
        if ((totalNodes & 1023ULL) == 0) {
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now() - startTime)
                               .count();
            if (elapsed >= timeBudgetMs) {
                timeUp = true;
                return true;
            }
        }
        return false;
    };

    auto negamax = [&](auto& self,
                       const CheckersBoard& b,
                       int depth,
                       int ply,
                       int alpha,
                       int beta) -> int {
        ++totalNodes;
        if (checkStop()) return 0;

        if (b.noProgressPlies() >= 80) {
            return 0;
        }
        uint64_t key = b.hash();
        if (ply > 0 && b.repetitionCount(key) >= 3) {
            return 0;
        }

        const int origAlpha = alpha;
        TTEntry& entry = tt_[key & (kTTSize - 1)];
        Pos ttStart{};
        Pos ttEnd{};
        if (entry.key == key && entry.depth >= 0) {
            ttStart = entry.bestStart;
            ttEnd = entry.bestEnd;
            if (entry.depth >= depth) {
                if (entry.flag == TTFlag::Exact) {
                    return entry.score;
                } else if (entry.flag == TTFlag::Lower) {
                    alpha = std::max(alpha, entry.score);
                } else if (entry.flag == TTFlag::Upper) {
                    beta = std::min(beta, entry.score);
                }
                if (alpha >= beta) {
                    return entry.score;
                }
            }
        }

        std::vector<Move> moves = b.getLegalMoves();
        if (moves.empty()) {
            return -kWinScore + ply;
        }

        // Extend 1 ply if forced capture at leaf (simple quiescence for captures)
        if (depth <= 0) {
            if (!moves.front().isCapture() || ply >= 18) {
                return evaluate(b);
            }
            depth = 1;
        }

        std::sort(moves.begin(), moves.end(), [&](const Move& a, const Move& c) {
            return scoreMoveHeuristic(a, ttStart, ttEnd) > scoreMoveHeuristic(c, ttStart, ttEnd);
        });

        int bestScore = -kInf;
        Move bestMove = moves.front();

        for (const Move& m : moves) {
            CheckersBoard next = b;
            next.applyMove(m);
            int score = -self(self, next, depth - 1, ply + 1, -beta, -alpha);
            if (timeUp) return 0;

            if (score > bestScore) {
                bestScore = score;
                bestMove = m;
            }
            alpha = std::max(alpha, score);
            if (alpha >= beta) {
                break;
            }
        }

        TTFlag flag = TTFlag::Exact;
        if (bestScore <= origAlpha) {
            flag = TTFlag::Upper;
        } else if (bestScore >= beta) {
            flag = TTFlag::Lower;
        }
        if (entry.key != key || depth >= entry.depth) {
            entry.key = key;
            entry.score = bestScore;
            entry.depth = depth;
            entry.flag = flag;
            entry.bestStart = bestMove.start();
            entry.bestEnd = bestMove.end();
        }

        return bestScore;
    };

    // Random generator for Easy noise / tie-breaking
    std::mt19937 rng(static_cast<uint32_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count()));

    Move completedBest = rootMoves.front();
    int completedScore = 0;
    int completedDepth = 0;

    for (int depth = 1; depth <= maxDepth; ++depth) {
        uint64_t rootKey = board.hash();
        const TTEntry& rootEntry = tt_[rootKey & (kTTSize - 1)];
        Pos ttStart = (rootEntry.key == rootKey) ? rootEntry.bestStart : Pos{};
        Pos ttEnd = (rootEntry.key == rootKey) ? rootEntry.bestEnd : Pos{};

        std::sort(rootMoves.begin(), rootMoves.end(), [&](const Move& a, const Move& c) {
            return scoreMoveHeuristic(a, ttStart, ttEnd) > scoreMoveHeuristic(c, ttStart, ttEnd);
        });

        int alpha = -kInf;
        int beta = kInf;
        int bestScoreThisIter = -kInf;
        std::vector<std::pair<Move, int>> scoredMoves;
        scoredMoves.reserve(rootMoves.size());

        for (const Move& m : rootMoves) {
            CheckersBoard next = board;
            next.applyMove(m);
            int score = -negamax(negamax, next, depth - 1, 1, -beta, -alpha);
            if (timeUp) break;

            scoredMoves.emplace_back(m, score);
            if (score > bestScoreThisIter) {
                bestScoreThisIter = score;
            }
            alpha = std::max(alpha, score);
        }

        if (timeUp) break;

        if (!scoredMoves.empty()) {
            // On Easy, add mild randomness (+/- 20 cp) so play is varied and approachable
            if (difficulty == Difficulty::Easy && depth == maxDepth) {
                std::uniform_int_distribution<int> jitter(-20, 20);
                for (auto& sm : scoredMoves) {
                    sm.second += jitter(rng);
                }
            }

            int topScore = std::numeric_limits<int>::min();
            for (const auto& sm : scoredMoves) {
                topScore = std::max(topScore, sm.second);
            }

            std::vector<Move> tiedBest;
            for (const auto& sm : scoredMoves) {
                if (sm.second == topScore) {
                    tiedBest.push_back(sm.first);
                }
            }
            std::uniform_int_distribution<size_t> pick(0, tiedBest.size() - 1);
            completedBest = tiedBest[pick(rng)];
            completedScore = bestScoreThisIter;
            completedDepth = depth;

            // Update TT for root so next iteration orders best move first
            TTEntry& re = tt_[rootKey & (kTTSize - 1)];
            re.key = rootKey;
            re.score = bestScoreThisIter;
            re.depth = depth;
            re.flag = TTFlag::Exact;
            re.bestStart = completedBest.start();
            re.bestEnd = completedBest.end();
        }

        // Stop early if forced mate found
        if (std::abs(completedScore) >= kWinScore - 50) {
            break;
        }
    }

    out.bestMove = completedBest;
    out.hasMove = true;
    out.score = completedScore;
    out.depthReached = completedDepth;
    out.nodes = totalNodes;
    return out;
}

}  // namespace checkers
