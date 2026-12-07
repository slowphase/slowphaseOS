#include "vt_term.h"

#include <string.h>

void VtTerm::reset(int cols, int rows) {
    _cols = cols < 1 ? 1 : (cols > MAX_COLS ? MAX_COLS : cols);
    _rows = rows < 1 ? 1 : (rows > MAX_ROWS ? MAX_ROWS : rows);
    memset(_cells, ' ', sizeof(_cells));
    _x = _y = _savedX = _savedY = 0;
    _top = 0;
    _bottom = _rows - 1;
    _wrapPending = false;
    _cursorVisible = true;
    _state = State::Normal;
    _utf8Remaining = 0;
    _paramCount = 0;
    _private = false;
    markAllDirty();
}

void VtTerm::markAllDirty() {
    for (int r = 0; r < MAX_ROWS; ++r) _dirty[r] = true;
}

void VtTerm::feed(const char *data, size_t len) {
    for (size_t i = 0; i < len; ++i) feedByte(static_cast<uint8_t>(data[i]));
}

void VtTerm::clampCursor() {
    if (_x < 0) _x = 0;
    if (_x >= _cols) _x = _cols - 1;
    if (_y < 0) _y = 0;
    if (_y >= _rows) _y = _rows - 1;
}

void VtTerm::clearRange(int row, int from, int to) {
    if (row < 0 || row >= _rows) return;
    if (from < 0) from = 0;
    if (to > _cols) to = _cols;
    if (from >= to) return;
    memset(&_cells[row][from], ' ', to - from);
    _dirty[row] = true;
}

void VtTerm::scrollUp(int top, int bottom, int n) {
    if (n <= 0) return;
    if (n > bottom - top + 1) n = bottom - top + 1;
    for (int r = top; r <= bottom - n; ++r) memcpy(_cells[r], _cells[r + n], MAX_COLS);
    for (int r = bottom - n + 1; r <= bottom; ++r) memset(_cells[r], ' ', MAX_COLS);
    for (int r = top; r <= bottom; ++r) _dirty[r] = true;
}

void VtTerm::scrollDown(int top, int bottom, int n) {
    if (n <= 0) return;
    if (n > bottom - top + 1) n = bottom - top + 1;
    for (int r = bottom; r >= top + n; --r) memcpy(_cells[r], _cells[r - n], MAX_COLS);
    for (int r = top; r < top + n; ++r) memset(_cells[r], ' ', MAX_COLS);
    for (int r = top; r <= bottom; ++r) _dirty[r] = true;
}

void VtTerm::lineFeed() {
    _wrapPending = false;
    if (_y == _bottom) scrollUp(_top, _bottom, 1);
    else if (_y < _rows - 1) ++_y;
}

void VtTerm::reverseIndex() {
    _wrapPending = false;
    if (_y == _top) scrollDown(_top, _bottom, 1);
    else if (_y > 0) --_y;
}

void VtTerm::put(char c) {
    if (_wrapPending) {
        _x = 0;
        lineFeed();
    }
    _cells[_y][_x] = c;
    _dirty[_y] = true;
    if (_x == _cols - 1) _wrapPending = true;
    else ++_x;
}

int VtTerm::param(int i, int def) const {
    if (i >= _paramCount || _params[i] <= 0) return def;
    return _params[i];
}

void VtTerm::csi(char f) {
    const int n = param(0, 1);
    if (_private) {
        if ((f == 'h' || f == 'l') && _paramCount > 0 && _params[0] == 25) _cursorVisible = (f == 'h');
        return; // other private modes (alt screen, bracketed paste...) are ignored
    }
    switch (f) {
        case 'A': _y -= n; if (_y < _top && _y + n >= _top) _y = _top; break;
        case 'B': _y += n; if (_y > _bottom && _y - n <= _bottom) _y = _bottom; break;
        case 'C': _x += n; break;
        case 'D': _x -= n; break;
        case 'E': _y += n; _x = 0; break;
        case 'F': _y -= n; _x = 0; break;
        case 'G': case '`': _x = n - 1; break;
        case 'd': _y = n - 1; break;
        case 'H': case 'f': _y = param(0, 1) - 1; _x = param(1, 1) - 1; break;
        case 'J': {
            const int mode = _paramCount ? _params[0] : 0;
            if (mode == 0) {
                clearRange(_y, _x, _cols);
                for (int r = _y + 1; r < _rows; ++r) clearRange(r, 0, _cols);
            } else if (mode == 1) {
                for (int r = 0; r < _y; ++r) clearRange(r, 0, _cols);
                clearRange(_y, 0, _x + 1);
            } else {
                for (int r = 0; r < _rows; ++r) clearRange(r, 0, _cols);
            }
            break;
        }
        case 'K': {
            const int mode = _paramCount ? _params[0] : 0;
            if (mode == 0) clearRange(_y, _x, _cols);
            else if (mode == 1) clearRange(_y, 0, _x + 1);
            else clearRange(_y, 0, _cols);
            break;
        }
        case 'X': clearRange(_y, _x, _x + n); break;
        case 'P': {
            const int count = n > _cols - _x ? _cols - _x : n;
            memmove(&_cells[_y][_x], &_cells[_y][_x + count], _cols - _x - count);
            memset(&_cells[_y][_cols - count], ' ', count);
            _dirty[_y] = true;
            break;
        }
        case '@': {
            const int count = n > _cols - _x ? _cols - _x : n;
            memmove(&_cells[_y][_x + count], &_cells[_y][_x], _cols - _x - count);
            memset(&_cells[_y][_x], ' ', count);
            _dirty[_y] = true;
            break;
        }
        case 'L': if (_y >= _top && _y <= _bottom) scrollDown(_y, _bottom, n); break;
        case 'M': if (_y >= _top && _y <= _bottom) scrollUp(_y, _bottom, n); break;
        case 'S': scrollUp(_top, _bottom, n); break;
        case 'T': scrollDown(_top, _bottom, n); break;
        case 'r': {
            int top = param(0, 1) - 1, bottom = param(1, _rows) - 1;
            if (bottom >= _rows) bottom = _rows - 1;
            if (top < bottom) { _top = top; _bottom = bottom; }
            else { _top = 0; _bottom = _rows - 1; }
            _x = 0; _y = 0;
            break;
        }
        case 's': _savedX = _x; _savedY = _y; break;
        case 'u': _x = _savedX; _y = _savedY; break;
        default: break; // m (colours), h/l, n, c, t ... ignored
    }
    _wrapPending = false;
    clampCursor();
}

void VtTerm::feedByte(uint8_t c) {
    switch (_state) {
        case State::Utf8:
            if ((c & 0xC0) == 0x80) {
                if (--_utf8Remaining == 0) _state = State::Normal;
                return;
            }
            _state = State::Normal; // malformed: reprocess as a new byte
            break;
        case State::Esc:
            _state = State::Normal;
            switch (c) {
                case '[':
                    _state = State::Csi;
                    _paramCount = 0;
                    _private = false;
                    for (int &p : _params) p = 0;
                    return;
                case ']': _state = State::Osc; return;
                case '(': case ')': case '*': case '+': _state = State::Charset; return;
                case '7': _savedX = _x; _savedY = _y; return;
                case '8': _x = _savedX; _y = _savedY; clampCursor(); return;
                case 'M': reverseIndex(); return;
                case 'D': lineFeed(); return;
                case 'E': _x = 0; lineFeed(); return;
                case 'c': reset(_cols, _rows); return;
                default: return;
            }
        case State::Charset: _state = State::Normal; return;
        case State::Osc:
            if (c == 0x07) _state = State::Normal;
            else if (c == 0x1B) _state = State::OscEsc;
            return;
        case State::OscEsc: _state = (c == '\\') ? State::Normal : State::Osc; return;
        case State::Csi:
            if (c >= '0' && c <= '9') {
                if (_paramCount == 0) _paramCount = 1;
                int &p = _params[_paramCount - 1];
                if (p < 10000) p = p * 10 + (c - '0');
                return;
            }
            if (c == ';') {
                if (_paramCount == 0) _paramCount = 1;
                if (_paramCount < MAX_PARAMS) _params[_paramCount++] = 0;
                return;
            }
            if (c == '?' || c == '>' || c == '=') { _private = true; return; }
            if (c >= 0x40 && c <= 0x7E) { _state = State::Normal; csi(static_cast<char>(c)); return; }
            if (c == 0x1B) { _state = State::Esc; return; }
            if (c < 0x20) break; // control inside CSI: execute below, stay in CSI
            return;              // intermediate bytes ignored
        case State::Normal: break;
    }

    if (c >= 0x20 && c < 0x7F) { put(static_cast<char>(c)); return; }
    if (c >= 0xC0 && c < 0xF8) { // UTF-8 lead byte: show one placeholder, skip the rest
        put('?');
        _utf8Remaining = c >= 0xF0 ? 3 : (c >= 0xE0 ? 2 : 1);
        _state = State::Utf8;
        return;
    }
    switch (c) {
        case '\r': _x = 0; _wrapPending = false; break;
        case '\n': case 0x0B: case 0x0C: lineFeed(); break;
        case '\b': if (_wrapPending) _wrapPending = false; else if (_x > 0) --_x; break;
        case '\t': { int t = (_x / 8 + 1) * 8; _x = t >= _cols ? _cols - 1 : t; _wrapPending = false; break; }
        case 0x1B: _state = State::Esc; break;
        default: break; // BEL, NUL, stray bytes
    }
}
