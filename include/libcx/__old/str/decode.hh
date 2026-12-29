/** @file libcx/str/decode.hh **/

#ifndef CX_STR_DECODE_HH
#define CX_STR_DECODE_HH

#include "libcx/conf/macro.hh"
#include "libcx/uti/tuple.hh"

namespace cx {
inline namespace str {

// Decode one nonempty sequence. Invalid input consumes its first unit only.
inln fn _decode_utf8(u8 const* p, isize n) noexce -> Res<Rune, u8>
{
    u32 a = p[0];
    if (a < 0x80) {
        return {Rune(a), 1};
    }
    if (a < 0xc2 || a > 0xf4 || n < 2) {
        return {0xfffd, 1};
    }
    u32 b = p[1];
    if ((b & 0xc0) != 0x80) {
        return {0xfffd, 1};
    }
    if (a < 0xe0) {
        return {Rune(((a & 0x1f) << 6) | (b & 0x3f)), 2};
    }
    if (n < 3 || (a == 0xe0 && b < 0xa0) || (a == 0xed && b >= 0xa0)) {
        return {0xfffd, 1};
    }
    u32 c = p[2];
    if ((c & 0xc0) != 0x80) {
        return {0xfffd, 1};
    }
    if (a < 0xf0) {
        return {Rune(((a & 0xf) << 12) | ((b & 0x3f) << 6) | (c & 0x3f)), 3};
    }
    if (n < 4 || (a == 0xf0 && b < 0x90) || (a == 0xf4 && b >= 0x90)) {
        return {0xfffd, 1};
    }
    u32 d = p[3];
    if ((d & 0xc0) != 0x80) {
        return {0xfffd, 1};
    }
    return {Rune(((a & 7) << 18) | ((b & 0x3f) << 12) | ((c & 0x3f) << 6) | (d & 0x3f)), 4};
}

inln fn _decode_utf16(u8 const* p, isize n) noexce -> Res<Rune, u8>
{
    u16 a;
    ::memcpy(&a, p, sizeof(a));
    if (a < 0xd800 || a > 0xdfff) {
        return {Rune(a), 1};
    }
    if (a < 0xdc00 && n >= 2) {
        u16 b;
        ::memcpy(&b, p + 2, sizeof(b));
        if (b >= 0xdc00 && b <= 0xdfff) {
            return {Rune(0x10000 + ((a - 0xd800) << 10) + (b - 0xdc00)), 2};
        }
    }
    return {0xfffd, 1};
}

}       // namespace str
}       // namespace cx
#endif  // CX_STR_DECODE_HH
