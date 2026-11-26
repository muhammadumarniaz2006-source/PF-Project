#include "AI.hpp"
#include "CheckersEngine.hpp"

#include <cassert>
#include <iostream>

using namespace checkers;

static void testInitialSetup() {
    CheckersBoard b;
    assert(b.turn() == Player::Red);
    assert(b.countPieces(Player::Red) == 12);
    assert(b.countPieces(Player::Black) == 12);
    assert(b.countKings(Player::Red) == 0);
    assert(b.countKings(Player::Black) == 0);

    auto moves = b.getLegalMoves();
    assert(moves.size() == 7);  // Standard opening has 7 legal moves for Red
    for (const auto& m : moves) {
        assert(!m.isCapture());
    }
    std::cout << "[PASS] testInitialSetup\n";
}

static void testMandatoryCapture() {
    CheckersBoard b;
    b.clear();
    b.set(4, 3, Piece::RedMan);
    b.set(3, 4, Piece::BlackMan);
    b.set(5, 0, Piece::RedMan);  // Has simple move to (4,1), must be disallowed
    b.setTurn(Player::Red);
    b.recordCurrentHash();

    auto moves = b.getLegalMoves();
    assert(moves.size() == 1);
    assert(moves[0].isCapture());
    assert(moves[0].start() == (Pos{4, 3}));
    assert(moves[0].end() == (Pos{2, 5}));
    assert(moves[0].captured.size() == 1);
    assert(moves[0].captured[0] == (Pos{3, 4}));
    std::cout << "[PASS] testMandatoryCapture\n";
}

static void testMultiJumpAndInteractiveStep() {
    GameSession session;
    // Set up a double-jump via custom board? Let's test CheckersBoard + GameSession
    CheckersBoard b;
    b.clear();
    b.set(5, 2, Piece::RedMan);
    b.set(4, 3, Piece::BlackMan);
    b.set(2, 5, Piece::BlackMan);
    b.setTurn(Player::Red);
    b.recordCurrentHash();

    auto moves = b.getLegalMoves();
    assert(moves.size() == 1);
    assert(moves[0].path.size() == 3);
    assert(moves[0].path[0] == (Pos{5, 2}));
    assert(moves[0].path[1] == (Pos{3, 4}));
    assert(moves[0].path[2] == (Pos{1, 6}));
    assert(moves[0].captured.size() == 2);

    b.applyMove(moves[0]);
    assert(b.at(5, 2) == Piece::Empty);
    assert(b.at(4, 3) == Piece::Empty);
    assert(b.at(2, 5) == Piece::Empty);
    assert(b.at(1, 6) == Piece::RedMan);
    assert(b.turn() == Player::Black);
    std::cout << "[PASS] testMultiJumpAndInteractiveStep\n";
}

static void testPromotionEndsTurnImmediately() {
    CheckersBoard b;
    b.clear();
    // Red man at (2, 1) jumps Black at (1, 2) to (0, 3) -> promotes and MUST stop
    // even though Black piece sits at (1, 4)
    b.set(2, 1, Piece::RedMan);
    b.set(1, 2, Piece::BlackMan);
    b.set(1, 4, Piece::BlackMan);
    b.setTurn(Player::Red);
    b.recordCurrentHash();

    auto moves = b.getLegalMoves();
    assert(moves.size() == 1);
    assert(moves[0].promotes == true);
    assert(moves[0].path.size() == 2);
    assert(moves[0].end() == (Pos{0, 3}));
    assert(moves[0].captured.size() == 1);

    b.applyMove(moves[0]);
    assert(b.at(0, 3) == Piece::RedKing);
    assert(b.at(1, 4) == Piece::BlackMan);  // Not captured on same turn
    assert(b.turn() == Player::Black);
    std::cout << "[PASS] testPromotionEndsTurnImmediately\n";
}

static void testKingLoopCaptureNoDoubleJumpSamePiece() {
    CheckersBoard b;
    b.clear();
    // Red king at (4, 3) surrounded by 4 Black men at (3,4), (1,4), (1,2), (3,2) -> wait:
    // Loop: (4,3) -> (2,5) [cap 3,4] -> (0,3) [cap 1,4] -> (2,1) [cap 1,2] -> (4,3) [cap 3,2]
    b.set(4, 3, Piece::RedKing);
    b.set(3, 4, Piece::BlackMan);
    b.set(1, 4, Piece::BlackMan);
    b.set(1, 2, Piece::BlackMan);
    b.set(3, 2, Piece::BlackMan);
    b.setTurn(Player::Red);
    b.recordCurrentHash();

    auto moves = b.getLegalMoves();
    assert(!moves.empty());
    bool found4Cap = false;
    for (const auto& m : moves) {
        if (m.captured.size() == 4 && m.end() == (Pos{4, 3})) {
            found4Cap = true;
        }
        assert(m.captured.size() <= 4);
    }
    assert(found4Cap);
    std::cout << "[PASS] testKingLoopCaptureNoDoubleJumpSamePiece\n";
}

static void testWinByNoMoves() {
    CheckersBoard b;
    b.clear();
    b.set(0, 1, Piece::BlackMan);  // Stuck? Black moves down: (1,0) and (1,2)
    b.set(1, 0, Piece::RedMan);
    b.set(1, 2, Piece::RedMan);
    // Block behind too so no captures possible
    b.set(2, 3, Piece::RedMan);
    b.setTurn(Player::Black);
    b.recordCurrentHash();

    assert(b.getLegalMoves().empty());
    assert(b.getResult() == GameResult::RedWins);
    std::cout << "[PASS] testWinByNoMoves\n";
}

static void testSessionClickAndUndo() {
    GameSession s;
    assert(s.handleSquareClick(Pos{5, 0}) == false);  // Select a3
    assert(s.selectedPos() == (Pos{5, 0}));
    assert(s.validTargets().size() == 1);
    assert(s.validTargets()[0] == (Pos{4, 1}));

    Move completed;
    assert(s.handleSquareClick(Pos{4, 1}, &completed) == true);
    assert(completed.toNotation() == "a3-b4");
    assert(s.board().turn() == Player::Black);
    assert(s.history().size() == 1);

    assert(s.undo(1) == true);
    assert(s.board().turn() == Player::Red);
    assert(s.board().at(5, 0) == Piece::RedMan);
    assert(s.board().at(4, 1) == Piece::Empty);
    assert(s.history().empty());
    std::cout << "[PASS] testSessionClickAndUndo\n";
}

static void testAIAllDifficulties() {
    CheckersAI ai;
    CheckersBoard b;
    for (Difficulty d : {Difficulty::Easy, Difficulty::Medium, Difficulty::Hard}) {
        AIResult res = ai.chooseMove(b, d);
        assert(res.hasMove);
        auto legal = b.getLegalMoves();
        bool isLegal = false;
        for (const auto& m : legal) {
            if (m.path == res.bestMove.path && m.captured == res.bestMove.captured) {
                isLegal = true;
                break;
            }
        }
        assert(isLegal);
        std::cout << "  AI diff=" << static_cast<int>(d) << " move=" << res.bestMove.toNotation()
                  << " depth=" << res.depthReached << " nodes=" << res.nodes << "\n";
    }

    // Tactical test: AI should take a winning capture
    CheckersBoard tact;
    tact.clear();
    tact.set(4, 3, Piece::BlackMan);
    tact.set(5, 4, Piece::RedMan);
    tact.setTurn(Player::Black);
    tact.recordCurrentHash();
    AIResult winMove = ai.chooseMove(tact, Difficulty::Hard);
    assert(winMove.hasMove);
    assert(winMove.bestMove.isCapture());
    tact.applyMove(winMove.bestMove);
    assert(tact.getResult() == GameResult::BlackWins);
    std::cout << "[PASS] testAIAllDifficulties\n";
}

int main() {
    testInitialSetup();
    testMandatoryCapture();
    testMultiJumpAndInteractiveStep();
    testPromotionEndsTurnImmediately();
    testKingLoopCaptureNoDoubleJumpSamePiece();
    testWinByNoMoves();
    testSessionClickAndUndo();
    testAIAllDifficulties();
    std::cout << "All Checkers tests passed!\n";
    return 0;
}
