#pragma once

#include "CheckersEngine.hpp"

#include <atomic>
#include <cstdint>

namespace checkers {

enum class Difficulty : uint8_t {
    Easy = 0,
    Medium = 1,
    Hard = 2
};

struct AIResult {
    Move bestMove;
    bool hasMove = false;
    int score = 0;
    int depthReached = 0;
    uint64_t nodes = 0;
};

class CheckersAI {
public:
    CheckersAI();

    AIResult chooseMove(const CheckersBoard& board,
                        Difficulty difficulty,
                        const std::atomic<bool>* cancelFlag = nullptr);

    static int evaluate(const CheckersBoard& board);

private:
    enum class TTFlag : uint8_t { Exact = 0, Lower = 1, Upper = 2 };

    struct TTEntry {
        uint64_t key = 0;
        int score = 0;
        int depth = -1;
        TTFlag flag = TTFlag::Exact;
        Pos bestStart{};
        Pos bestEnd{};
    };

    static constexpr size_t kTTSize = 1 << 16;  // 65,536 entries
    std::vector<TTEntry> tt_;

    void clearTT();
};

}  // namespace checkers
