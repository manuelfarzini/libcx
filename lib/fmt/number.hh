#ifndef CX_IMPL_FMT_NUMBER_HH
#define CX_IMPL_FMT_NUMBER_HH

#include "libcx/fmt/fmt.hh"

namespace cx {
inline namespace fmt {

onedef cons i32 FMT_MAX_PRECISION = 1024;
onedef cons i32 FMT_FLOAT_CAP = 310 + FMT_MAX_PRECISION + 8;

#if CX_COMPILER_CLANG || CX_COMPILER_GCC
inln priv fn _decimal_width64(u64 n) noexce -> i32
{
    cons u64 powers[] = {
        1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000, 1000000000,
        10000000000, 100000000000, 1000000000000, 10000000000000, 100000000000000,
        1000000000000000, 10000000000000000, 100000000000000000,
        1000000000000000000, 10000000000000000000ull,
    };
    i32 estimate = ((64 - __builtin_clzll(n | 1)) * 1233) >> 12;
    return estimate + (n >= powers[estimate] || n == 0);
}
#endif

// Writes backwards and returns the first digit. The caller supplies room for the result.
inln priv fn _decimal64(char* end, u64 n) noexce -> char*
{
    cons char pairs[] =
        "0001020304050607080910111213141516171819"
        "2021222324252627282930313233343536373839"
        "4041424344454647484950515253545556575859"
        "6061626364656667686970717273747576777879"
        "8081828384858687888990919293949596979899";
    while (n >= 100) {
        u64 q = n / 100;
        end -= 2;
        ::memcpy(end, pairs + (n - q * 100) * 2, 2);
        n = q;
    }
    if (n >= 10) {
        end -= 2;
        ::memcpy(end, pairs + n * 2, 2);
    } else {
        *--end = char('0' + n);
    }
    return end;
}

CX_HIDE proc cx__float_digits(
    f64 value, char verb, i32 precision, b32 point, char* buf, b32 short_form
) noexce -> Res<isize, b32>;

}       // namespace fmt
}       // namespace cx
#endif  // CX_IMPL_FMT_NUMBER_HH
