#include <iostream>
#include <vector>
#include <array>
#include <random>
#include <chrono>
#include <thread>
#include <ctime>
#include <unistd.h>
#include <termios.h>
#include <fcntl.h>

using namespace std;

const int COLS = 10;
const int ROWS = 20;
const int HIDDEN_ROWS = 2;
const int PREVIEW_COLS = 5;
const int PREVIEW_ROWS = 5;

struct Piece {
    int type;
    int rotation;
    int x, y;
};

enum Color {
    COLOR_NONE = 0,
    COLOR_I = 1,
    COLOR_O = 2,
    COLOR_T = 3,
    COLOR_S = 4,
    COLOR_Z = 5,
    COLOR_J = 6,
    COLOR_L = 7
};

const array<string, 8> ANSI_COLORS = {
    "\033[0m",
    "\033[96m", // I - cyan
    "\033[93m", // O - yellow
    "\033[95m", // T - magenta
    "\033[92m", // S - green
    "\033[91m", // Z - red
    "\033[94m", // J - blue
    "\033[33m"  // L - orange
};

const array<array<array<int, 4>, 4>, 7> SHAPES = {{
    // I
    {{
        {0,0,0,0},
        {1,1,1,1},
        {0,0,0,0},
        {0,0,0,0}
    }},
    // O
    {{
        {0,0,0,0},
        {0,1,1,0},
        {0,1,1,0},
        {0,0,0,0}
    }},
    // T
    {{
        {0,0,0,0},
        {0,1,0,0},
        {1,1,1,0},
        {0,0,0,0}
    }},
    // S
    {{
        {0,0,0,0},
        {0,1,1,0},
        {1,1,0,0},
        {0,0,0,0}
    }},
    // Z
    {{
        {0,0,0,0},
        {1,1,0,0},
        {0,1,1,0},
        {0,0,0,0}
    }},
    // J
    {{
        {0,0,0,0},
        {1,0,0,0},
        {1,1,1,0},
        {0,0,0,0}
    }},
    // L
    {{
        {0,0,0,0},
        {0,0,1,0},
        {1,1,1,0},
        {0,0,0,0}
    }}
}};

class Tetris {
    vector<vector<int>> board;
    Piece current;
    Piece next;
    Piece held;
    bool holdUsed;
    int score;
    int level;
    int lines;
    mt19937 rng;
    vector<int> bag;

    void fillBag() {
        bag = {0,1,2,3,4,5,6};
        shuffle(bag.begin(), bag.end(), rng);
    }

    int getNextFromBag() {
        if (bag.empty()) fillBag();
        int p = bag.back();
        bag.pop_back();
        return p;
    }

    bool collides(const Piece& p) const {
        for (int dy = 0; dy < 4; ++dy) {
            for (int dx = 0; dx < 4; ++dx) {
                if (SHAPES[p.type][dy][dx]) {
                    int bx = p.x + dx;
                    int by = p.y + dy;
                    if (bx < 0 || bx >= COLS || by < -HIDDEN_ROWS || by >= ROWS) return true;
                    if (by >= 0 && board[by][bx]) return true;
                }
            }
        }
        return false;
    }

    void lockPiece() {
        for (int dy = 0; dy < 4; ++dy) {
            for (int dx = 0; dx < 4; ++dx) {
                if (SHAPES[current.type][dy][dx]) {
                    int by = current.y + dy;
                    int bx = current.x + dx;
                    if (by >= 0 && by < ROWS && bx >= 0 && bx < COLS) {
                        board[by][bx] = current.type + 1;
                    }
                }
            }
        }
        clearLines();
        spawnPiece();
    }

    void clearLines() {
        int cleared = 0;
        for (int y = ROWS - 1; y >= 0; --y) {
            bool full = true;
            for (int x = 0; x < COLS; ++x) {
                if (!board[y][x]) { full = false; break; }
            }
            if (full) {
                for (int ny = y; ny > 0; --ny) {
                    board[ny] = board[ny - 1];
                }
                board[0] = vector<int>(COLS, 0);
                ++y;
                ++cleared;
            }
        }
        if (cleared > 0) {
            lines += cleared;
            level = lines / 10;
            int points[4] = {100, 300, 500, 800};
            score += points[min(cleared - 1, 3)] * (level + 1);
        }
    }

    void spawnPiece() {
        current.type = next.type;
        current.x = COLS / 2 - 2;
        current.y = -1;
        current.rotation = 0;
        next.type = getNextFromBag();
        holdUsed = false;
        if (collides(current)) {
            gameOver = true;
        }
    }

    bool tryMove(int dx, int dy) {
        Piece np = current;
        np.x += dx;
        np.y += dy;
        if (!collides(np)) {
            current = np;
            return true;
        }
        return false;
    }

    bool tryRotate() {
        if (current.type == 1) return false; // O doesn't rotate
        Piece np = current;
        np.rotation = (np.rotation + 1) % 4;
        auto rotated = rotateShape(SHAPES[np.type][0], np.rotation);
        // Wall kick offsets
        const array<pair<int,int>, 5> kicks = {
            make_pair(0,0), make_pair(-1,0), make_pair(1,0),
            make_pair(-2,0), make_pair(2,0)
        };
        for (auto [kx, ky] : kicks) {
            Piece test = np;
            test.x += kx;
            test.y += ky;
            // We need to test the rotated shape against the board
            bool ok = true;
            for (int dy = 0; dy < 4; ++dy) {
                for (int dx = 0; dx < 4; ++dx) {
                    if (rotated[dy][dx]) {
                        int bx = test.x + dx;
                        int by = test.y + dy;
                        if (bx < 0 || bx >= COLS || by < -HIDDEN_ROWS || by >= ROWS) { ok = false; break; }
                        if (by >= 0 && board[by][bx]) { ok = false; break; }
                    }
                }
                if (!ok) break;
            }
            if (ok) { current = test; current.rotation = np.rotation; return true; }
        }
        return false;
    }

    array<array<int, 4>, 4> rotateShape(const array<array<int,4>,4>& shape, int times) const {
        auto res = shape;
        for (int t = 0; t < times; ++t) {
            array<array<int,4>,4> tmp = res;
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x)
                    res[x][3-y] = tmp[y][x];
        }
        return res;
    }

    void hardDrop() {
        while (tryMove(0, 1)) score += 2;
        lockPiece();
    }

    void hold() {
        if (holdUsed) return;
        holdUsed = true;
        if (held.type == -1) {
            held.type = current.type;
            spawnPiece();
        } else {
            swap(current.type, held.type);
            current.x = COLS / 2 - 2;
            current.y = -1;
            current.rotation = 0;
        }
    }

    int getDropTime() const {
        int speeds[15] = {800,720,630,550,470,380,300,220,150,100,80,60,50,40,30};
        int idx = min(level, 14);
        return speeds[idx];
    }

    int getGhostY() const {
        Piece ghost = current;
        while (!collides({ghost.type, ghost.rotation, ghost.x, ghost.y + 1})) {
            ghost.y++;
        }
        return ghost.y;
    }

public:
    bool gameOver;
    Tetris() : gameOver(false), score(0), level(0), lines(0), rng(chrono::steady_clock::now().time_since_epoch().count()) {
        board = vector<vector<int>>(ROWS, vector<int>(COLS, 0));
        held.type = -1;
        fillBag();
        next.type = getNextFromBag();
        spawnPiece();
    }

    void processInput(char c) {
        if (c == 'q') gameOver = true;
        else if (c == 'a') tryMove(-1, 0);
        else if (c == 'd') tryMove(1, 0);
        else if (c == 's') { if (tryMove(0, 1)) score += 1; }
        else if (c == 'w') { tryRotate(); }
        else if (c == ' ') hardDrop();
        else if (c == 'c' || c == 'h') hold();
    }

    void render() {
        // Move cursor to home and clear screen
        cout << "\033[H\033[2J";

        int ghostY = getGhostY();

        // Draw top border
        cout << "  \033[1;37m";
        for (int x = 0; x < COLS; ++x) cout << "##";
        cout << "\033[0m" << endl;

        for (int y = 0; y < ROWS; ++y) {
            cout << "  ";
            for (int x = 0; x < COLS; ++x) {
                bool currentCell = false;
                bool ghostCell = false;
                int cell = board[y][x];

                if (!cell && y >= current.y && y < current.y + 4 && x >= current.x && x < current.x + 4) {
                    if (SHAPES[current.type][y - current.y][x - current.x]) currentCell = true;
                }
                if (!cell && y >= ghostY && y < ghostY + 4 && x >= current.x && x < current.x + 4) {
                    if (SHAPES[current.type][y - ghostY][x - current.x]) ghostCell = true;
                }

                if (currentCell) {
                    cout << ANSI_COLORS[current.type + 1] << "[]";
                } else if (ghostCell) {
                    cout << "\033[2m" << ANSI_COLORS[current.type + 1] << "[]\033[0m";
                } else if (cell) {
                    cout << ANSI_COLORS[cell] << "[]";
                } else {
                    cout << "\033[2m..\033[0m";
                }
            }
            cout << "\033[0m" << endl;
        }

        // Draw bottom border
        cout << "  \033[1;37m";
        for (int x = 0; x < COLS; ++x) cout << "##";
        cout << "\033[0m" << endl;

        // Hold box
        cout << "\n  \033[1;37m[HOLD]\033[0m\n  ";
        if (held.type >= 0) {
            for (int dy = 0; dy < 4; ++dy) {
                for (int dx = 0; dx < 4; ++dx) {
                    if (SHAPES[held.type][dy][dx])
                        cout << ANSI_COLORS[held.type + 1] << "[]";
                    else
                        cout << "  ";
                }
                cout << "\033[0m\n  ";
            }
        } else {
            cout << "    \n     \n     \n     \n  ";
        }

        // Next box
        cout << "\033[1;37m[NEXT]\033[0m\n  ";
        for (int dy = 0; dy < 4; ++dy) {
            for (int dx = 0; dx < 4; ++dx) {
                if (SHAPES[next.type][dy][dx])
                    cout << ANSI_COLORS[next.type + 1] << "[]";
                else
                    cout << "  ";
            }
            cout << "\033[0m\n  ";
        }

        // Stats
        cout << "\033[1;37m\n  Score:\033[0m " << score;
        cout << "\033[1;37m\n  Level:\033[0m " << level;
        cout << "\033[1;37m\n  Lines:\033[0m " << lines;
        cout << "\033[1;37m\n\n  Controls:\033[0m\n";
        cout << "  A/D - Move\n";
        cout << "  S   - Soft drop\n";
        cout << "  W   - Rotate\n";
        cout << "  SPC - Hard drop\n";
        cout << "  C   - Hold\n";
        cout << "  Q   - Quit\n";
        cout.flush();
    }
};

struct termios orig_termios;

void restoreTerminal() {
    tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
}

bool isKeyPressed() {
    struct termios newt;
    tcgetattr(STDIN_FILENO, &newt);
    newt.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK);

    char c;
    int n = read(STDIN_FILENO, &c, 1);

    // restore
    tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
    if (n > 0) return true;
    return false;
}

char getKey() {
    char c = 0;
    read(STDIN_FILENO, &c, 1);
    return c;
}

int main() {
    tcgetattr(STDIN_FILENO, &orig_termios);
    atexit(restoreTerminal);

    // Hide cursor
    cout << "\033[?25l";
    cout.flush();

    Tetris game;

    auto lastDrop = chrono::steady_clock::now();

    while (!game.gameOver) {
        // Input
        if (isKeyPressed()) {
            char c = getKey();
            game.processInput(c);
        }

        auto now = chrono::steady_clock::now();
        int dropTime = game.getDropTime();
        if (chrono::duration_cast<chrono::milliseconds>(now - lastDrop).count() >= dropTime) {
            game.processInput('s');
            lastDrop = now;
        }

        game.render();
        this_thread::sleep_for(chrono::milliseconds(16));
    }

    // Show cursor
    cout << "\033[?25h" << endl;
    cout << "\n\033[1;31m  GAME OVER!\033[0m\n";
    cout << "  Final Score: " << game.score << endl;
    cout << "  Press any key to exit...";
    cout.flush();

    // Wait for key
    struct termios t;
    tcgetattr(STDIN_FILENO, &t);
    t.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
    char c;
    read(STDIN_FILENO, &c, 1);
    restoreTerminal();

    return 0;
}
