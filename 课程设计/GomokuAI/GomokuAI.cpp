#include <graphics.h>
#include <conio.h>
#include <windows.h> 
#include <vector>
#include <algorithm>

const int GRID_SIZE = 40;
const int OFFSET = 50;
const int BOARD_SIZE = 15;

int board[BOARD_SIZE][BOARD_SIZE] = { 0 };
int currentPlayer = 1; // 1:黑棋(人), 2:白棋(AI)

// --- 核心逻辑：胜负判断 ---
bool checkWin(int row, int col, int player) {
    int dirs[4][2] = { {0, 1}, {1, 0}, {1, 1}, {1, -1} };
    for (int i = 0; i < 4; i++) {
        int count = 1;
        int dr = dirs[i][0], dc = dirs[i][1];
        for (int step = 1; step <= 4; step++) {
            int r = row + dr * step, c = col + dc * step;
            if (r >= 0 && r < BOARD_SIZE && c >= 0 && c < BOARD_SIZE && board[r][c] == player) count++;
            else break;
        }
        for (int step = 1; step <= 4; step++) {
            int r = row - dr * step, c = col - dc * step;
            if (r >= 0 && r < BOARD_SIZE && c >= 0 && c < BOARD_SIZE && board[r][c] == player) count++;
            else break;
        }
        if (count >= 5) return true;
    }
    return false;
}

bool checkDraw() {
    for (int r = 0; r < BOARD_SIZE; r++)
        for (int c = 0; c < BOARD_SIZE; c++)
            if (board[r][c] == 0) return false;
    return true;
}

// --- 核心：启发式评分 ---
int evaluateDirection(int r, int c, int dr, int dc, int player) {
    int count = 1;
    int openEnds = 0;
    // 正向
    for (int step = 1; step < 5; step++) {
        int nr = r + dr * step, nc = c + dc * step;
        if (nr < 0 || nr >= BOARD_SIZE || nc < 0 || nc >= BOARD_SIZE) break;
        if (board[nr][nc] == player) count++;
        else if (board[nr][nc] == 0) { openEnds++; break; }
        else break;
    }
    // 反向
    for (int step = 1; step < 5; step++) {
        int nr = r - dr * step, nc = c - dc * step;
        if (nr < 0 || nr >= BOARD_SIZE || nc < 0 || nc >= BOARD_SIZE) break;
        if (board[nr][nc] == player) count++;
        else if (board[nr][nc] == 0) { openEnds++; break; }
        else break;
    }

    if (count >= 5) return 1000000;
    if (count == 4) {
        if (openEnds == 2) return 100000;
        if (openEnds == 1) return 10000;
    }
    if (count == 3) {
        if (openEnds == 2) return 8000;
        if (openEnds == 1) return 1000;
    }
    if (count == 2) {
        if (openEnds == 2) return 800;
        if (openEnds == 1) return 100;
    }
    return 10;
}

int evaluatePoint(int r, int c, int player) {
    return evaluateDirection(r, c, 0, 1, player) + evaluateDirection(r, c, 1, 0, player) +
        evaluateDirection(r, c, 1, 1, player) + evaluateDirection(r, c, 1, -1, player);
}

bool hasNeighbor(int r, int c) {
    for (int i = -2; i <= 2; i++) {
        for (int j = -2; j <= 2; j++) {
            if (i == 0 && j == 0) continue;
            int nr = r + i, nc = c + j;
            if (nr >= 0 && nr < BOARD_SIZE && nc >= 0 && nc < BOARD_SIZE && board[nr][nc] != 0)
                return true;
        }
    }
    return false;
}

// ==================== 升级：Minimax + Alpha-Beta 剪枝 ====================

struct Point {
    int r, c, score;
};

// 全局评估：计算当前局面对 AI (2) 的有利程度
int evaluateBoard() {
    int scoreAI = 0, scoreHuman = 0;
    for (int r = 0; r < BOARD_SIZE; r++) {
        for (int c = 0; c < BOARD_SIZE; c++) {
            if (board[r][c] == 2) scoreAI += evaluatePoint(r, c, 2);
            else if (board[r][c] == 1) scoreHuman += evaluatePoint(r, c, 1);
        }
    }
    // AI的分 - 人的分。人的分乘系数防止AI只顾自己下不管防守
    return scoreAI - scoreHuman * 1.2;
}

// 生成候选步，并按分数排序（极大提升剪枝效率）
std::vector<Point> generateMoves() {
    std::vector<Point> moves;
    for (int r = 0; r < BOARD_SIZE; r++) {
        for (int c = 0; c < BOARD_SIZE; c++) {
            if (board[r][c] == 0 && hasNeighbor(r, c)) {
                // 预估：自己下这里的得分 + 对手下这里的得分
                int scoreSelf = evaluatePoint(r, c, 2);
                int scoreOpp = evaluatePoint(r, c, 1);
                moves.push_back({ r, c, scoreSelf + scoreOpp * 1.2 }); // 防守权重高
            }
        }
    }
    // 从高到低排序，优先搜索好棋，加快剪枝
    std::sort(moves.begin(), moves.end(), [](const Point& a, const Point& b) {
        return a.score > b.score;
        });

    // 限制候选点数量，防止分支爆炸 (只看前 12 个最好的点)
    if (moves.size() > 12) moves.resize(12);
    return moves;
}

// 极小化极大搜索算法
// depth: 搜索深度，alpha: 己方下界，beta: 对方上界，isMax: 是否是 AI 回合
int minimax(int depth, int alpha, int beta, bool isMax) {
    if (depth == 0) return evaluateBoard();

    std::vector<Point> moves = generateMoves();
    if (moves.empty()) return evaluateBoard(); // 没地方下了

    if (isMax) { // AI 回合（找最高分）
        int maxEval = -99999999;
        for (auto& move : moves) {
            board[move.r][move.c] = 2;
            int eval = minimax(depth - 1, alpha, beta, false);
            board[move.r][move.c] = 0; // 悔棋

            maxEval = std::max(maxEval, eval);
            alpha = std::max(alpha, eval);
            if (beta <= alpha) break; // Alpha-Beta 剪枝
        }
        return maxEval;
    }
    else { // 玩家回合（找最低分，因为此时评估函数是对AI有利程度）
        int minEval = 99999999;
        for (auto& move : moves) {
            board[move.r][move.c] = 1;
            int eval = minimax(depth - 1, alpha, beta, true);
            board[move.r][move.c] = 0; // 悔棋

            minEval = std::min(minEval, eval);
            beta = std::min(beta, eval);
            if (beta <= alpha) break; // Alpha-Beta 剪枝
        }
        return minEval;
    }
}

// --- 正式 AI 决策 ---
Point aiMove() {
    std::vector<Point> moves = generateMoves();
    if (moves.empty()) return { 7, 7 }; // 第一手天元

    int bestScore = -99999999;
    Point bestMove = moves[0];
    int depth = 4; // 搜索深度（走一步看三步）。设为 4 一般能在 1 秒内出结果

    for (auto& move : moves) {
        board[move.r][move.c] = 2;
        int score = minimax(depth - 1, -99999999, 99999999, false);
        board[move.r][move.c] = 0; // 悔棋

        if (score > bestScore) {
            bestScore = score;
            bestMove = move;
        }
    }
    return bestMove;
}

// --- 界面绘制部分保持不变 ---
void drawBoard() {
    setbkcolor(RGB(230, 190, 140));
    cleardevice();
    setlinecolor(BLACK);
    for (int i = 0; i < BOARD_SIZE; i++) {
        line(OFFSET, OFFSET + i * GRID_SIZE, OFFSET + (BOARD_SIZE - 1) * GRID_SIZE, OFFSET + i * GRID_SIZE);
        line(OFFSET + i * GRID_SIZE, OFFSET, OFFSET + i * GRID_SIZE, OFFSET + (BOARD_SIZE - 1) * GRID_SIZE);
    }
    int starPositions[5][2] = { {3,3}, {11,3}, {7,7}, {3,11}, {11,11} };
    setfillcolor(BLACK);
    for (int i = 0; i < 5; i++) {
        solidcircle(OFFSET + starPositions[i][1] * GRID_SIZE, OFFSET + starPositions[i][0] * GRID_SIZE, 4);
    }
}

void drawStone(int row, int col, int player) {
    int x = OFFSET + col * GRID_SIZE;
    int y = OFFSET + row * GRID_SIZE;
    if (player == 1) setfillcolor(BLACK);
    else setfillcolor(WHITE);
    setlinecolor(BLACK);
    fillcircle(x, y, GRID_SIZE / 2 - 2);
}

int main() {
    initgraph(660, 660);
    BeginBatchDraw();
    drawBoard();
    FlushBatchDraw();

    ExMessage msg;
    while (true) {
        if (currentPlayer == 2) {
            Sleep(100); // 给 AI 一点点思考时间
            Point move = aiMove();

            if (move.r != -1) {
                board[move.r][move.c] = 2;
                drawStone(move.r, move.c, 2);
                FlushBatchDraw();

                if (checkWin(move.r, move.c, 2)) {
                    MessageBox(GetHWnd(), L"白棋（AI）获胜！", L"游戏结束", MB_OK);
                    break;
                }
                else if (checkDraw()) {
                    MessageBox(GetHWnd(), L"平局！", L"游戏结束", MB_OK);
                    break;
                }
                else {
                    currentPlayer = 1;
                }
            }
            continue;
        }

        if (peekmessage(&msg, EM_MOUSE)) {
            if (msg.message == WM_LBUTTONDOWN) {
                int col = (msg.x - OFFSET + GRID_SIZE / 2) / GRID_SIZE;
                int row = (msg.y - OFFSET + GRID_SIZE / 2) / GRID_SIZE;

                if (row >= 0 && row < BOARD_SIZE && col >= 0 && col < BOARD_SIZE && board[row][col] == 0) {
                    board[row][col] = 1;
                    drawStone(row, col, 1);
                    FlushBatchDraw();

                    if (checkWin(row, col, 1)) {
                        MessageBox(GetHWnd(), L"黑棋（你）获胜！", L"游戏结束", MB_OK);
                        break;
                    }
                    else if (checkDraw()) {
                        MessageBox(GetHWnd(), L"平局！", L"游戏结束", MB_OK);
                        break;
                    }
                    else {
                        currentPlayer = 2;
                    }
                }
            }
        }
    }
    EndBatchDraw();
    closegraph();
    return 0;
}