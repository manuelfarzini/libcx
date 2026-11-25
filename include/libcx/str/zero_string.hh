/** @file libcx/str/zero_string.hh **/
#ifndef CX_STR_ZERO_STRING_HH
#define CX_STR_ZERO_STRING_HH
#include <libcx/uti/utilities.hh>
#include <libcx/uti/iterator.hh>

namespace cx {
inline namespace str {

template<usize N>
struct ZeroString;
CX_CONCEPT_GEN_TEMPL(ZeroString, is_zero_string, CZeroString, usize N, N);
#define Zero_String cx::str::CZeroString auto

/**
    A fixed-size character array with a zero terminator.
    @par
    - `N`: the number of characters in the array including the terminator.
    @rep
    - `buf`: the character storage.
    - `len`: the array size including the terminator.
    @inv
    - `buf[len - 1]` is the zero terminator.
**/
template<usize N>
struct ZeroString
{
    CX_DEFINE_MEMBER_TYPES(char, usize);
    using Self = ZeroString<N>;

    char buf[N] = {};
    onedef glob cons usize len = N;

    inln cons fn operator[](usize const idx) noexce -> char&
    {
        return buf[idx];
    }
    inln cons fn operator[](usize const idx) const noexce -> char
    {
        return buf[idx];
    }

    // inln cons operator std::string_view() const noexce { return {buf, len}; }

    inln cons fn begin() noexce -> Iter
    {
        return buf;
    }
    inln cons fn begin() const noexce -> Kter
    {
        return buf;
    }
    inln cons fn rbegin() noexce -> Rter
    {
        return uti::rev_iterator(buf);
    }
    inln cons fn rbegin() const noexce -> KRter
    {
        return uti::rev_iterator(buf);
    }
    inln cons fn end() noexce -> Iter
    {
        return buf + len;
    }
    inln cons fn end() const noexce -> Kter
    {
        return buf;
    }
};
template<usize N>
ZeroString(char const (&)[N]) -> ZeroString<N>;

/**
    Copies the non-terminating characters of a literal into `dst`.
    @par
    - `N`: the source literal size including its terminator.
    @arg
    - `dst`: the destination zero string.
    - `src`: the source literal.
    - `i`: the destination index, advanced by the number of copied characters.
**/
template<usize N>
inln comp fn priv__zs_copy_advance(
    CZeroString auto& dst,
    char const (&src)[N],
    usize& i
) noexce -> void {
    for (usize j = 0; j < N - 1; j++) {
        dst[i++] = src[j];
    }
}

/**
    Concatenates string literals into one zero-terminated string.
    @par
    - `Ns`: the sizes of the source literals including their terminators.
    @arg
    - `srcs`: the string literals to concatenate.
    @ret
    - A zero string containing all source characters and one final terminator.
**/
template<usize... Ns>
comp fn zs_create(char const (&... srcs)[Ns]) noexce -> CZeroString auto
{
    ZeroString<(1 + ... + Ns) - sizeof...(Ns)> res{};
    usize i = 0;
    ((priv__zs_copy_advance<Ns>(res, srcs, i)), ...);
    res[i] = '\0';
    return res;
}

/**
    Copies the non-terminating characters of a zero string into `dst`.
    @arg
    - `dst`: the destination zero string.
    - `src`: the source zero string.
    - `i`: the destination index, advanced by the number of copied characters.
**/
inln comp fn priv__zs_copy_advance(
    CZeroString auto&        dst,
    CZeroString auto const&  src,
    usize&                   i
) noexce -> void {
    for (usize j = 0; j < src.len - 1; j++) {
        dst[i++] = src[j];
    }
}

/**
    Concatenates zero strings into one zero-terminated string.
    @par
    - `Zs`: the zero strings to concatenate.
    @ret
    - A zero string containing all source characters and one final terminator.
**/
template<ZeroString... Zs>
comp fn zs_create() noexce -> Zero_String
{
    ZeroString<(1 + ... + Zs.len) - sizeof...(Zs)> res{};
    usize i = 0;
    ((priv__zs_copy_advance(res, Zs, i)), ...);
    res[i] = '\0';
    return res;
}

/**
    Creates a zero string containing the first `M` characters of `Z`.
    @par
    - `Z`: the source zero string.
    - `M`: the result size including its terminator.
    @ret
    - A zero string of size `M` with a final zero terminator.
    @req
    - `M` is positive and less than `Z.len`.
**/
template<ZeroString Z, usize M>
    requires(M < Z.len)
comp fn zs_create() noexce -> Zero_String
{
    ZeroString<M> res{};
    for (usize i = 0; i < M - 1; i++) {
        res[i] = Z[i];
    }
    res[M - 1] = '\0';
    return res;
}

// inln cons fn format_as(Zero_String const& z) noexce -> fmt::string_view
// {
//     return {z.buf, z.len};
// }

CX_BASIC_TYPE_ASSERT(ZeroString<8>);
CX_TRIVIAL_TYPE_ASSERT(ZeroString<16>);
static_assert(sizeof(ZeroString<32>) == 32);
static_assert(sizeof(ZeroString{"Heisenberg"}) == 11);
static_assert(sizeof(zs_create("Heisenberg")) == 11);
static_assert(sizeof(zs_create<ZeroString{"Heisenberg"}>()) == 11);
// static_assert(cx::CStringLike<cx::str::ZeroString<16>>);
#ifdef CX_TEST_ZERO_STRING
fn test_zero_string->void()
{
    using CX;
    Zero_String z = zs_create("Heisenberg");
    auto* it = uti::beg(z);
}
#endif
}       // namespace str
}       // namespace cx
#endif  // CX_STR_ZERO_STRING_HH
