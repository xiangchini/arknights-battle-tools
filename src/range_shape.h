#pragma once
#include <cstdlib>
#include <cstdio>

namespace attack_range {
constexpr int MaxCells = 1024;
constexpr int CoordinateLimit = 1024;
struct Cell { int row, col; };
struct Shape { int count; Cell cells[MaxCells]; };
struct View { bool valid, canRestore; int mode; char id[192]; Shape shape; };
static_assert(sizeof(Cell) == 8, "GridPosition requires two int32 fields");
inline int Index(const Shape &s, int row, int col) {
    for (int i = 0; i < s.count; ++i) if (s.cells[i].row == row && s.cells[i].col == col) return i;
    return -1;
}
inline bool Add(Shape &s, int row, int col) {
    if (row < -CoordinateLimit || row > CoordinateLimit || col < -CoordinateLimit || col > CoordinateLimit) return false;
    if (Index(s, row, col) >= 0) return true;
    if (s.count >= MaxCells) return false;
    s.cells[s.count++] = {row, col}; return true;
}
inline bool Valid(const Shape &s) {
    if (s.count < 1 || s.count > MaxCells) return false;
    for (int i = 0; i < s.count; ++i) {
        const auto c = s.cells[i];
        if (c.row < -CoordinateLimit || c.row > CoordinateLimit || c.col < -CoordinateLimit || c.col > CoordinateLimit) return false;
        for (int j = 0; j < i; ++j) if (s.cells[j].row == c.row && s.cells[j].col == c.col) return false;
    }
    return true;
}
inline bool Parse(const char *text, Shape &out) {
    Shape next = {};
    const char *p = text;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ';') ++p;
        if (!*p) break;
        char *end;
        long row = strtol(p, &end, 10);
        if (p == end || row < -CoordinateLimit || row > CoordinateLimit) return false;
        p = end; while (*p == ' ' || *p == '\t') ++p;
        if (*p++ != ',') return false;
        long col = strtol(p, &end, 10);
        if (p == end || col < -CoordinateLimit || col > CoordinateLimit || !Add(next, static_cast<int>(row), static_cast<int>(col))) return false;
        p = end; while (*p == ' ' || *p == '\t' || *p == '\r') ++p;
        if (*p && *p != '\n' && *p != ';') return false;
    }
    if (!Valid(next)) return false;
    out = next; return true;
}
inline bool Rectangle(Shape &out, int minRow, int maxRow, int minCol, int maxCol) {
    if (minRow < -CoordinateLimit || maxRow > CoordinateLimit || minCol < -CoordinateLimit || maxCol > CoordinateLimit ||
        minRow > maxRow || minCol > maxCol ||
        (static_cast<long long>(maxRow)-minRow+1)*(static_cast<long long>(maxCol)-minCol+1) > MaxCells) return false;
    Shape next = {};
    for (int row = minRow; row <= maxRow; ++row) for (int col = minCol; col <= maxCol; ++col) Add(next, row, col);
    out = next; return true;
}
} // namespace attack_range
