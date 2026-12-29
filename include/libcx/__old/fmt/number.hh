/** @file libcx/fmt/number.hh **/

#ifndef CX_FMT_NUMBER_HH
#define CX_FMT_NUMBER_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/fmt/decimal.hh"
#include "libcx/uti/tuple.hh"

namespace cx {
inline namespace fmt {

static_assert(sizeof(f64) == 8 && FLT_RADIX == 2 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024);

struct ExactDecimal
{
    char  digits[800];
    i32   len;
    i32   point;
};

// A binary64 integer significand times 2^exponent. For a negative exponent,
// 2^-k = 5^k * 10^-k. Base 10^9 limbs keep all products within u64.
fn _exact_decimal(ExactDecimal& dec, u64 significand, i32 exponent) noexce -> void
{
    if (significand == 0) {
        dec.digits[0] = '0';
        dec.len = dec.point = 1;
        return;
    }
    while (exponent < 0 && (significand & 1) == 0) {
        significand >>= 1;
        ++exponent;
    }
    cons u32 five[] = {
        1, 5, 25, 125, 625, 3125, 15625, 78125, 390625, 1953125,
        9765625, 48828125, 244140625, 1220703125,
    };
    cons u32 base = 1000000000;
    u32 limbs[90];
    i32 used = 0;
    do {
        limbs[used++] = u32(significand % base);
        significand /= base;
    } while (significand != 0);

    i32 power = exponent < 0 ? -exponent : exponent;
    while (power != 0) {
        i32 limit = exponent < 0 ? 13 : 29;
        i32 step = power < limit ? power : limit;
        u32 factor = exponent < 0 ? five[step] : u32(1) << step;
        u64 carry = 0;
        for (i32 i = 0; i < used; ++i) {
            u64 product = u64(limbs[i]) * factor + carry;
            carry = product / base;
            limbs[i] = u32(product - carry * base);
        }
        while (carry != 0) {
            limbs[used++] = u32(carry % base);
            carry /= base;
        }
        power -= step;
    }

    char first[10];
    auto head = _decimal64(first + 10, limbs[--used]);
    dec.len = i32(first + 10 - head);
    ::memcpy(dec.digits, head, dec.len);
    while (used != 0) {
        char* end = dec.digits + dec.len + 9;
        char* start = _decimal64(end, limbs[--used]);
        ::memset(dec.digits + dec.len, '0', start - (dec.digits + dec.len));
        dec.len += 9;
    }
    dec.point = dec.len + (exponent < 0 ? exponent : 0);
}

fn _round_decimal(ExactDecimal& dec, i32 keep) noexce -> void
{
    if (keep >= dec.len) {
        return;
    }
    b32 up = false;
    if (keep >= 0) {
        char next = dec.digits[keep];
        up = next > '5';
        if (next == '5') {
            up = keep > 0 && ((dec.digits[keep - 1] - '0') & 1);
            for (i32 i = keep + 1; !up && i < dec.len; ++i) {
                up = dec.digits[i] != '0';
            }
        }
    }
    if (keep <= 0) {
        dec.digits[0] = up ? '1' : '0';
        dec.len = 1;
        dec.point = up ? dec.point + 1 : 1;
        return;
    }
    dec.len = keep;
    if (up) {
        for (i32 i = keep; i > 0; --i) {
            if (dec.digits[i - 1] != '9') {
                ++dec.digits[i - 1];
                return;
            }
            dec.digits[i - 1] = '0';
        }
        dec.digits[0] = '1';
        dec.len = 1;
        ++dec.point;
    }
}

// Copies a subrange of decimal digits with implicit zeros outside the significand.
fn _decimal_span(char* dst, ExactDecimal const& dec, i32 start, i32 n) noexce -> void
{
    if (start < 0) {
        i32 zeros = -start < n ? -start : n;
        ::memset(dst, '0', zeros);
        dst += zeros;
        start += zeros;
        n -= zeros;
    }
    if (n != 0 && start < dec.len) {
        i32 copy = dec.len - start < n ? dec.len - start : n;
        ::memcpy(dst, dec.digits + start, copy);
        dst += copy;
        n -= copy;
    }
    if (n != 0) {
        ::memset(dst, '0', n);
    }
}

#if CX_HAS_INT128

// For common fixed-precision outputs, round the scaled binary rational directly.
// 53 significand bits plus 19 powers of five fit in 98 bits.
fn _fixed64(
    u64 significand, i32 exponent, i32 precision, b32 point, char* dst
) noexce -> isize {
    if (precision > 19) {
        return 0;
    }
    cons u64 five[] = {
        1, 5, 25, 125, 625, 3125, 15625, 78125, 390625, 1953125, 9765625,
        48828125, 244140625, 1220703125, 6103515625, 30517578125, 152587890625,
        762939453125, 3814697265625, 19073486328125,
    };
    i32 shift = exponent + precision;
    u128 scaled = u128(significand) * five[precision];
    if (shift >= 0) {
        if (shift >= 64 || scaled > (U64_MAX >> shift)) {
            return 0;
        }
        scaled <<= shift;
    } else if (shift > -128) {
        i32 right = -shift;
        u128 rounded = scaled >> right;
        u128 half = u128(1) << (right - 1);
        u128 rest = scaled - (rounded << right);
        scaled = rounded + (rest > half || (rest == half && (rounded & 1)));
        if (scaled > U64_MAX) {
            return 0;
        }
    } else {
        scaled = 0;
    }

    char digits[20];
    auto first = _decimal64(digits + 20, u64(scaled));
    i32 n = i32(digits + 20 - first);
    i32 whole = n - precision;
    char* p = dst;
    if (whole > 0) {
        ::memcpy(p, first, whole);
        first += whole;
        p += whole;
        n -= whole;
    } else {
        *p++ = '0';
    }
    if (precision != 0 || point) {
        *p++ = '.';
    }
    if (whole < 0) {
        ::memset(p, '0', -whole);
        p -= whole;
    }
    if (precision != 0) {
        ::memcpy(p, first, n);
        p += n;
    }
    return p - dst;
}

#endif

noinln fn _float_exact(
    u64 significand, i32 exponent, char verb, i32 precision, b32 point, char* dst
) noexce -> isize {
    ExactDecimal dec;
    _exact_decimal(dec, significand, exponent);
    b32 scientific = verb == 'e' || verb == 'E';
    if (verb == 'g' || verb == 'G') {
        i32 significant = precision == 0 ? 1 : precision;
        _round_decimal(dec, significant);
        scientific = dec.point - 1 < -4 || dec.point - 1 >= significant;
        if (!point) {
            while (dec.len > 1 && dec.digits[dec.len - 1] == '0') {
                --dec.len;
            }
            significant = dec.len;
        }
        precision = scientific ? significant - 1 : significant - dec.point;
        if (precision < 0) {
            precision = 0;
        }
    } else {
        _round_decimal(dec, scientific ? precision + 1 : dec.point + precision);
    }

    char* p = dst;
    if (scientific) {
        *p++ = dec.digits[0];
    } else if (dec.point <= 0) {
        *p++ = '0';
    } else {
        _decimal_span(p, dec, 0, dec.point);
        p += dec.point;
    }
    if (precision != 0 || point) {
        *p++ = '.';
    }
    _decimal_span(p, dec, scientific ? 1 : dec.point, precision);
    p += precision;
    if (scientific) {
        i32 exp = dec.point - 1;
        *p++ = verb == 'E' || verb == 'G' ? 'E' : 'e';
        *p++ = exp < 0 ? '-' : '+';
        char buf[4];
        auto start = _decimal64(buf + 4, u64(exp < 0 ? -exp : exp));
        if (start == buf + 3) {
            *--start = '0';
        }
        ::memcpy(p, start, buf + 4 - start);
        p += buf + 4 - start;
    }
    return p - dst;
}

CX_HIDE fn _float_digits(
    f64 value, char verb, i32 precision, b32 point, char* buf, b32 short_form
) noexce -> Res<isize, b32> {
    u64 bits;
    ::memcpy(&bits, &value, sizeof(bits));
    b32 negative = b32(bits >> 63);
    i32 biased = i32((bits >> 52) & 0x7ff);
    u64 significand = bits & ((u64(1) << 52) - 1);
    if (biased == 0x7ff) {
        b32 upper = verb == 'F' || verb == 'E' || verb == 'G';
        ::memcpy(buf, significand ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf"), 3);
        return {3, negative};
    }
    i32 exponent = -1074;
    if (biased != 0) {
        exponent = biased - 1075;
        significand |= u64(1) << 52;
    }
    if (short_form) {
#if CX_HAS_INT128
        return {_fixed64(significand, exponent, precision, point, buf), negative};
#else
        return {0, negative};
#endif
    }
    return {_float_exact(significand, exponent, verb, precision, point, buf), negative};
}

}       // namespace fmt
}       // namespace cx
#endif  // CX_FMT_NUMBER_HH
