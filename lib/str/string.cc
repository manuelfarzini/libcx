#include "storage.hh"

namespace cx {
inline namespace str {

proc str8_clone_from(readptr src, isize n, Allocator a) noexce -> Res<str8, ErrorCode>
{
    cx_assert(n >= 0 && (n == 0 || src != null));
    if (n <= 15) {
        return {str8_from(src, n), none};
    }
    auto [ptr, err] = mem_alloc(a, n, align_of(u8), AllocFlag_None)
        or_return {str8{}, err};
    mem_move(ptr, src, n);
    return {str8_from(ptr, n), none};
}

proc str16_clone_from(readptr src, isize n, Allocator a) noexce -> Res<str16, ErrorCode>
{
    cx_assert(n >= 0 && n <= ISIZE_MAX / 2 && (n == 0 || src != null));
    if (n <= 7) {
        return {str16_from(src, n), none};
    }
    auto [ptr, err] = mem_alloc(a, n * 2, align_of(u16), AllocFlag_None)
        or_return {str16{}, err};
    mem_move(ptr, src, n * 2);
    return {str16_from(ptr, n), none};
}

proc str8_clone_from(str8 const& s, Allocator a) noexce -> Res<str8, ErrorCode>
{
    if (s.rep[15] < 0x80) {
        return {s, none};
    }
    return str8_clone_from(_str_storage(s), len(s), a);
}

proc str16_clone_from(str16 const& s, Allocator a) noexce -> Res<str16, ErrorCode>
{
    if (s.rep[7] < 0x8000) {
        return {s, none};
    }
    return str16_clone_from(_str_storage(s), len(s), a);
}

proc free(str8& s, Allocator a) noexce -> ErrorCode
{
    if (s.rep[15] >= 0x80) {
        auto [_, err] = mem_free(a, mutaptr(_str_storage(s)))
            or_return err;
    }
    s = {};
    return none;
}

proc free(str8& s, Allocator a, isize extent) noexce -> ErrorCode
{
    if (s.rep[15] >= 0x80) {
        cx_assert(extent >= len(s));
        auto [_, err] = mem_free(a, mutaptr(_str_storage(s)), extent, align_of(u8))
            or_return err;
    }
    s = {};
    return none;
}

proc free(str16& s, Allocator a) noexce -> ErrorCode
{
    if (s.rep[7] >= 0x8000) {
        auto [_, err] = mem_free(a, mutaptr(_str_storage(s)), len(s) * 2, align_of(u16))
            or_return err;
    }
    s = {};
    return none;
}

proc begin(str8 const& s) noexce -> RuneIterator<u8>
{
    isize n = len(s);
    auto p = _str_storage(s);
    auto [r, w] = n == 0 ? Res<Rune, u8>{} : _decode_utf8(p, n);
    return {p, n, r, w};
}

proc begin(str16 const& s) noexce -> RuneIterator<u16>
{
    isize n = len(s);
    auto p = _str_storage(s);
    auto [r, w] = n == 0 ? Res<Rune, u8>{} : _decode_utf16(p, n);
    return {p, n, r, w};
}

proc cx__unicode_next(RuneIterator<u8>& it) noexce -> void
{
    auto [r, w] = _decode_utf8(it.next, it.left);
    it.value = r;
    it.width = w;
}

proc cx__unicode_next(RuneIterator<u16>& it) noexce -> void
{
    auto [r, w] = _decode_utf16(it.next, it.left);
    it.value = r;
    it.width = w;
}

}  // namespace str
}  // namespace cx
