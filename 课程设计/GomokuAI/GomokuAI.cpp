#define NOMINMAX // 防止 Windows.h 的 min/max 宏与 C++ 标准库发生冲突
#include <graphics.h>
#include <conio.h>
#include <windows.h>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cstdint>

const int GRID_SIZE = 40;
const int OFFSET = 50;
const int BOARD_SIZE = 15;
const int INF = 99999999;

int board[BOARD_SIZE][BOARD_SIZE] = { 0 };
int currentPlayer = 1; // 1为黑棋(玩家)，2为白棋(AI)

uint64_t zobristTable[BOARD_SIZE][BOARD_SIZE][2];
uint64_t currentHash = 0;

struct TTEntry {
    int depth;     // 搜索深度
    int score;     // 评估分数
    int flag;      // 0:精确值 1:下界 2:上界
    int bestR;     // 该局面的最佳落子行
    int bestC;     // 该局面的最佳落子列
};

// 置换表（哈希桶），用于缓存搜索过的局面，避免重复计算
const int TT_SIZE = 1 << 20;
TTEntry tt[TT_SIZE];

// 初始化 Zobrist 哈希表和置换表
void initZobrist() {
    srand((unsigned int)time(0));
    for (int r = 0; r < BOARD_SIZE; r++) {
        for (int c = 0; c < BOARD_SIZE; c++) {
            zobristTable[r][c][0] = ((uint64_t)rand() << 32) | rand();
            zobristTable[r][c][1] = ((uint64_t)rand() << 32) | rand();
        }
    }
    // 将置换表中的最佳坐标初始化为 -1，防止读取未初始化的随机值导致落子错误
    memset(tt, 0, sizeof(tt));
    for (int i = 0; i < TT_SIZE; i++) {
        tt[i].bestR = -1;
        tt[i].bestC = -1;
    }
}

// 检查落子后是否连成五子
bool checkWin(int row, int col, int player) {
    // 四个方向向量：横、竖、左上右下、右上左下
    int dirs[4][2] = { {0, 1}, {1, 0}, {1, 1}, {1, -1} };
    for (int i = 0; i < 4; i++) {
        int count = 1;
        int dr = dirs[i][0], dc = dirs[i][1];

        // 正向统计
        for (int step = 1; step <= 4; step++) {
            int r = row + dr * step, c = col + dc * step;
            if (r >= 0 && r < BOARD_SIZE && c >= 0 && c < BOARD_SIZE && board[r][c] == player) count++;
            else break;
        }
        // 反向统计
        for (int step = 1; step <= 4; step++) {
            int r = row - dr * step, c = col - dc * step;
            if (r >= 0 && r < BOARD_SIZE && c >= 0 && c < BOARD_SIZE && board[r][c] == player) count++;
            else break;
        }
        if (count >= 5) return true;
    }
    return false;
}

// 检查棋盘是否已满
bool checkDraw() {
    for (int r = 0; r < BOARD_SIZE; r++)
        for (int c = 0; c < BOARD_SIZE; c++)
            if (board[r][c] == 0) return false;
    return true;
}

// 评估某一方向上的棋型得分
int evaluateDirection(int r, int c, int dr, int dc, int player) {
    int count = 1;
    int openEnds = 0; // 两端是空位的数量

    // 正向探测
    for (int step = 1; step < 5; step++) {
        int nr = r + dr * step, nc = c + dc * step;
        if (nr < 0 || nr >= BOARD_SIZE || nc < 0 || nc >= BOARD_SIZE) break;
        if (board[nr][nc] == player) count++;
        else if (board[nr][nc] == 0) { openEnds++; break; }
        else break;
    }
    // 反向探测
    for (int step = 1; step < 5; step++) {
        int nr = r - dr * step, nc = c - dc * step;
        if (nr < 0 || nr >= BOARD_SIZE || nc < 0 || nc >= BOARD_SIZE) break;
        if (board[nr][nc] == player) count++;
        else if (board[nr][nc] == 0) { openEnds++; break; }
        else break;
    }

    // 根据不同连子数量和开放端打分
    if (count >= 5) return 1000000;
    if (count == 4) {
        if (openEnds == 2) return 100000; // 活四
        if (openEnds == 1) return 10000;  // 冲四
    }
    if (count == 3) {
        if (openEnds == 2) return 8000;   // 活三
        if (openEnds == 1) return 1000;   // 眠三
    }
    if (count == 2) {
        if (openEnds == 2) return 800;    // 活二
        if (openEnds == 1) return 100;
    }
    return 10;
}

// 计算某点在四个方向上的综合得分
int evaluatePoint(int r, int c, int player) {
    return evaluateDirection(r, c, 0, 1, player) + evaluateDirection(r, c, 1, 0, player) +
        evaluateDirection(r, c, 1, 1, player) + evaluateDirection(r, c, 1, -1, player);
}

// 判断该点周围 2 格内是否有棋子，用于缩小搜索范围，提升效率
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

struct Point {
    int r, c, score;
};

// 全局局势评估，计算当前局面对 AI 的有利程度
int evaluateBoard() {
    int scoreAI = 0, scoreHuman = 0;
    for (int r = 0; r < BOARD_SIZE; r++) {
        for (int c = 0; c < BOARD_SIZE; c++) {
            if (board[r][c] == 2) scoreAI += evaluatePoint(r, c, 2);
            else if (board[r][c] == 1) scoreHuman += evaluatePoint(r, c, 1);
        }
    }
    // 玩家分数乘 1.2，让 AI 稍偏重防守，避免只顾自己进攻而被偷家
    return scoreAI - (int)(scoreHuman * 1.2);
}

// 生成候选着法，并按得分降序排列
std::vector<Point> generateMoves() {
    std::vector<Point> moves;
    for (int r = 0; r < BOARD_SIZE; r++) {
        for (int c = 0; c < BOARD_SIZE; c++) {
            if (board[r][c] == 0 && hasNeighbor(r, c)) {
                int scoreSelf = evaluatePoint(r, c, 2);
                int scoreOpp = evaluatePoint(r, c, 1);
                moves.push_back({ r, c, scoreSelf + (int)(scoreOpp * 1.2) });
            }
        }
    }
    // 降序排序，优先搜索高分点，有利于 Alpha-Beta 尽早剪枝
    std::sort(moves.begin(), moves.end(), [](const Point& a, const Point& b) {
        return a.score > b.score;
        });
    // 限制每层最多只搜前 12 个点，防止搜索树分支爆炸导致卡顿
    if (moves.size() > 12) moves.resize(12);
    return moves;
}

// Minimax 搜索（含 Alpha-Beta 剪枝和置换表查表）
int minimax(int depth, int alpha, int beta, bool isMax) {
    // 利用 Zobrist 哈希值定位置换表索引
    uint64_t index = currentHash & (TT_SIZE - 1);

    // 如果在置换表中查到了更浅或同等深度算过的结果，直接复用，避免重复计算
    if (tt[index].depth >= depth) {
        if (tt[index].flag == 0) return tt[index].score;
        if (tt[index].flag == 1 && tt[index].score > alpha) alpha = tt[index].score;
        if (tt[index].flag == 2 && tt[index].score < beta) beta = tt[index].score;
        if (alpha >= beta) return tt[index].score;
    }

    if (depth == 0) return evaluateBoard();

    std::vector<Point> moves = generateMoves();
    if (moves.empty()) return evaluateBoard();

    // 置换表中记录的最优着法往往是好棋，优先放到第一位搜索，能大幅提高剪枝效率
    if (tt[index].depth >= depth && tt[index].bestR != -1) {
        for (size_t i = 0; i < moves.size(); i++) {
            if (moves[i].r == tt[index].bestR && moves[i].c == tt[index].bestC) {
                std::swap(moves[0], moves[i]);
                break;
            }
        }
    }

    int bestScore = isMax ? -INF : INF;
    int bestR = -1, bestC = -1;

    if (isMax) {
        for (auto& move : moves) {
            board[move.r][move.c] = 2;
            currentHash ^= zobristTable[move.r][move.c][1];

            // 直接连五则终止搜索，得分加上深度权重，保证 AI 会选择最快赢的路径
            if (checkWin(move.r, move.c, 2)) {
                board[move.r][move.c] = 0;
                currentHash ^= zobristTable[move.r][move.c][1];
                return 1000000 + depth * 100;
            }

            int eval = minimax(depth - 1, alpha, beta, false);

            board[move.r][move.c] = 0;
            currentHash ^= zobristTable[move.r][move.c][1];

            if (eval > bestScore) {
                bestScore = eval;
                bestR = move.r;
                bestC = move.c;
            }
            alpha = (std::max)(alpha, eval);
            if (beta <= alpha) break; // 剪枝
        }
    }
    else {
        for (auto& move : moves) {
            board[move.r][move.c] = 1;
            currentHash ^= zobristTable[move.r][move.c][0];

            // 玩家直接连五，终止搜索并返回极小值
            if (checkWin(move.r, move.c, 1)) {
                board[move.r][move.c] = 0;
                currentHash ^= zobristTable[move.r][move.c][0];
                return -1000000 - depth * 100;
            }

            int eval = minimax(depth - 1, alpha, beta, true);

            board[move.r][move.c] = 0;
            currentHash ^= zobristTable[move.r][move.c][0];

            if (eval < bestScore) {
                bestScore = eval;
                bestR = move.r;
                bestC = move.c;
            }
            beta = (std::min)(beta, eval);
            if (beta <= alpha) break; // 剪枝
        }
    }

    // 搜索结束，记录当前深度结果到置换表
    int flag = 0;
    if (bestScore <= alpha) flag = 2;
    else if (bestScore >= beta) flag = 1;
    tt[index] = { depth, bestScore, flag, bestR, bestC };

    return bestScore;
}

// 迭代加深，从浅层开始搜，利用时间限制保证出招速度
Point aiMove() {
    bool empty = true;
    for (int r = 0; r < BOARD_SIZE; r++)
        for (int c = 0; c < BOARD_SIZE; c++)
            if (board[r][c] != 0) empty = false;
    if (empty) return { 7, 7 }; // 空盘直接落子天元

    Point bestMove = { -1, -1, -INF };
    auto startTime = std::chrono::high_resolution_clock::now();

    // 搜素深度 2、4、6，如果浅层已经发现绝杀，就提前跳出
    for (int d = 2; d <= 6; d += 2) {
        auto now = std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count();

        // 如果累计思考时间超过 1.5 秒，中断加深，采用上一层的结论
        if (elapsed > 1500) break;

        int currentBestScore = -INF;
        Point currentBestMove = { -1, -1, -INF };

        std::vector<Point> moves = generateMoves();
        for (auto& move : moves) {
            board[move.r][move.c] = 2;
            currentHash ^= zobristTable[move.r][move.c][1];

            int score = minimax(d - 1, -INF, INF, false);

            board[move.r][move.c] = 0;
            currentHash ^= zobristTable[move.r][move.c][1];

            if (score > currentBestScore) {
                currentBestScore = score;
                currentBestMove = { move.r, move.c, score };
            }
        }

        if (currentBestMove.r != -1) bestMove = currentBestMove;
        // 发现必杀，无需继续加深搜索
        if (bestMove.score > 900000) break;
    }
    return bestMove;
}

// 绘制棋盘与星位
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

// 绘制单颗棋子
void drawStone(int row, int col, int player) {
    int x = OFFSET + col * GRID_SIZE;
    int y = OFFSET + row * GRID_SIZE;
    if (player == 1) setfillcolor(BLACK);
    else setfillcolor(WHITE);
    setlinecolor(BLACK);
    fillcircle(x, y, GRID_SIZE / 2 - 2);
}

// 主循环
int main() {
    initZobrist();
    initgraph(660, 660);
    BeginBatchDraw();
    drawBoard();
    FlushBatchDraw();

    ExMessage msg;
    while (true) {
        // AI 回合
        if (currentPlayer == 2) {
            Point move = aiMove();

            if (move.r != -1) {
                board[move.r][move.c] = 2;
                currentHash ^= zobristTable[move.r][move.c][1];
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

        // 玩家回合
        if (peekmessage(&msg, EM_MOUSE)) {
            if (msg.message == WM_LBUTTONDOWN) {
                // 将鼠标像素坐标转换为棋盘数组索引
                int col = (msg.x - OFFSET + GRID_SIZE / 2) / GRID_SIZE;
                int row = (msg.y - OFFSET + GRID_SIZE / 2) / GRID_SIZE;

                if (row >= 0 && row < BOARD_SIZE && col >= 0 && col < BOARD_SIZE && board[row][col] == 0) {
                    board[row][col] = 1;
                    currentHash ^= zobristTable[row][col][0];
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