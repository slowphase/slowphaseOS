#pragma once

#include <stddef.h>
#include <stdint.h>

// Minimal VT100/xterm-subset screen emulator for the slowphaseOS SSH terminal.
// Fixed-size character grid, no heap. Colours/attributes are parsed and ignored.
class VtTerm {
public:
    static constexpr int MAX_COLS = 40;
    static constexpr int MAX_ROWS = 16;

    void reset(int cols, int rows);
    void feed(const char *data, size_t len);
    void feedByte(uint8_t c);

    int cols() const { return _cols; }
    int rows() const { return _rows; }
    int cursorX() const { return _x; }
    int cursorY() const { return _y; }
    bool cursorVisible() const { return _cursorVisible; }
    char cell(int row, int col) const { return _cells[row][col]; }
    bool rowDirty(int row) const { return _dirty[row]; }
    void clearDirty(int row) { _dirty[row] = false; }
    void markAllDirty();

private:
    enum class State : uint8_t { Normal, Esc, Csi, Osc, OscEsc, Charset, Utf8 };

    void put(char c);
    void lineFeed();
    void reverseIndex();
    void scrollUp(int top, int bottom, int n);
    void scrollDown(int top, int bottom, int n);
    void clearRange(int row, int from, int to);
    void csi(char final);
    int param(int i, int def) const;
    void clampCursor();

    char _cells[MAX_ROWS][MAX_COLS] = {};
    bool _dirty[MAX_ROWS] = {};
    int _cols = MAX_COLS, _rows = MAX_ROWS;
    int _x = 0, _y = 0, _savedX = 0, _savedY = 0;
    int _top = 0, _bottom = MAX_ROWS - 1;
    bool _wrapPending = false;
    bool _cursorVisible = true;
    State _state = State::Normal;
    int _utf8Remaining = 0;
    static constexpr int MAX_PARAMS = 8;
    int _params[MAX_PARAMS] = {};
    int _paramCount = 0;
    bool _private = false;
};
