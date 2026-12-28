#include "runner.hh"

#include "libcx/concept/lifetime.hh"
#include "libcx/mem/allocator.hh"
#include "libcx/mem/common.hh"
#include "libcx/str/string.hh"

namespace cx {

static_assert(PassiveType<str8> && PassiveType<str16>);
static_assert(sizeof(str8) == 16 && sizeof(str16) == 16);
static_assert(alignof(str8) == 8 && alignof(str16) == 8);

struct StringAllocProbe
{
    isize       allocations;
    isize       frees;
    isize       size;
    isize       align;
    b32         fail;
    b32         fail_free;
    b32         matched_extent;
};

intern fn string_alloc_probe(
    mutaptr data, AllocMode mode, isize size, isize align,
    mutaptr ptr, isize old_size
) noexce -> Res<mutaptr, ErrorCode> {
    auto& p = *cast(StringAllocProbe*, data);
    if (mode == AllocMode_Alloc || mode == AllocMode_AllocNonZeroed) {
        ++p.allocations;
        if (p.fail) {
            return {null, AllocErr_Exhausted};
        }
        p.size = size;
        p.align = align;
    } else if (mode == AllocMode_Free) {
        p.matched_extent = p.size == old_size && align == 0 && size == 0;
        if (!p.matched_extent) {
            return {null, AllocErr_InvalidMode};
        }
        if (p.fail_free) {
            return {null, Err_OpFail};
        }
        ++p.frees;
    }
    auto a = heap_allocator();
    return a.call(a.data, mode, size, align, ptr, old_size);
}

intern fn representation(TestState& state) noexce -> void
{
    str8 a{};
    str16 b{};
    CX_CHECK(state, len(a) == 0 && len(b) == 0 && !(begin(a) != end(a)));
    CX_CHECK(state, len(str8_from("")) == 0 && len(str16_from(u"")) == 0);
    CX_CHECK(state, len(str8_from(null, 0)) == 0 && len(str16_from(null, 0)) == 0);
    a = str8_from("abc\0efghijklmno");
    b = str16_from(u"ab\0défg");
    CX_CHECK(state, len(a) == 15 && a[3] == 0 && a[14] == 'o');
    CX_CHECK(state, len(b) == 7 && b[2] == 0 && b[4] == 0xe9);
    auto copy = b;
    auto it = begin(b);
    CX_CHECK(state, it.next == begin(copy).next && *it == 'a');
    b = {};
    CX_CHECK(state, copy[6] == 'g');
    auto long8 = str8_from(u8"1234567890é😀!");
    auto long16 = str16_from(u"abcdef😀");
    CX_CHECK(state, len(long8) == 17 && long8[10] == 0xc3);
    CX_CHECK(state, len(long16) == 8 && long16[6] == 0xd83d && long16[7] == 0xde00);
    auto alias = str16_from(long16);
    CX_CHECK(state, begin(long16).next == begin(alias).next);
    CX_CHECK(state, !init_zero<str8>(&a, 1) && len(a) == 0);
    CX_CHECK(state, !init_zero<str16>(&copy, 1) && len(copy) == 0);
    for (isize n = 0; n <= 16; ++n) {
        auto value = str8_from("0123456789abcdef", n);
        CX_CHECK(state, len(value) == n);
        for (isize i = 0; i < n; ++i) {
            CX_CHECK(state, value[i] == u8("0123456789abcdef"[i]));
        }
    }
    for (isize n = 0; n <= 8; ++n) {
        auto value = str16_from(u"é1234567", n);
        CX_CHECK(state, len(value) == n);
        for (isize i = 0; i < n; ++i) {
            CX_CHECK(state, value[i] == u16(u"é1234567"[i]));
        }
    }
}

intern fn ownership(TestState& state) noexce -> void
{
    u8 src[] = "abcdefghijklmnop";
    u16 wide[]{65, 66, 67, 68, 69, 70, 71, 72, 0};
    cstr8 c8 = src;
    cstr16 c16 = wide;
    auto b8 = str8_from(c8);
    auto b16 = str16_from(c16);
    CX_CHECK(state, len(c8) == 16 && len(c16) == 8);
    auto short8 = str8_from(Slice<u8>{src, 15});
    auto short16 = str16_from(Slice<u16 const>{wide, 7});
    CX_CHECK(state, begin(b8).next == src && begin(b16).next == cast(u8 const*, wide));
    CX_CHECK(state, short8.ptr == src && short16.ptr == b16.ptr);
    auto alias = b8;
    CX_CHECK(state, begin(alias).next == src);

    StringAllocProbe p{};
    Allocator a{string_alloc_probe, &p};
    auto [s8, err8] = str8_clone_from(b8, a);
    CX_REQUIRE(state, !err8 && p.allocations == 1 && p.size == 16 && p.align == 1);
    CX_CHECK(state, begin(s8).next != src && s8[0] == 'a');
    CX_CHECK(state, free(s8, a) == AllocErr_InvalidMode && len(s8) == 16 && s8[0] == 'a');
    p.fail_free = true;
    CX_CHECK(state, free(s8, a, len(s8)) == Err_OpFail && len(s8) == 16);
    p.fail_free = false;
    CX_CHECK(state, !free(s8, a, len(s8)) && len(s8) == 0 && p.frees == 1 && p.matched_extent);

    auto [s16, err16] = str16_clone_from(u"abcdefgh", a);
    CX_REQUIRE(state, !err16 && p.allocations == 2 && p.size == 16 && p.align == 2);
    auto owned_alias = s16;
    CX_CHECK(state, begin(owned_alias).next == begin(s16).next);
    CX_CHECK(state, !free(s16, a) && len(s16) == 0 && p.frees == 2 && p.matched_extent);

    p.fail = true;
    auto [rejected, err] = str8_clone_from(c8, a);
    CX_CHECK(state, err == AllocErr_Exhausted && len(rejected) == 0);
    auto small = str16_clone_from(short16, a);
    CX_CHECK(state, small.e1 == AllocErr_Exhausted && len(small.e0) == 0 && p.allocations == 4);
    auto empty = str8_clone_from("", a);
    CX_CHECK(state, !empty.e1 && !len(empty.e0) && p.allocations == 4);
    p.fail = false;
    small = str16_clone_from(short16, a);
    CX_REQUIRE(state, !small.e1 && len(small.e0) == 7 && small.e0.ptr != short16.ptr);
    CX_CHECK(state, !cx_delete(small.e0, a) && p.frees == 3 && p.matched_extent);
}

template<typename S, usize N>
intern fn check_runes(TestState& state, S const& s, Rune const (&expected)[N]) noexce -> void
{
    usize i = 0;
    for (Rune r : s) {
        CX_REQUIRE(state, i < N);
        CX_CHECK(state, r == expected[i]);
        ++i;
    }
    CX_CHECK(state, i == N);
}

intern fn unicode(TestState& state) noexce -> void
{
    Rune expected[]{'A', 0, 0xe9, 0x20ac, 0x1f600, 0x10ffff};
    check_runes(state, str8_from(u8"A\0é€😀\U0010ffff"), expected);
    check_runes(state, str16_from(u"A\0é€😀\U0010ffff"), expected);
    u8 invalid[]{0x80, 0xc0, 0xaf, 0xed, 0xa0, 0x80, 0xf4, 0x90,
                 0x80, 0x80, 'X', 0xf0, 0x9f};
    Rune e = 0xfffd;
    Rune invalid8_expected[]{e, e, e, e, e, e, e, e, e, e, 'X', e, e};
    check_runes(state, str8_from(slice(invalid)), invalid8_expected);
    u16 invalid16[]{0xdc00, 0xd800, 'A', 0xd800, 0xdc00, 0xdfff, 0xdbff};
    Rune invalid16_expected[]{e, e, 'A', 0x10000, e, e};
    check_runes(state, str16_from(slice(invalid16)), invalid16_expected);
    isize count = 0;
    for (Rune r : str16_from(u"😀")) {
        CX_CHECK(state, r == 0x1f600);
        ++count;
    }
    CX_CHECK(state, count == 1);
}

}  // namespace cx

int main()
{
    cx::TestState state{};
    cx::test_run(state, "representation", cx::representation);
    cx::test_run(state, "ownership and extent", cx::ownership);
    cx::test_run(state, "Unicode iteration", cx::unicode);
    return cx::test_result(state);
}
