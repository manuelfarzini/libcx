#include "number.hh"
#include "../str/storage.hh"

#include "libcx/conf/prelude.hh"
#include "libcx/io/file_stream.hh"
#include "libcx/mem/allocator.hh"

namespace cx {
inline namespace fmt {

enum FmtFlag : u8
{
    FmtFlag_Left  = 1,
    FmtFlag_Zero  = 2,
    FmtFlag_Alt   = 4,
};

struct FmtSpec
{
    isize  width;
    i32    precision;
    u8     flags;
    char   sign;
    char   verb;
};

struct FmtOutput
{
    Writer&  w;
    isize    done;
};

priv fn _emit(FmtOutput& out, readptr bytes, isize n) noexce -> b32
{
    cx_assert(n <= ISIZE_MAX - out.done);
    if (n > ISIZE_MAX - out.done) {
        return false;
    }
    auto [written, err] = write_all(out.w, bytes, n);
    out.done += written;
    return !err;
}

priv fn _repeat(FmtOutput& out, char byte, isize n) noexce -> b32
{
    if (n == 0) {
        return true;
    }
    cx_assert(n <= ISIZE_MAX - out.done);
    if (n > ISIZE_MAX - out.done) {
        return false;
    }
    auto room = writable(out.w);
    if (n <= room.len) {
        ::memset(room.ptr, byte, n);
        commit(out.w, n);
        out.done += n;
        return true;
    }
    char block[128];
    ::memset(block, byte, n < 128 ? n : 128);
    while (n != 0) {
        isize part = n < 128 ? n : 128;
        if (!_emit(out, block, part)) {
            return false;
        }
        n -= part;
    }
    return true;
}

priv fn _padding(FmtSpec spec, isize extent) noexce -> isize
{
    return spec.width > extent ? spec.width - extent : 0;
}

priv fn _sign(FmtSpec spec, b32 negative) noexce -> char
{
    return negative ? '-' : spec.sign;
}

priv fn _number(
    FmtOutput& out, FmtSpec spec, char const* prefix, isize prefix_len,
    char const* digits, isize n, isize zeros
) noexce -> b32 {
    isize pad = _padding(spec, prefix_len + n + zeros);
    if ((spec.flags & (FmtFlag_Left | FmtFlag_Zero)) == 0 && !_repeat(out, ' ', pad)) {
        return false;
    }
    if (prefix_len != 0 && !_emit(out, prefix, prefix_len)) {
        return false;
    }
    if ((spec.flags & (FmtFlag_Left | FmtFlag_Zero)) == FmtFlag_Zero) {
        zeros += pad;
    }
    if (!_repeat(out, '0', zeros) || !_emit(out, digits, n)) {
        return false;
    }
    return !(spec.flags & FmtFlag_Left) || _repeat(out, ' ', pad);
}

// The power-of-two bases use shifts; decimal consumes two digits at a time for u64.
priv fn _integer(FmtOutput& out, FmtSpec spec, FmtUInt n, b32 negative) noexce -> b32
{
    b32 pointer = spec.verb == 'p';
    i32 shift = 0;
    switch (spec.verb) {
        case 'b': shift = 1; break;
        case 'o': shift = 3; break;
        case 'x':
        case 'X':
        case 'p': shift = 4; break;
        default: break;
    }
    b32 valid = !(spec.flags & FmtFlag_Alt) || shift != 0;
    cx_assert(valid);
    if (!valid) {
        return false;
    }
#if CX_COMPILER_CLANG || CX_COMPILER_GCC
    if (shift == 0 && spec.width == 0 && spec.precision < 0 && spec.flags == 0 && n <= U64_MAX) {
        auto room = writable(out.w);
        if (room.len >= 21 && out.done <= ISIZE_MAX - 21) {
            isize size = _decimal_width64(u64(n));
            auto dst = cast(char*, room.ptr);
            if (char sign = _sign(spec, negative); sign != 0) {
                *dst = sign;
                ++size;
            }
            _decimal64(dst + size, u64(n));
            commit(out.w, size);
            out.done += size;
            return true;
        }
    }
#endif
    char buf[sizeof(FmtUInt) * 8];
    char* end = buf + sizeof(buf);
    char* p = end;
    b32 nonzero = n != 0;
    if (nonzero || spec.precision != 0 || pointer) {
        if (shift != 0) {
            auto table = spec.verb == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            u32 mask = (u32(1) << shift) - 1;
            do {
                *--p = table[u32(n) & mask];
                n >>= shift;
            } while (n != 0);
        } else {
#if CX_HAS_INT128
            while (n > U64_MAX) {
                cons u32 base = 1000000000;
                FmtUInt q = n / base;
                char* start = _decimal64(p, u64(n - q * base));
                p -= 9;
                ::memset(p, '0', start - p);
                n = q;
            }
#endif
            p = _decimal64(p, u64(n));
        }
    }
    char prefix[3];
    isize prefix_len = 0;
    if (char sign = _sign(spec, negative); sign != 0) {
        prefix[prefix_len++] = sign;
    }
    if (pointer || ((spec.flags & FmtFlag_Alt) && nonzero)) {
        prefix[prefix_len++] = '0';
        prefix[prefix_len++] = spec.verb == 'p' ? 'x' : spec.verb;
    }
    isize digits = end - p;
    isize zeros = spec.precision > digits ? spec.precision - digits : 0;
    if (spec.precision >= 0) {
        spec.flags &= ~FmtFlag_Zero;
    }
    return _number(out, spec, prefix, prefix_len, p, digits, zeros);
}

inln priv fn _emit_real(
    FmtOutput& out, FmtSpec spec, char const* digits, isize n, b32 negative
) noexce -> b32 {
    if (digits[0] >= 'A') {
        spec.flags &= ~FmtFlag_Zero;
    }
    char sign = _sign(spec, negative);
    return _number(out, spec, &sign, sign != 0, digits, n, 0);
}

noinln priv fn _real_long(FmtOutput& out, FmtSpec spec, f64 real, i32 prec) noexce -> b32
{
    char buf[FMT_FLOAT_CAP];
    auto [n, negative] = cx__float_digits(
        real, spec.verb, prec, spec.flags & FmtFlag_Alt, buf, false
    );
    return _emit_real(out, spec, buf, n, negative);
}

priv fn _real(FmtOutput& out, FmtSpec spec, f64 real) noexce -> b32
{
    i32 prec = spec.precision < 0 ? 6 : spec.precision;
#if CX_HAS_INT128
    if ((spec.verb == 'f' || spec.verb == 'F') && prec <= 19) {
        char buf[32];
        auto [n, negative] = cx__float_digits(
            real, spec.verb, prec, spec.flags & FmtFlag_Alt, buf, true
        );
        if (n != 0) {
            return _emit_real(out, spec, buf, n, negative);
        }
    }
#endif
    return _real_long(out, spec, real, prec);
}

inln priv fn _encode_rune(u8* dst, Rune r) noexce -> isize
{
    if (r >= 0 && r < 0x80) {
        dst[0] = u8(r);
        return 1;
    }
    if (r < 0 || r > 0x10ffff || (r >= 0xd800 && r <= 0xdfff)) {
        r = 0xfffd;
    }
    u32 n = u32(r);
    if (n < 0x800) {
        dst[0] = u8(0xc0 | (n >> 6));
        dst[1] = u8(0x80 | (n & 0x3f));
        return 2;
    }
    if (n < 0x10000) {
        dst[0] = u8(0xe0 | (n >> 12));
        dst[1] = u8(0x80 | ((n >> 6) & 0x3f));
        dst[2] = u8(0x80 | (n & 0x3f));
        return 3;
    }
    dst[0] = u8(0xf0 | (n >> 18));
    dst[1] = u8(0x80 | ((n >> 12) & 0x3f));
    dst[2] = u8(0x80 | ((n >> 6) & 0x3f));
    dst[3] = u8(0x80 | (n & 0x3f));
    return 4;
}

inln priv fn _text_flags(FmtSpec spec) noexce -> b32
{
    return spec.sign == 0 && (spec.flags & (FmtFlag_Zero | FmtFlag_Alt)) == 0;
}

inln priv fn _ascii_prefix(u8 const* bytes, isize n) noexce -> isize
{
    isize i = 0;
    while (n - i >= 8) {
        u64 word;
        ::memcpy(&word, bytes + i, sizeof(word));
        if (word & 0x8080808080808080ull) {
            break;
        }
        i += 8;
    }
    while (i < n && bytes[i] < 0x80) {
        ++i;
    }
    return i;
}

priv fn _text8(FmtOutput& out, FmtSpec spec, u8 const* bytes, isize n) noexce -> b32
{
    isize pad = 0;
    if (spec.width != 0 || spec.precision >= 0) {
        isize end = 0;
        isize runes = 0;
        while (end < n && (spec.precision < 0 || runes < spec.precision)) {
            end += _decode_utf8(bytes + end, n - end).e1;
            ++runes;
        }
        n = end;
        pad = _padding(spec, runes);
    }
    if ((spec.flags & FmtFlag_Left) == 0 && !_repeat(out, ' ', pad)) {
        return false;
    }
    isize start = 0;
    for (isize i = 0; i < n;) {
        i += _ascii_prefix(bytes + i, n - i);
        if (i == n) {
            break;
        }
        auto [r, width] = _decode_utf8(bytes + i, n - i);
        if (r == 0xfffd && width == 1) {
            if (!_emit(out, bytes + start, i - start) || !_emit(out, "\xef\xbf\xbd", 3)) {
                return false;
            }
            start = i + 1;
        }
        i += width;
    }
    if (start != n && !_emit(out, bytes + start, n - start)) {
        return false;
    }
    return !(spec.flags & FmtFlag_Left) || _repeat(out, ' ', pad);
}

priv fn _text16(FmtOutput& out, FmtSpec spec, str16 const& s) noexce -> b32
{
    isize n = len(s);
    auto bytes = _str_storage(s);
    isize pad = 0;
    if (spec.width != 0 || spec.precision >= 0) {
        isize end = 0;
        isize runes = 0;
        while (end < n && (spec.precision < 0 || runes < spec.precision)) {
            end += _decode_utf16(bytes + end * 2, n - end).e1;
            ++runes;
        }
        n = end;
        pad = _padding(spec, runes);
    }
    if ((spec.flags & FmtFlag_Left) == 0 && !_repeat(out, ' ', pad)) {
        return false;
    }
    u8 chunk[256];
    isize used = 0;
    for (isize i = 0; i < n;) {
        if (used > isize(sizeof(chunk)) - 4) {
            if (!_emit(out, chunk, used)) {
                return false;
            }
            used = 0;
        }
        auto [r, width] = _decode_utf16(bytes + i * 2, n - i);
        used += _encode_rune(chunk + used, r);
        i += width;
    }
    return _emit(out, chunk, used) && (!(spec.flags & FmtFlag_Left) || _repeat(out, ' ', pad));
}

priv fn _rune(FmtOutput& out, FmtSpec spec, FmtUInt n, b32 negative) noexce -> b32
{
    b32 valid = _text_flags(spec) && spec.precision < 0;
    cx_assert(valid);
    if (!valid) {
        return false;
    }
    u8 bytes[4];
    isize size = _encode_rune(bytes, negative || n > 0x10ffff ? 0xfffd : Rune(n));
    return _text8(out, spec, bytes, size);
}

priv fn _boolean(FmtOutput& out, FmtSpec spec, b32 value) noexce -> b32
{
    b32 valid = _text_flags(spec) && spec.precision < 0;
    cx_assert(valid);
    if (!valid) {
        return false;
    }
    return _text8(out, spec, cast(u8 const*, value ? "true" : "false"), value ? 4 : 5);
}

struct FmtCustomSink
{
    FmtOutput&  out;
    ErrorCode   err;
};

// Latch the first interruption even if the hook ignores the result of a write.
priv fn _custom_write(mutaptr data, readptr src, isize size) noexce -> Res<isize, ErrorCode>
{
    auto& sink = *cast(FmtCustomSink*, data);
    if (sink.err) {
        return {0, sink.err};
    }
    auto& out = sink.out;
    cx_assert(size <= ISIZE_MAX - out.done);
    if (size > ISIZE_MAX - out.done) {
        sink.err = Err_InvalidArg;
        return {0, sink.err};
    }
    auto [n, err] = write(out.w, src, size);
    out.done += n;
    sink.err = err;
    return {n, err};
}

priv fn _render(FmtOutput& out, FmtSpec spec, FmtArg const& arg) noexce -> b32
{
    char verb = spec.verb;
    switch (arg.kind) {
        case FmtKind_Integer:
            if (verb == 'c') {
                return _rune(out, spec, arg.value.number, arg.negative);
            }
            if (verb == 't') {
                return _boolean(out, spec, arg.value.number != 0);
            }
            if (verb == 'v' || verb == 'd' || verb == 'b' ||
                verb == 'o' || verb == 'x' || verb == 'X')
            {
                return _integer(out, spec, arg.value.number, arg.negative);
            }
            break;
        case FmtKind_Rune:
            if (verb == 'v' || verb == 'c') {
                return _rune(out, spec, arg.value.number, false);
            }
            break;
        case FmtKind_Bool:
            if (verb == 'v' || verb == 't') {
                return _boolean(out, spec, arg.value.number != 0);
            }
            break;
        case FmtKind_Float:
            if (verb == 'v') {
                spec.verb = 'g';
            }
            if (verb == 'v' || verb == 'f' || verb == 'F' || verb == 'e' ||
                verb == 'E' || verb == 'g' || verb == 'G')
            {
                return _real(out, spec, arg.value.real);
            }
            break;
        case FmtKind_Pointer:
            if ((verb == 'v' || verb == 'p') && spec.sign == 0 && spec.precision < 0 &&
                (spec.flags & FmtFlag_Alt) == 0)
            {
                spec.verb = 'p';
                return _integer(out, spec, arg.value.number, false);
            }
            break;
        case FmtKind_Str8:
            if ((verb == 'v' || verb == 's') && _text_flags(spec)) {
                auto& s = arg.value.text8;
                return _text8(out, spec, _str_storage(s), len(s));
            }
            break;
        case FmtKind_Str16:
            if ((verb == 'v' || verb == 's') && _text_flags(spec)) {
                return _text16(out, spec, arg.value.text16);
            }
            break;
        case FmtKind_CStr8:
        case FmtKind_CStr16:
        case FmtKind_CChar16:
        case FmtKind_CWide: {
            auto ptr = arg.value.ptr;
            if (verb == 'p' && spec.sign == 0 && spec.precision < 0 &&
                (spec.flags & FmtFlag_Alt) == 0)
            {
                return _integer(out, spec, FmtUInt(uptr(ptr)), false);
            }
            if ((verb != 'v' && verb != 's') || !_text_flags(spec)) {
                break;
            }
            if (arg.kind == FmtKind_CStr8) {
                return _text8(out, spec, cast(u8 const*, ptr), len(cast(cstr8, ptr)));
            }
            if (arg.kind == FmtKind_CStr16) {
                return _text16(out, spec, str16_from(cast(u16 const*, ptr)));
            }
            if (arg.kind == FmtKind_CChar16) {
                return _text16(out, spec, str16_from(cast(char16_t const*, ptr)));
            }
            auto wide = cast(wchar_t const*, ptr);
            isize n = 0;
            if (wide != null) {
                while (wide[n] != 0) {
                    ++n;
                }
            }
            return _text16(out, spec, str16_from(wide, n));
        }
        case FmtKind_Custom:
            if (verb == 'v' && spec.width == 0 && spec.precision < 0 && _text_flags(spec) &&
                spec.flags == 0)
            {
                FmtCustomSink sink{out, none};
                auto proxy = writer(_custom_write, &sink);
                [[maybe_unused]] isize start = out.done;
                [[maybe_unused]] isize n = arg.value.custom.call(proxy, arg.value.custom.value);
                cx_assert(n == out.done - start);
                return !sink.err;
            }
            break;
    }
    cx_assert(false && "Unsupported verb, flags, or argument for this formatting field");
    return false;
}

priv fn _parse_number(u8 const* text, isize n, isize& i, isize max) noexce -> isize
{
    isize value = 0;
    while (i < n && text[i] >= '0' && text[i] <= '9') {
        isize digit = text[i++] - '0';
        if (value > (max - digit) / 10) {
            return -1;
        }
        value = value * 10 + digit;
    }
    return value;
}

priv fn _parse(u8 const* text, isize n, isize& i) noexce -> FmtSpec
{
    FmtSpec spec{0, -1, 0, 0, 0};
    while (i < n) {
        u8 c = text[i];
        if (c == '-') {
            spec.flags |= FmtFlag_Left;
        } else if (c == '0') {
            spec.flags |= FmtFlag_Zero;
        } else if (c == '#') {
            spec.flags |= FmtFlag_Alt;
        } else if (c == '+' || c == ' ') {
            if (spec.sign != '+') {
                spec.sign = char(c);
            }
        } else {
            break;
        }
        ++i;
    }
    spec.width = _parse_number(text, n, i, ISIZE_MAX);
    if (spec.width < 0) {
        return spec;
    }
    if (i < n && text[i] == '.') {
        ++i;
        isize p = _parse_number(text, n, i, FMT_MAX_PRECISION);
        if (p < 0) {
            return spec;
        }
        spec.precision = i32(p);
    }
    if (i < n) {
        spec.verb = char(text[i++]);
    }
    return spec;
}

priv fn _format(
    FmtOutput& out, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> b32 {
    cons FmtSpec plain{0, -1, 0, 0, 'v'};
    if (pattern == null) {
        for (isize i = 0; i < args.len; ++i) {
            if ((i != 0 && !_emit(out, " ", 1)) || !_render(out, plain, args.ptr[i])) {
                return false;
            }
        }
    } else {
        auto text = _str_storage(*pattern);
        isize n = len(*pattern);
        isize arg = 0;
        for (isize i = 0; i < n;) {
            isize start = i;
            while (i < n && text[i] != '%') {
                ++i;
            }
            if (i != start && !_text8(out, plain, text + start, i - start)) {
                return false;
            }
            if (i == n) {
                break;
            }
            ++i;
            if (i < n && text[i] == '%') {
                if (!_emit(out, "%", 1)) {
                    return false;
                }
                ++i;
            } else {
                auto spec = _parse(text, n, i);
                cx_assert(spec.verb != 0 && arg < args.len);
                if (!spec.verb || arg == args.len || !_render(out, spec, args.ptr[arg++])) {
                    return false;
                }
            }
        }
        cx_assert(arg == args.len);
        if (arg != args.len) {
            return false;
        }
    }
    return !newline || _emit(out, "\n", 1);
}

proc cx__format(
    Writer& w, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> isize {
    FmtOutput out{w, 0};
    if (!_format(out, pattern, args, newline) && w.call == _custom_write) {
        auto& sink = *cast(FmtCustomSink*, w.data);
        if (!sink.err) {
            sink.err = Err_InvalidArg;
        }
    }
    return out.done;
}

proc cx__format(
    FmtFile target, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> isize {
    u8 scratch[1024];
    FileWriter file;
    init_file_writer(file, target.io, target.file, slice(scratch));
    FmtOutput out{file.writer, 0};
    if (_format(out, pattern, args, newline)) {
        // Whether or not the drain finishes, len is the suffix the backend did not accept.
        flush(file.writer);
    }
    return out.done - file.writer.len;
}

proc cx__format(
    Io io, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> isize {
    auto [file, err] = standard_file(io, FileStandard_Output)
        or_return 0;
    return cx__format(FmtFile{io, file}, pattern, args, newline);
}

proc cx__format(
    Slice<u8> buf, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> str8 {
    auto w = memory_writer(buf);
    FmtOutput out{w, 0};
    _format(out, pattern, args, newline);
    return str8_from(buf.ptr, w.len);
}

struct FmtBuilder
{
    Allocator  alc;
    u8*        buf;
    isize      len;
    isize      cap;
    b32        failed;
    u8         small[15];
};

onedef cons isize FMT_GROWTH_THRESHOLD = 512 * 1024;

priv cons fn _grown_capacity(isize cap, isize required) noexce -> isize
{
    isize step = cap < FMT_GROWTH_THRESHOLD ? cap : cap / 4;
    if (cap > ISIZE_MAX - step) {
        return required;
    }
    isize grown = cap + step;
    return grown > required ? grown : required;
}

static_assert(_grown_capacity(ISIZE_MAX - 9, ISIZE_MAX - 8) == ISIZE_MAX - 8);

priv fn _append_bytes(mutaptr data, readptr src, isize n) noexce -> Res<isize, ErrorCode>
{
    auto& b = *cast(FmtBuilder*, data);
    isize room = b.cap - b.len;
    ErrorCode err = none;
    if (n > room) {
        isize required = b.len + n;
        isize old_cap = b.buf == null ? 0 : b.cap;
        isize cap = _grown_capacity(old_cap, required);
        auto [ptr, resize_err] =
            mem_resize(b.alc, b.buf, old_cap, cap, align_of(u8), AllocFlag_None);
        if (resize_err) {
            // Preserve the existing allocation and append only what still fits.
            b.failed = true;
            err = resize_err;
            n = room;
        } else {
            if (b.buf == null && b.len != 0) {
                mem_move(ptr, b.small, b.len);
            }
            b.buf = byteptr(ptr);
            b.cap = cap;
        }
    }
    if (n != 0) {
        auto dst = b.buf == null ? b.small : b.buf;
        mem_move(dst + b.len, src, n);
        b.len += n;
    }
    return {n, err};
}

proc cx__format(
    Allocator a, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> str8 {
    FmtBuilder b{a, null, 0, sizeof(FmtBuilder::small), false, {}};
    u8 scratch[4096];
    auto w = writer(_append_bytes, &b, slice(scratch));
    FmtOutput out{w, 0};
    _format(out, pattern, args, newline);
    if (b.len == 0) {
        if (w.len <= b.cap) {
            return str8_from(scratch, w.len);
        }
        auto [s, err] = str8_clone_from(scratch, w.len, a)
            or_return str8_from(scratch, b.cap);
        return s;
    }
    if (!b.failed) {
        flush(w);
    }
    return str8_from(b.buf == null ? b.small : b.buf, b.len);
}

}  // namespace fmt
}  // namespace cx
