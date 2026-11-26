#include "AI.hpp"
#include "CheckersEngine.hpp"

#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr UINT WM_AI_MOVE_READY = WM_APP + 1;
constexpr UINT WM_HINT_READY = WM_APP + 2;

enum class GameMode {
    PlayerVsAI = 0,
    TwoPlayers = 1
};

enum class ButtonId {
    None = 0,
    ModePvAI,
    ModePvP,
    DiffEasy,
    DiffMedium,
    DiffHard,
    SideRed,
    SideBlack,
    NewGame,
    Undo,
    Hint,
    FlipBoard
};

struct UiButton {
    ButtonId id = ButtonId::None;
    Gdiplus::RectF rect{};
    std::wstring label;
    bool active = false;
    bool enabled = true;
};

struct AiTaskOutput {
    checkers::AIResult result;
    uint64_t generation = 0;
};

std::wstring toWide(const std::string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &out[0], len);
    return out;
}

class CheckersWindow {
public:
    explicit CheckersWindow(HINSTANCE hInst) : hInst_(hInst) {}
    ~CheckersWindow() { stopWorkerThread(); }

    bool create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
        wc.lpfnWndProc = &CheckersWindow::wndProc;
        wc.hInstance = hInst_;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = L"CheckersCppWinClass";
        if (!RegisterClassExW(&wc)) return false;

        RECT desired{0, 0, 1020, 720};
        AdjustWindowRectEx(&desired, WS_OVERLAPPEDWINDOW, FALSE, 0);

        hwnd_ = CreateWindowExW(
            0,
            wc.lpszClassName,
            L"Checkers C++  —  Standard American Checkers",
            WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            desired.right - desired.left,
            desired.bottom - desired.top,
            nullptr,
            nullptr,
            hInst_,
            this);

        if (!hwnd_) return false;

        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
        return true;
    }

    int runMessageLoop() {
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return static_cast<int>(msg.wParam);
    }

private:
    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;

    checkers::GameSession session_;
    checkers::CheckersAI ai_;

    GameMode mode_ = GameMode::PlayerVsAI;
    checkers::Difficulty difficulty_ = checkers::Difficulty::Medium;
    checkers::Player humanSide_ = checkers::Player::Red;
    bool boardFlipped_ = false;

    // Hint display
    bool hasHint_ = false;
    checkers::Move hintMove_{};

    // UI state
    int clientW_ = 1020;
    int clientH_ = 720;
    Gdiplus::RectF boardRect_{};
    float squareSize_ = 72.0f;
    Gdiplus::RectF historyRect_{};
    std::vector<UiButton> buttons_;
    ButtonId hoveredButton_ = ButtonId::None;
    checkers::Pos hoveredSquare_{};
    int historyScrollOffset_ = 0;

    // Background AI worker
    std::thread worker_;
    std::atomic<bool> cancelFlag_{false};
    bool aiThinking_ = false;
    bool hintThinking_ = false;
    uint64_t generation_ = 0;

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        CheckersWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = static_cast<CheckersWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<CheckersWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        if (self) {
            return self->handleMessage(msg, wp, lp);
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    LRESULT handleMessage(UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_CREATE:
                updateLayout();
                maybeTriggerAI();
                return 0;

            case WM_GETMINMAXINFO: {
                auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
                mmi->ptMinTrackSize.x = 860;
                mmi->ptMinTrackSize.y = 620;
                return 0;
            }

            case WM_SIZE:
                clientW_ = LOWORD(lp);
                clientH_ = HIWORD(lp);
                updateLayout();
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;

            case WM_ERASEBKGND:
                return 1;

            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC hdc = BeginPaint(hwnd_, &ps);
                render(hdc);
                EndPaint(hwnd_, &ps);
                return 0;
            }

            case WM_MOUSEMOVE: {
                int x = GET_X_LPARAM(lp);
                int y = GET_Y_LPARAM(lp);
                onMouseMove(static_cast<float>(x), static_cast<float>(y));
                return 0;
            }

            case WM_LBUTTONDOWN: {
                int x = GET_X_LPARAM(lp);
                int y = GET_Y_LPARAM(lp);
                onLeftClick(static_cast<float>(x), static_cast<float>(y));
                return 0;
            }

            case WM_MOUSEWHEEL: {
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                onMouseWheel(delta);
                return 0;
            }

            case WM_KEYDOWN:
                onKeyDown(static_cast<UINT>(wp));
                return 0;

            case WM_AI_MOVE_READY: {
                std::unique_ptr<AiTaskOutput> out(reinterpret_cast<AiTaskOutput*>(lp));
                if (out && out->generation == generation_) {
                    aiThinking_ = false;
                    if (out->result.hasMove && session_.result() == checkers::GameResult::Ongoing &&
                        isAITurn()) {
                        session_.applyCompleteMove(out->result.bestMove);
                        hasHint_ = false;
                        scrollHistoryToBottom();
                    }
                    updateLayout();
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
                return 0;
            }

            case WM_HINT_READY: {
                std::unique_ptr<AiTaskOutput> out(reinterpret_cast<AiTaskOutput*>(lp));
                if (out && out->generation == generation_) {
                    hintThinking_ = false;
                    if (out->result.hasMove && session_.result() == checkers::GameResult::Ongoing &&
                        !isAITurn()) {
                        hintMove_ = out->result.bestMove;
                        hasHint_ = true;
                    }
                    updateLayout();
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
                return 0;
            }

            case WM_DESTROY:
                stopWorkerThread();
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(hwnd_, msg, wp, lp);
    }

    void stopWorkerThread() {
        cancelFlag_.store(true, std::memory_order_relaxed);
        ++generation_;
        if (worker_.joinable()) {
            worker_.join();
        }
        aiThinking_ = false;
        hintThinking_ = false;
    }

    bool isAITurn() const {
        return mode_ == GameMode::PlayerVsAI &&
               session_.result() == checkers::GameResult::Ongoing &&
               session_.board().turn() != humanSide_;
    }

    void maybeTriggerAI() {
        if (!isAITurn()) return;
        stopWorkerThread();
        cancelFlag_.store(false, std::memory_order_relaxed);
        aiThinking_ = true;
        uint64_t gen = ++generation_;
        checkers::CheckersBoard snapshot = session_.board();
        checkers::Difficulty diff = difficulty_;

        worker_ = std::thread([this, snapshot, diff, gen]() {
            checkers::AIResult res = ai_.chooseMove(snapshot, diff, &cancelFlag_);
            if (!cancelFlag_.load(std::memory_order_relaxed)) {
                auto* payload = new AiTaskOutput{res, gen};
                PostMessageW(hwnd_, WM_AI_MOVE_READY, 0, reinterpret_cast<LPARAM>(payload));
            }
        });
        updateLayout();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void requestHint() {
        if (isAITurn() || aiThinking_ || hintThinking_) return;
        if (session_.result() != checkers::GameResult::Ongoing) return;

        stopWorkerThread();
        cancelFlag_.store(false, std::memory_order_relaxed);
        hintThinking_ = true;
        uint64_t gen = ++generation_;
        checkers::CheckersBoard snapshot = session_.board();

        worker_ = std::thread([this, snapshot, gen]() {
            checkers::AIResult res =
                ai_.chooseMove(snapshot, checkers::Difficulty::Medium, &cancelFlag_);
            if (!cancelFlag_.load(std::memory_order_relaxed)) {
                auto* payload = new AiTaskOutput{res, gen};
                PostMessageW(hwnd_, WM_HINT_READY, 0, reinterpret_cast<LPARAM>(payload));
            }
        });
        updateLayout();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void startNewGame() {
        stopWorkerThread();
        session_.reset();
        hasHint_ = false;
        historyScrollOffset_ = 0;
        updateLayout();
        InvalidateRect(hwnd_, nullptr, FALSE);
        maybeTriggerAI();
    }

    void undoMove() {
        if (aiThinking_ || hintThinking_) return;
        hasHint_ = false;
        if (session_.isMidJump()) {
            session_.undo(1);
        } else if (mode_ == GameMode::PlayerVsAI) {
            // Undo back to human's previous turn
            if (session_.board().turn() == humanSide_) {
                if (session_.history().size() >= 2) {
                    session_.undo(2);
                } else {
                    session_.undo(1);
                }
            } else {
                session_.undo(1);
            }
        } else {
            session_.undo(1);
        }
        scrollHistoryToBottom();
        updateLayout();
        InvalidateRect(hwnd_, nullptr, FALSE);
        maybeTriggerAI();
    }

    void scrollHistoryToBottom() {
        int total = static_cast<int>(session_.history().size());
        int visible = std::max(1, static_cast<int>(historyRect_.Height / 22.0f));
        historyScrollOffset_ = std::max(0, total - visible);
    }

    checkers::Pos boardSquareAt(float x, float y) const {
        if (!boardRect_.Contains(x, y)) return checkers::Pos{};
        int vc = static_cast<int>((x - boardRect_.X) / squareSize_);
        int vr = static_cast<int>((y - boardRect_.Y) / squareSize_);
        if (vc < 0 || vc >= 8 || vr < 0 || vr >= 8) return checkers::Pos{};
        int r = boardFlipped_ ? (7 - vr) : vr;
        int c = boardFlipped_ ? (7 - vc) : vc;
        return checkers::Pos{r, c};
    }

    Gdiplus::RectF squareToRect(checkers::Pos p) const {
        int vr = boardFlipped_ ? (7 - p.r) : p.r;
        int vc = boardFlipped_ ? (7 - p.c) : p.c;
        return Gdiplus::RectF(
            boardRect_.X + vc * squareSize_,
            boardRect_.Y + vr * squareSize_,
            squareSize_,
            squareSize_);
    }

    void updateLayout() {
        const float pad = 24.0f;
        const float panelW = 310.0f;
        const float availW = std::max(300.0f, static_cast<float>(clientW_) - panelW - pad * 3.0f);
        const float availH = std::max(300.0f, static_cast<float>(clientH_) - pad * 2.0f - 28.0f);
        const float boardSide = std::floor(std::min(availW, availH) / 8.0f) * 8.0f;

        squareSize_ = boardSide / 8.0f;
        float boardX = pad + (availW - boardSide) * 0.5f + 10.0f;
        float boardY = pad + (availH - boardSide) * 0.5f;
        boardRect_ = Gdiplus::RectF(boardX, boardY, boardSide, boardSide);

        float px = static_cast<float>(clientW_) - panelW - pad;
        float py = pad;

        buttons_.clear();
        const float btnH = 32.0f;
        const float gap = 8.0f;

        // Status card occupies py .. py + 118
        float y = py + 130.0f;

        // Mode row (2 buttons)
        float halfW = (panelW - gap) * 0.5f;
        buttons_.push_back({ButtonId::ModePvAI, {px, y, halfW, btnH}, L"Player vs AI",
                            mode_ == GameMode::PlayerVsAI, true});
        buttons_.push_back({ButtonId::ModePvP, {px + halfW + gap, y, halfW, btnH}, L"2 Players",
                            mode_ == GameMode::TwoPlayers, true});
        y += btnH + 14.0f;

        // Difficulty row (3 buttons)
        float thirdW = (panelW - gap * 2.0f) / 3.0f;
        bool pvAi = (mode_ == GameMode::PlayerVsAI);
        buttons_.push_back({ButtonId::DiffEasy, {px, y, thirdW, btnH}, L"Easy",
                            difficulty_ == checkers::Difficulty::Easy, pvAi});
        buttons_.push_back({ButtonId::DiffMedium, {px + thirdW + gap, y, thirdW, btnH}, L"Medium",
                            difficulty_ == checkers::Difficulty::Medium, pvAi});
        buttons_.push_back({ButtonId::DiffHard, {px + (thirdW + gap) * 2.0f, y, thirdW, btnH},
                            L"Hard", difficulty_ == checkers::Difficulty::Hard, pvAi});
        y += btnH + 14.0f;

        // Play As row (2 buttons)
        buttons_.push_back({ButtonId::SideRed, {px, y, halfW, btnH}, L"Play Red (1st)",
                            humanSide_ == checkers::Player::Red, pvAi});
        buttons_.push_back({ButtonId::SideBlack, {px + halfW + gap, y, halfW, btnH},
                            L"Play Black (2nd)", humanSide_ == checkers::Player::Black, pvAi});
        y += btnH + 16.0f;

        // Action buttons (2x2 grid)
        buttons_.push_back(
            {ButtonId::NewGame, {px, y, halfW, btnH + 2.0f}, L"New Game", false, true});
        buttons_.push_back({ButtonId::Undo,
                            {px + halfW + gap, y, halfW, btnH + 2.0f},
                            L"Undo",
                            false,
                            (session_.canUndo() || session_.isMidJump()) && !aiThinking_ &&
                                !hintThinking_});
        y += btnH + 2.0f + gap;

        buttons_.push_back({ButtonId::Hint,
                            {px, y, halfW, btnH + 2.0f},
                            hintThinking_ ? L"Thinking..." : L"Hint",
                            hasHint_,
                            !isAITurn() && !aiThinking_ && !hintThinking_ &&
                                session_.result() == checkers::GameResult::Ongoing});
        buttons_.push_back({ButtonId::FlipBoard,
                            {px + halfW + gap, y, halfW, btnH + 2.0f},
                            L"Flip Board",
                            boardFlipped_,
                            true});
        y += btnH + 2.0f + 16.0f;

        float histBottom = static_cast<float>(clientH_) - pad;
        float histH = std::max(80.0f, histBottom - (y + 24.0f));
        historyRect_ = Gdiplus::RectF(px, y + 24.0f, panelW, histH);
    }

    void onMouseMove(float x, float y) {
        ButtonId newHoveredBtn = ButtonId::None;
        for (const auto& b : buttons_) {
            if (b.enabled && b.rect.Contains(x, y)) {
                newHoveredBtn = b.id;
                break;
            }
        }
        checkers::Pos newHoveredSq = boardSquareAt(x, y);
        if (newHoveredBtn != hoveredButton_ || newHoveredSq != hoveredSquare_) {
            hoveredButton_ = newHoveredBtn;
            hoveredSquare_ = newHoveredSq;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void onLeftClick(float x, float y) {
        // Check buttons first
        for (const auto& b : buttons_) {
            if (b.enabled && b.rect.Contains(x, y)) {
                handleButtonClick(b.id);
                return;
            }
        }

        // Otherwise check board click
        if (isAITurn() || aiThinking_ || hintThinking_) return;
        checkers::Pos sq = boardSquareAt(x, y);
        if (!sq.isValid()) return;

        bool completed = session_.handleSquareClick(sq);
        if (completed) {
            hasHint_ = false;
            scrollHistoryToBottom();
            updateLayout();
            InvalidateRect(hwnd_, nullptr, FALSE);
            maybeTriggerAI();
        } else {
            updateLayout();
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void handleButtonClick(ButtonId id) {
        switch (id) {
            case ButtonId::ModePvAI:
                if (mode_ != GameMode::PlayerVsAI) {
                    mode_ = GameMode::PlayerVsAI;
                    updateLayout();
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    maybeTriggerAI();
                }
                break;

            case ButtonId::ModePvP:
                if (mode_ != GameMode::TwoPlayers) {
                    stopWorkerThread();
                    mode_ = GameMode::TwoPlayers;
                    updateLayout();
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
                break;

            case ButtonId::DiffEasy:
                difficulty_ = checkers::Difficulty::Easy;
                updateLayout();
                InvalidateRect(hwnd_, nullptr, FALSE);
                break;

            case ButtonId::DiffMedium:
                difficulty_ = checkers::Difficulty::Medium;
                updateLayout();
                InvalidateRect(hwnd_, nullptr, FALSE);
                break;

            case ButtonId::DiffHard:
                difficulty_ = checkers::Difficulty::Hard;
                updateLayout();
                InvalidateRect(hwnd_, nullptr, FALSE);
                break;

            case ButtonId::SideRed:
                if (humanSide_ != checkers::Player::Red) {
                    humanSide_ = checkers::Player::Red;
                    boardFlipped_ = false;
                    startNewGame();
                }
                break;

            case ButtonId::SideBlack:
                if (humanSide_ != checkers::Player::Black) {
                    humanSide_ = checkers::Player::Black;
                    boardFlipped_ = true;
                    startNewGame();
                }
                break;

            case ButtonId::NewGame:
                startNewGame();
                break;

            case ButtonId::Undo:
                undoMove();
                break;

            case ButtonId::Hint:
                requestHint();
                break;

            case ButtonId::FlipBoard:
                boardFlipped_ = !boardFlipped_;
                InvalidateRect(hwnd_, nullptr, FALSE);
                break;

            default:
                break;
        }
    }

    void onMouseWheel(int delta) {
        int total = static_cast<int>(session_.history().size());
        int visible = std::max(1, static_cast<int>(historyRect_.Height / 22.0f));
        int maxScroll = std::max(0, total - visible);
        if (delta > 0) {
            historyScrollOffset_ = std::max(0, historyScrollOffset_ - 2);
        } else {
            historyScrollOffset_ = std::min(maxScroll, historyScrollOffset_ + 2);
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void onKeyDown(UINT vk) {
        if (vk == 'N') {
            startNewGame();
        } else if (vk == 'Z') {
            undoMove();
        } else if (vk == 'H') {
            requestHint();
        } else if (vk == 'F') {
            boardFlipped_ = !boardFlipped_;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    // ---------------- GDI+ Rendering ----------------

    void addRoundedRectPath(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius) {
        float d = radius * 2.0f;
        path.AddArc(r.X, r.Y, d, d, 180, 90);
        path.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
        path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
        path.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
        path.CloseFigure();
    }

    void fillRoundedRect(Gdiplus::Graphics& g,
                         const Gdiplus::RectF& r,
                         float radius,
                         const Gdiplus::Color& fill,
                         const Gdiplus::Color* border = nullptr,
                         float borderWidth = 1.0f) {
        Gdiplus::GraphicsPath path;
        addRoundedRectPath(path, r, radius);
        Gdiplus::SolidBrush brush(fill);
        g.FillPath(&brush, &path);
        if (border) {
            Gdiplus::Pen pen(*border, borderWidth);
            g.DrawPath(&pen, &path);
        }
    }

    void drawPiece(Gdiplus::Graphics& g,
                   float cx,
                   float cy,
                   float radius,
                   checkers::Piece pc) {
        bool red = checkers::isRed(pc);
        bool king = checkers::isKing(pc);

        // Drop shadow
        Gdiplus::SolidBrush shadowBrush(Gdiplus::Color(95, 0, 0, 0));
        g.FillEllipse(&shadowBrush, cx - radius + 2.0f, cy - radius + 4.0f, radius * 2.0f,
                      radius * 2.0f);

        // Outer rim
        Gdiplus::Color rimColor =
            red ? Gdiplus::Color(255, 110, 18, 18) : Gdiplus::Color(255, 10, 12, 16);
        Gdiplus::SolidBrush rimBrush(rimColor);
        g.FillEllipse(&rimBrush, cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        // Main body gradient
        float innerR = radius * 0.88f;
        Gdiplus::RectF bodyRect(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f);
        Gdiplus::Color topCol =
            red ? Gdiplus::Color(255, 239, 68, 68) : Gdiplus::Color(255, 68, 76, 92);
        Gdiplus::Color botCol =
            red ? Gdiplus::Color(255, 165, 24, 24) : Gdiplus::Color(255, 24, 28, 36);
        Gdiplus::LinearGradientBrush grad(bodyRect, topCol, botCol,
                                          Gdiplus::LinearGradientModeVertical);
        g.FillEllipse(&grad, bodyRect);

        // Decorative concentric ridge
        float ridgeR = radius * 0.65f;
        Gdiplus::Color ridgeCol =
            red ? Gdiplus::Color(150, 254, 202, 202) : Gdiplus::Color(130, 148, 163, 184);
        Gdiplus::Pen ridgePen(ridgeCol, 1.8f);
        g.DrawEllipse(&ridgePen, cx - ridgeR, cy - ridgeR, ridgeR * 2.0f, ridgeR * 2.0f);

        if (king) {
            // Gold crown polygon
            float cw = radius * 0.56f;
            float ch = radius * 0.44f;
            Gdiplus::PointF pts[7] = {
                {cx - cw, cy + ch * 0.75f},
                {cx - cw * 1.05f, cy - ch * 0.45f},
                {cx - cw * 0.45f, cy + ch * 0.10f},
                {cx, cy - ch * 0.85f},
                {cx + cw * 0.45f, cy + ch * 0.10f},
                {cx + cw * 1.05f, cy - ch * 0.45f},
                {cx + cw, cy + ch * 0.75f},
            };
            Gdiplus::SolidBrush goldBrush(Gdiplus::Color(255, 251, 191, 36));
            Gdiplus::Pen goldBorder(Gdiplus::Color(255, 120, 53, 15), 1.4f);
            g.FillPolygon(&goldBrush, pts, 7);
            g.DrawPolygon(&goldBorder, pts, 7);
        }
    }

    void render(HDC hdc) {
        if (clientW_ <= 0 || clientH_ <= 0) return;

        // Offscreen double buffer
        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBmp = CreateCompatibleBitmap(hdc, clientW_, clientH_);
        HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

        {
            Gdiplus::Graphics g(memDC);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

            // Background
            Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, 24, 27, 34));
            g.FillRectangle(&bgBrush, 0, 0, clientW_, clientH_);

            renderBoard(g);
            renderSidePanel(g);
        }

        BitBlt(hdc, 0, 0, clientW_, clientH_, memDC, 0, 0, SRCCOPY);
        SelectObject(memDC, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDC);
    }

    void renderBoard(Gdiplus::Graphics& g) {
        // Outer wooden frame
        Gdiplus::RectF frameRect(boardRect_.X - 12.0f, boardRect_.Y - 12.0f,
                                 boardRect_.Width + 24.0f, boardRect_.Height + 24.0f);
        Gdiplus::Color frameBorder(255, 92, 64, 46);
        fillRoundedRect(g, frameRect, 8.0f, Gdiplus::Color(255, 48, 33, 25), &frameBorder, 2.0f);

        Gdiplus::SolidBrush lightSq(Gdiplus::Color(255, 232, 213, 183));
        Gdiplus::SolidBrush darkSq(Gdiplus::Color(255, 123, 75, 42));

        const checkers::Move* lastMove = session_.lastMove();
        const bool mandatoryCap = session_.hasAnyMandatoryCapture();
        const auto& targets = session_.validTargets();

        for (int r = 0; r < 8; ++r) {
            for (int c = 0; c < 8; ++c) {
                checkers::Pos p{r, c};
                Gdiplus::RectF sq = squareToRect(p);
                g.FillRectangle(p.isDark() ? &darkSq : &lightSq, sq);

                // Last move highlight
                if (lastMove && (lastMove->start() == p || lastMove->end() == p)) {
                    Gdiplus::SolidBrush lmBrush(Gdiplus::Color(85, 250, 204, 21));
                    g.FillRectangle(&lmBrush, sq);
                }

                // Hint highlight
                if (hasHint_ && (hintMove_.start() == p || hintMove_.end() == p)) {
                    Gdiplus::SolidBrush hintBrush(Gdiplus::Color(100, 56, 189, 248));
                    g.FillRectangle(&hintBrush, sq);
                    Gdiplus::Pen hintPen(Gdiplus::Color(220, 56, 189, 248), 2.5f);
                    g.DrawRectangle(&hintPen, sq.X + 2.0f, sq.Y + 2.0f, sq.Width - 4.0f,
                                    sq.Height - 4.0f);
                }

                // Selected piece highlight
                if (session_.selectedPos() == p) {
                    Gdiplus::SolidBrush selBrush(Gdiplus::Color(115, 52, 211, 153));
                    g.FillRectangle(&selBrush, sq);
                } else if (hoveredSquare_ == p && p.isDark() && !isAITurn()) {
                    Gdiplus::SolidBrush hovBrush(Gdiplus::Color(38, 255, 255, 255));
                    g.FillRectangle(&hovBrush, sq);
                }
            }
        }

        // Draw pieces
        const auto& board = session_.board();
        for (int r = 0; r < 8; ++r) {
            for (int c = 0; c < 8; ++c) {
                checkers::Piece pc = board.at(r, c);
                if (pc == checkers::Piece::Empty) continue;
                Gdiplus::RectF sq = squareToRect(checkers::Pos{r, c});
                float cx = sq.X + sq.Width * 0.5f;
                float cy = sq.Y + sq.Height * 0.5f;
                drawPiece(g, cx, cy, squareSize_ * 0.39f, pc);
            }
        }

        // Draw valid move target indicators on top
        for (const checkers::Pos& t : targets) {
            Gdiplus::RectF sq = squareToRect(t);
            float cx = sq.X + sq.Width * 0.5f;
            float cy = sq.Y + sq.Height * 0.5f;
            if (mandatoryCap) {
                float r = squareSize_ * 0.28f;
                Gdiplus::Pen capPen(Gdiplus::Color(235, 251, 146, 60), 3.2f);
                g.DrawEllipse(&capPen, cx - r, cy - r, r * 2.0f, r * 2.0f);
                Gdiplus::SolidBrush capDot(Gdiplus::Color(210, 251, 146, 60));
                float dr = squareSize_ * 0.10f;
                g.FillEllipse(&capDot, cx - dr, cy - dr, dr * 2.0f, dr * 2.0f);
            } else {
                float r = squareSize_ * 0.14f;
                Gdiplus::SolidBrush dotBrush(Gdiplus::Color(210, 52, 211, 153));
                g.FillEllipse(&dotBrush, cx - r, cy - r, r * 2.0f, r * 2.0f);
            }
        }

        // Coordinate labels outside board frame
        Gdiplus::FontFamily fontFam(L"Segoe UI");
        Gdiplus::Font coordFont(&fontFam, 11.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush coordBrush(Gdiplus::Color(200, 156, 163, 175));
        Gdiplus::StringFormat sf;
        sf.SetAlignment(Gdiplus::StringAlignmentCenter);
        sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        for (int i = 0; i < 8; ++i) {
            int fileIdx = boardFlipped_ ? (7 - i) : i;
            int rankNum = boardFlipped_ ? (i + 1) : (8 - i);

            wchar_t fileCh[2] = {static_cast<wchar_t>(L'a' + fileIdx), 0};
            Gdiplus::RectF fileRect(boardRect_.X + i * squareSize_, boardRect_.GetBottom() + 13.0f,
                                    squareSize_, 16.0f);
            g.DrawString(fileCh, 1, &coordFont, fileRect, &sf, &coordBrush);

            wchar_t rankCh[2] = {static_cast<wchar_t>(L'0' + rankNum), 0};
            Gdiplus::RectF rankRect(boardRect_.X - 28.0f, boardRect_.Y + i * squareSize_, 16.0f,
                                    squareSize_);
            g.DrawString(rankCh, 1, &coordFont, rankRect, &sf, &coordBrush);
        }
    }

    void renderSidePanel(Gdiplus::Graphics& g) {
        const float px = historyRect_.X;
        const float pw = historyRect_.Width;
        const float py = 24.0f;

        Gdiplus::FontFamily fontFam(L"Segoe UI");
        Gdiplus::Font titleFont(&fontFam, 18.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&fontFam, 12.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font boldFont(&fontFam, 13.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font histFont(&fontFam, 12.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

        // Status Card
        Gdiplus::RectF statusCard(px, py, pw, 114.0f);
        Gdiplus::Color cardBorder(255, 51, 58, 72);
        fillRoundedRect(g, statusCard, 10.0f, Gdiplus::Color(255, 32, 37, 47), &cardBorder, 1.2f);

        const auto& board = session_.board();
        checkers::GameResult res = session_.result();

        std::wstring headline;
        std::wstring subline;
        checkers::Piece iconPc = checkers::Piece::RedMan;

        if (res == checkers::GameResult::RedWins) {
            headline = L"Red Wins!";
            subline = L"Game Over — click New Game to play again.";
            iconPc = checkers::Piece::RedKing;
        } else if (res == checkers::GameResult::BlackWins) {
            headline = L"Black Wins!";
            subline = L"Game Over — click New Game to play again.";
            iconPc = checkers::Piece::BlackKing;
        } else if (res == checkers::GameResult::Draw) {
            headline = L"Draw!";
            subline = L"Threefold repetition or 40-move rule.";
            iconPc = checkers::Piece::Empty;
        } else if (aiThinking_) {
            headline = (board.turn() == checkers::Player::Red) ? L"Red (AI) Thinking..."
                                                               : L"Black (AI) Thinking...";
            subline = L"Evaluating best move...";
            iconPc = (board.turn() == checkers::Player::Red) ? checkers::Piece::RedMan
                                                             : checkers::Piece::BlackMan;
        } else {
            headline = (board.turn() == checkers::Player::Red) ? L"Red's Turn" : L"Black's Turn";
            iconPc = (board.turn() == checkers::Player::Red) ? checkers::Piece::RedMan
                                                             : checkers::Piece::BlackMan;
            if (session_.isMidJump()) {
                subline = L"Multi-jump: continue jumping!";
            } else if (session_.hasAnyMandatoryCapture()) {
                subline = L"Mandatory capture available!";
            } else if (hasHint_) {
                subline = L"Hint: " + toWide(hintMove_.toNotation());
            } else {
                subline = L"Select a piece to move.";
            }
        }

        if (iconPc != checkers::Piece::Empty) {
            drawPiece(g, px + 28.0f, py + 32.0f, 15.0f, iconPc);
        }

        Gdiplus::SolidBrush whiteText(Gdiplus::Color(255, 243, 244, 246));
        Gdiplus::SolidBrush mutedText(Gdiplus::Color(255, 156, 163, 175));
        Gdiplus::SolidBrush alertText(Gdiplus::Color(255, 251, 146, 60));

        float textX = (iconPc != checkers::Piece::Empty) ? (px + 52.0f) : (px + 16.0f);
        g.DrawString(headline.c_str(), -1, &titleFont, Gdiplus::PointF(textX, py + 19.0f),
                     &whiteText);

        bool isAlert = (res == checkers::GameResult::Ongoing) &&
                       (session_.isMidJump() || session_.hasAnyMandatoryCapture());
        g.DrawString(subline.c_str(), -1, &subFont, Gdiplus::PointF(px + 16.0f, py + 56.0f),
                     isAlert ? &alertText : &mutedText);

        // Piece Counts
        int redP = board.countPieces(checkers::Player::Red);
        int redK = board.countKings(checkers::Player::Red);
        int blkP = board.countPieces(checkers::Player::Black);
        int blkK = board.countKings(checkers::Player::Black);

        std::wostringstream countsOss;
        countsOss << L"Red: " << redP << L" (" << redK << L"K)   |   Black: " << blkP << L" ("
                  << blkK << L"K)";
        std::wstring countsStr = countsOss.str();
        g.DrawString(countsStr.c_str(), -1, &boldFont, Gdiplus::PointF(px + 16.0f, py + 84.0f),
                     &mutedText);

        // Buttons
        Gdiplus::StringFormat centerFmt;
        centerFmt.SetAlignment(Gdiplus::StringAlignmentCenter);
        centerFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        for (const auto& b : buttons_) {
            bool hovered = (b.enabled && hoveredButton_ == b.id);
            Gdiplus::Color fill;
            Gdiplus::Color border;
            Gdiplus::Color txtCol;

            if (!b.enabled) {
                fill = Gdiplus::Color(255, 30, 34, 42);
                border = Gdiplus::Color(255, 45, 50, 62);
                txtCol = Gdiplus::Color(255, 95, 102, 115);
            } else if (b.active) {
                fill = hovered ? Gdiplus::Color(255, 59, 130, 246)
                               : Gdiplus::Color(255, 37, 99, 235);
                border = Gdiplus::Color(255, 96, 165, 250);
                txtCol = Gdiplus::Color(255, 255, 255, 255);
            } else {
                fill = hovered ? Gdiplus::Color(255, 55, 65, 81)
                               : Gdiplus::Color(255, 38, 44, 56);
                border = hovered ? Gdiplus::Color(255, 107, 114, 128)
                                 : Gdiplus::Color(255, 58, 66, 82);
                txtCol = Gdiplus::Color(255, 229, 231, 235);
            }

            fillRoundedRect(g, b.rect, 7.0f, fill, &border, 1.0f);
            Gdiplus::SolidBrush txtBrush(txtCol);
            g.DrawString(b.label.c_str(), -1, &boldFont, b.rect, &centerFmt, &txtBrush);
        }

        // Move History Header & Box
        g.DrawString(L"Move History", -1, &boldFont,
                     Gdiplus::PointF(px, historyRect_.Y - 21.0f), &mutedText);
        fillRoundedRect(g, historyRect_, 8.0f, Gdiplus::Color(255, 28, 32, 41), &cardBorder, 1.0f);

        g.SetClip(historyRect_);
        const auto& hist = session_.history();
        const float rowH = 22.0f;
        int visibleRows = std::max(1, static_cast<int>(historyRect_.Height / rowH));
        int totalRows = static_cast<int>(hist.size());
        int startIdx = std::min(historyScrollOffset_, std::max(0, totalRows - visibleRows));

        if (hist.empty()) {
            g.DrawString(L"No moves yet.", -1, &histFont,
                         Gdiplus::PointF(historyRect_.X + 12.0f, historyRect_.Y + 10.0f),
                         &mutedText);
        } else {
            for (int i = startIdx; i < totalRows && (i - startIdx) < visibleRows + 1; ++i) {
                float ry = historyRect_.Y + 6.0f + (i - startIdx) * rowH;
                std::wostringstream line;
                line << (i + 1) << L". " << ((i % 2 == 0) ? L"Red: " : L"Blk: ")
                     << toWide(hist[i].notation);
                std::wstring lineStr = line.str();
                Gdiplus::SolidBrush lineBrush(
                    (i % 2 == 0) ? Gdiplus::Color(255, 248, 180, 180)
                                 : Gdiplus::Color(255, 203, 213, 225));
                g.DrawString(lineStr.c_str(), -1, &histFont,
                             Gdiplus::PointF(historyRect_.X + 12.0f, ry), &lineBrush);
            }
        }
        g.ResetClip();
    }
};

}  // namespace

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken = 0;
    if (Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, nullptr) != Gdiplus::Ok) {
        MessageBoxW(nullptr, L"Failed to initialize GDI+.", L"Error", MB_ICONERROR);
        return 1;
    }

    int exitCode = 0;
    {
        CheckersWindow win(hInstance);
        if (!win.create()) {
            MessageBoxW(nullptr, L"Failed to create application window.", L"Error", MB_ICONERROR);
            exitCode = 1;
        } else {
            exitCode = win.runMessageLoop();
        }
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    return exitCode;
}
