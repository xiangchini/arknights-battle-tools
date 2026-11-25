#include "range_shape.h"
#include <cassert>
#include <climits>
#include <cstring>

int main() {
    using namespace attack_range;
    Shape s = {};
    assert(Parse("0,0; -2,3\r\n 1,-4\n0,0", s));
    assert(s.count == 3 && Index(s, -2, 3) >= 0 && Index(s, 1, -4) >= 0);
    const Shape previous = s;
    const char *badInputs[] = {"", "0", "0,", ",0", "1 2", "1,2,3", "1,2garbage", "1025,0", "-1025,0", "999999999999999999999,0", "1.5,2"};
    for (const char *bad : badInputs) {
        assert(!Parse(bad, s));
        assert(!memcmp(&s, &previous, sizeof(s)));
    }
    assert(Parse("-1024,1024;1024,-1024", s) && s.count == 2);
    assert(Rectangle(s, -1, 2, -2, 1) && s.count == 16 && Index(s, 0, 0) >= 0);
    assert(!Rectangle(s, 2, 1, 0, 0) && s.count == 16);
    assert(!Rectangle(s, INT_MIN, INT_MAX, INT_MIN, INT_MAX) && s.count == 16);
    assert(Rectangle(s, 0, 31, 0, 31) && s.count == MaxCells && Valid(s));
    assert(!Add(s, 40, 40) && s.count == MaxCells);
    assert(Add(s, 0, 0) && s.count == MaxCells);
    assert(!Rectangle(s, 0, 32, 0, 32) && s.count == MaxCells);
    char text[24576] = {}; size_t used = 0;
    for (int i = 0; i < s.count; ++i)
        used += snprintf(text+used, sizeof(text)-used, "%d,%d\n", s.cells[i].row, s.cells[i].col);
    Shape parsed = {};
    assert(Parse(text, parsed) && parsed.count == MaxCells);
    strcat(text, "40,40\n");
    assert(!Parse(text, parsed) && parsed.count == MaxCells);
    Shape invalid = {}; assert(!Valid(invalid));
    invalid.count = MaxCells+1; assert(!Valid(invalid));
    invalid = {}; invalid.count = 2; assert(!Valid(invalid));
    puts("range shape tests passed");
}
