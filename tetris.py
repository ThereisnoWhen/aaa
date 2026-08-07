#!/usr/bin/env python3
"""A++ Tetris — Terminal-based Tetris with ANSI rendering."""

import sys
import tty
import termios
import random
import time
import threading
from collections import deque

COLS = 10
ROWS = 20
HIDDEN = 2

COLORS = [
    "\033[0m",
    "\033[96m",  # I - cyan
    "\033[93m",  # O - yellow
    "\033[95m",  # T - magenta
    "\033[92m",  # S - green
    "\033[91m",  # Z - red
    "\033[94m",  # J - blue
    "\033[33m",  # L - orange
]

SHAPES = [
    [[0,0,0,0],[1,1,1,1],[0,0,0,0],[0,0,0,0]],  # I
    [[0,0,0,0],[0,1,1,0],[0,1,1,0],[0,0,0,0]],  # O
    [[0,0,0,0],[0,1,0,0],[1,1,1,0],[0,0,0,0]],  # T
    [[0,0,0,0],[0,1,1,0],[1,1,0,0],[0,0,0,0]],  # S
    [[0,0,0,0],[1,1,0,0],[0,1,1,0],[0,0,0,0]],  # Z
    [[0,0,0,0],[1,0,0,0],[1,1,1,0],[0,0,0,0]],  # J
    [[0,0,0,0],[0,0,1,0],[1,1,1,0],[0,0,0,0]],  # L
]

KICKS = [(0,0),(-1,0),(1,0),(-2,0),(2,0),(0,-1)]

class Tetris:
    def __init__(self):
        self.board = [[0]*COLS for _ in range(ROWS)]
        self.bag = deque()
        self.current = None
        self.next_type = self._next_piece()
        self.held_type = None
        self.hold_used = False
        self.score = 0
        self.level = 0
        self.lines = 0
        self.game_over = False
        self._spawn()

    def _fill_bag(self):
        pieces = list(range(7))
        random.shuffle(pieces)
        self.bag.extend(pieces)

    def _next_piece(self):
        if not self.bag:
            self._fill_bag()
        return self.bag.popleft()

    def _collides(self, ptype, px, py):
        shape = SHAPES[ptype]
        for dy in range(4):
            for dx in range(4):
                if shape[dy][dx]:
                    bx, by = px+dx, py+dy
                    if bx < 0 or bx >= COLS or by < -HIDDEN or by >= ROWS:
                        return True
                    if by >= 0 and self.board[by][bx]:
                        return True
        return False

    def _spawn(self):
        ptype = self.next_type
        self.next_type = self._next_piece()
        self.current = {
            "type": ptype,
            "x": COLS//2 - 2,
            "y": -1,
            "rotation": 0,
        }
        self.hold_used = False
        if self._collides(ptype, self.current["x"], self.current["y"]):
            self.game_over = True

    def lock(self):
        shape = SHAPES[self.current["type"]]
        for dy in range(4):
            for dx in range(4):
                if shape[dy][dx]:
                    by, bx = self.current["y"]+dy, self.current["x"]+dx
                    if 0 <= by < ROWS and 0 <= bx < COLS:
                        self.board[by][bx] = self.current["type"] + 1
        self._clear_lines()
        self._spawn()

    def _clear_lines(self):
        cleared = 0
        new_board = []
        for row in self.board:
            if all(row):
                cleared += 1
            else:
                new_board.append(row)
        while len(new_board) < ROWS:
            new_board.insert(0, [0]*COLS)
        self.board = new_board
        if cleared:
            self.lines += cleared
            self.level = self.lines // 10
            points = [0, 100, 300, 500, 800]
            self.score += points[cleared] * (self.level + 1)

    def _rotate(self, shape, times):
        res = [row[:] for row in shape]
        for _ in range(times % 4):
            res = [[res[3-r][c] for r in range(4)] for c in range(4)]
        return res

    def rotate(self):
        if self.current["type"] == 1:  # O doesn't rotate
            return
        new_rot = (self.current["rotation"] + 1) % 4
        shape = self._rotate(SHAPES[self.current["type"]], new_rot)
        cx, cy = self.current["x"], self.current["y"]
        for kx, ky in KICKS:
            ok = True
            for dy in range(4):
                for dx in range(4):
                    if shape[dy][dx]:
                        bx, by = cx+dx+kx, cy+dy+ky
                        if bx < 0 or bx >= COLS or by < -HIDDEN or by >= ROWS:
                            ok = False; break
                        if by >= 0 and self.board[by][bx]:
                            ok = False; break
                if not ok:
                    break
            if ok:
                self.current["rotation"] = new_rot
                self.current["x"] = cx + kx
                self.current["y"] = cy + ky
                return

    def move(self, dx, dy):
        if not self._collides(self.current["type"], self.current["x"]+dx, self.current["y"]+dy):
            self.current["x"] += dx
            self.current["y"] += dy
            return True
        return False

    def hard_drop(self):
        while self.move(0, 1):
            self.score += 2
        self.lock()

    def soft_drop(self):
        if self.move(0, 1):
            self.score += 1

    def hold(self):
        if self.hold_used:
            return
        self.hold_used = True
        if self.held_type is None:
            self.held_type = self.current["type"]
            self._spawn()
        else:
            self.current["type"], self.held_type = self.held_type, self.current["type"]
            self.current["x"] = COLS//2 - 2
            self.current["y"] = -1
            self.current["rotation"] = 0

    def ghost_y(self):
        gy = self.current["y"]
        while not self._collides(self.current["type"], self.current["x"], gy+1):
            gy += 1
        return gy

    def drop_time(self):
        speeds = [800,720,630,550,470,380,300,220,150,100,80,60,50,40,30]
        return speeds[min(self.level, 14)]

    def render(self):
        board = [row[:] for row in self.board]
        shape = SHAPES[self.current["type"]]
        ghost_y = self.ghost_y()

        # Ghost
        for dy in range(4):
            for dx in range(4):
                if shape[dy][dx]:
                    by, bx = ghost_y+dy, self.current["x"]+dx
                    if 0 <= by < ROWS and 0 <= bx < COLS:
                        board[by][bx] = -self.current["type"]-1

        # Current
        for dy in range(4):
            for dx in range(4):
                if shape[dy][dx]:
                    by, bx = self.current["y"]+dy, self.current["x"]+dx
                    if 0 <= by < ROWS and 0 <= bx < COLS:
                        board[by][bx] = self.current["type"] + 1

        out = []
        out.append("\033[H\033[2J")
        out.append("  \033[1;37m" + "##"*COLS + "\033[0m")
        for y in range(ROWS):
            out.append("  ")
            for x in range(COLS):
                v = board[y][x]
                if v > 0:
                    out.append(COLORS[v] + "[]")
                elif v < 0:
                    out.append("\033[2m" + COLORS[-v] + "[]\033[0m")
                else:
                    out.append("\033[2m..\033[0m")
            out.append("\033[0m")
        out.append("  \033[1;37m" + "##"*COLS + "\033[0m")

        # Hold
        out.append("\n  \033[1;37m[HOLD]\033[0m\n  ")
        if self.held_type is not None:
            hshape = SHAPES[self.held_type]
            for dy in range(4):
                for dx in range(4):
                    out.append(COLORS[self.held_type+1] + ("[]" if hshape[dy][dx] else "  "))
                out.append("\033[0m\n  ")
        else:
            out.append("    \n     \n     \n     \n  ")

        # Next
        out.append("\033[1;37m[NEXT]\033[0m\n  ")
        nshape = SHAPES[self.next_type]
        for dy in range(4):
            for dx in range(4):
                out.append(COLORS[self.next_type+1] + ("[]" if nshape[dy][dx] else "  "))
            out.append("\033[0m\n  ")

        # Stats
        out.append(f"\033[1;37m\n  Score:\033[0m {self.score}")
        out.append(f"\033[1;37m\n  Level:\033[0m {self.level}")
        out.append(f"\033[1;37m\n  Lines:\033[0m {self.lines}")
        out.append("\033[1;37m\n  Controls:\033[0m")
        out.append("\033[0m\n  A/D - Move")
        out.append("\033[0m\n  S   - Soft drop")
        out.append("\033[0m\n  W   - Rotate")
        out.append("\033[0m\n  SPC - Hard drop")
        out.append("\033[0m\n  C   - Hold")
        out.append("\033[0m\n  Q   - Quit\033[0m")

        sys.stdout.write("".join(out))
        sys.stdout.flush()


def main():
    fd = sys.stdin.fileno()
    orig = termios.tcgetattr(fd)
    tty.setcbreak(fd)

    print("\033[?25l", end="", flush=True)
    game = Tetris()

    last_drop = time.monotonic()
    try:
        while not game.game_over:
            # Input
            import select
            dr, _, _ = select.select([sys.stdin], [], [], 0)
            if dr:
                c = sys.stdin.read(1)
                if c == 'q':
                    game.game_over = True
                elif c == 'a':
                    game.move(-1, 0)
                elif c == 'd':
                    game.move(1, 0)
                elif c == 's':
                    game.soft_drop()
                elif c == 'w':
                    game.rotate()
                elif c == ' ':
                    game.hard_drop()
                elif c in ('c', 'h'):
                    game.hold()

            now = time.monotonic()
            if now - last_drop >= game.drop_time() / 1000.0:
                game.soft_drop()
                last_drop = now

            game.render()
            time.sleep(0.016)
    finally:
        termios.tcsetattr(fd, termios.TCSANOW, orig)
        print("\033[?25h\033[2J\033[H", end="", flush=True)
        print(f"\033[1;31m  GAME OVER!\033[0m\n  Final Score: {game.score}\n  Press Enter to exit...", flush=True)
        try:
            tty.setcbreak(fd)
            while sys.stdin.read(1) != '\n':
                pass
        except Exception:
            pass
        termios.tcsetattr(fd, termios.TCSANOW, orig)
        print("\033[?25h", end="", flush=True)

if __name__ == "__main__":
    main()
