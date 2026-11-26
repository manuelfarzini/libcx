#include "libcx/str/string.hh"

proc short_string() noexce -> cx::str8
{
    return cx::str8_from("hello");
}

proc long_string(cx::cstring p) noexce -> cx::str8
{
    return cx::str8_from(p, 32);
}

proc sized_string(readptr p, isize n) noexce -> cx::str8
{
    return cx::str8_from(p, n);
}

proc string_len(cx::str8 const& s) noexce -> isize
{
    return len(s);
}

proc utf16_index(cx::str16 const& s, isize i) noexce -> u16
{
    return s[i];
}

proc utf8_rune_sum(cx::str8 const& s) noexce -> u64
{
    u64 sum = 0;
    for (Rune r : s) {
        sum += u64(r);
    }
    return sum;
}
