#include "libcx/str/string.hh"

[[gnu::used]] fn short_string() noexce -> cx::str8
{
    return cx::str8_from("hello");
}

[[gnu::used]] fn long_string(cx::cstring p) noexce -> cx::str8
{
    return cx::str8_from(p, 32);
}

[[gnu::used]] fn sized_string(readptr p, isize n) noexce -> cx::str8
{
    return cx::str8_from(p, n);
}

[[gnu::used]] fn string_len(cx::str8 const& s) noexce -> isize
{
    return len(s);
}

[[gnu::used]] fn utf16_index(cx::str16 const& s, isize i) noexce -> u16
{
    return s[i];
}

[[gnu::used]] fn utf8_rune_sum(cx::str8 const& s) noexce -> u64
{
    u64 sum = 0;
    for (Rune r : s) {
        sum += u64(r);
    }
    return sum;
}
