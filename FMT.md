# Strings and formatting

Include `libcx/str/string.hh` and link `libcx_str` for strings, or include
`libcx/fmt/fmt.hh` and link `libcx_fmt` for formatting. The CMake formatting target
also links `libcx_str` and `libcx_io`.

## Strings

`cstr8` and `cstr16` are `u8*` and `u16*` aliases for NUL-terminated sequences.
`str8` and `str16` are immutable-by-contract, trivially copyable aggregates, both
16 bytes and aligned to 8 on the supported 64-bit little-endian targets.

| Bytes | Short `str8` | Short `str16` | Long (either type) |
| --- | --- | --- | --- |
| 0–7 | Code units | Code units | `mutaptr` object representation |
| 8–13 | Code units | Code units | Low bytes of the length |
| 14–15 | Last byte and direct length | Direct length as one `u16` | High bytes of the length, bit 63 set |

The final byte's top bit discriminates short from long. The low 63 bits of the
long length word store the code-unit count. Strings have no stored ownership or
capacity. An all-zero object is empty. A full short string has 15 bytes (`str8`)
or seven code units (`str16`) and does not need a terminator.

- `str8_from` and `str16_from` accept a pointer and code-unit count, a
  NUL-terminated pointer, a compatible `Slice`, a terminated array or literal,
  or a string of the same type. Array overloads exclude only the final NUL.
  Use a slice or explicit length for a nonterminated array. Pointer overloads
  with no length stop at the first NUL and treat null as empty.
- `str8_clone_from(source, allocator)` and `str16_clone_from(source, allocator)`
  take the same source forms, with the allocator last. The pointer/count form
  takes `(ptr, count, allocator)`. Short construction and cloning copy inline
  without allocation. Long `*_from` borrows; long `*_clone_from` owns an exact
  allocation and fails with an empty string and the allocator error.
- `free(s, allocator)` resets inline strings without calling the allocator.
  For an owned long string, it supplies the byte extent (`len(s)` or
  `2 * len(s)`) and requested alignment (1 or 2). Failed release leaves `s`
  unchanged. Never free borrowed storage or multiple copies of the same owned
  string. Copies of a long string alias one allocation; short copies are independent.
- `len` and `s[i]` count or access code units, not runes. `len` is O(1) on
  length-delimited strings and O(n) on C strings. UTF-8 C strings use the native
  `strlen` implementation; UTF-16 C strings scan their actual unit type.
- `begin`/`end` and range-for iterate `Rune` values, using the existing `Rune`
  alias. A malformed sequence yields U+FFFD and consumes one code unit.
  Construction does not validate. Keep the original object and its storage
  unchanged and alive while iterating. Calling `begin` directly on an rvalue is
  disabled. Range-for over a temporary string is supported by the language's
  lifetime extension. Borrowed input must still outlive the iteration.

```cpp
auto message = cx::str16_from(u"café 😀");
for (Rune r : message) {
    // r is a Unicode scalar value.
}
auto [independent, err] = cx::str16_clone_from(message, cx::heap_allocator());
if (!err) {
    err = cx::free(independent, cx::heap_allocator());
}
```

## Formatting

| Destination | Values with spaces | Explicit format | Result |
| --- | --- | --- | --- |
| Borrowed stdout from `Io` | `print`, `printn` | `printf`, `printfn` | `Res<isize, ErrorCode>` |
| `Io`, `File` | `fprint`, `fprintn` | `fprintf`, `fprintfn` | `Res<isize, ErrorCode>` |
| `Writer&` | `wprint`, `wprintn` | `wprintf`, `wprintfn` | `Res<isize, ErrorCode>` |
| `Slice<u8>` | `bprint`, `bprintn` | `bprintf`, `bprintfn` | `Res<str8, ErrorCode>` |
| Allocator, optional first argument | `aprint`, `aprintn` | `aprintf`, `aprintfn` | `Res<str8, ErrorCode>` |

Each `n` variant adds exactly one LF after successfully formatting the body,
even for an empty argument list. The ordinary forms insert one ASCII space
between adjacent arguments. Explicit format strings are `str8` or a source
accepted by `str8_from`, including ordinary and UTF-8 literals.

### Grammar

`%%` emits a literal percent. A field is `%[flags][width][.precision]verb` and
consumes the next argument. Width and precision are decimal integers. Width
must fit `isize`; precision is limited to 1024. A dot with no digits means zero.
There is no `*`, numbered argument, C length modifier, or locale.

| Verb | Meaning |
| --- | --- |
| `v` | Default for the argument type: integer decimal, boolean, character, text, pointer, float `g`, or custom |
| `d`, `b`, `o`, `x`, `X` | Decimal, binary, octal and lower/uppercase hexadecimal integers |
| `f`, `F`, `e`, `E`, `g`, `G` | Fixed, scientific and general binary64 formatting. Uppercase forms use uppercase exponent/nonfinite markers |
| `s` | UTF-8 or UTF-16 text, converted to well-formed UTF-8 |
| `t` | `bool` or integer truth value (`0` is false) |
| `c` | Character, `fmt_rune(r)`, or an integer scalar value |
| `p` | Pointer as lowercase `0x` hexadecimal. Null prints `0x0` |

Fields are right-aligned by default. `-` left-aligns, `0` pads numbers after
their sign and prefix, `+` requests a sign, and space requests a blank positive
sign. `+` wins over space; `-` wins over `0`. `#` adds a radix prefix for
nonzero nondecimal integers (`0b`, `0o`, `0x`, `0X`) or retains the decimal
point and significant zeros for floats. Integer precision sets the minimum
digit count and disables `0` padding. Float precision defaults to six;
`f/e` count fractional digits and `g` counts significant digits. Finite decimal
conversion rounds ties to even independently of the runtime rounding mode.
String width and precision count Unicode scalars (not display columns).
Precision truncates text without splitting a scalar. Malformed UTF-8 and UTF-16
consume one unit per U+FFFD. C string pointers mean text for `s/v`, but `%p`
does not read through them. `Rune` and the sized `b*` aliases otherwise print as
integers. `fmt_rune`, `%c`, and `%t` request the noninteger interpretation explicitly.

Bad syntax, unknown verbs and out-of-range width/precision give
`FmtErr_InvalidFormat`. Missing or unused arguments and incompatible
arguments/options give `FmtErr_ArgumentMismatch`. An unsupported C++ type
gives `FmtErr_Unsupported`, and an unrepresentable total output count gives
`FmtErr_TooLarge`. Validation is incremental, so a valid prefix might already
have been emitted. UTF-8 literal spans are also repaired if malformed.

### Output and ownership

- Writer forms return the count accepted during this call plus any error.
  They do not flush at the end of a call. A buffered Writer may drain to make
  room during a write, and accepted bytes may remain buffered afterward.
- File/stdout forms use a 1024-byte stack buffer and return the count accepted
  by the file backend. They drain their own buffer on success. On error, any
  suffix still in that private buffer is discarded; do not retry the whole
  operation if the count is nonzero. They never close or synchronize a file.
- Buffer forms return the accepted prefix and any error, including
  `IoErr_NoSpace`. Short results copy inline; long ones borrow the buffer. Do
  not modify or release that buffer while a borrowed result is in use. An
  output error can stop between the bytes of a UTF-8 scalar.
- Allocated forms return an independent result or an empty string and an
  error. The default allocator is the libcx heap allocator. There is no
  allocation for up to 15 output bytes. Growth and final extent adjustment
  use the supplied allocator and the existing `DynamicArray`; a successful
  resize may leave the physical block in place. The allocator must support
  freeing scratch blocks on failure (a free failure there violates the contract).
  Release a successful long result with `free(s, original_allocator)`.
- Input storage and the destination's writable storage must not overlap.
  Valid input and borrowed pointers must remain alive for the synchronous call.

Floating inputs are `f32` and `f64`, or `long double` when it has binary64
precision and range. Wider floating formats are unsupported. Validation
is runtime for both literal and runtime format strings.

```cpp
u8 bytes[64];
auto [line, err] = cx::bprintfn(cx::slice(bytes), "%+06d %s", 42, u"café");
```

Custom types provide `fmt_value` in the type's own namespace. Custom formatters
support plain `%v` and report the accepted count plus any error. They must not
flush, replace or retain the Writer. They are called once per field.

```cpp
struct Point { i32 x, y; };

fn fmt_value(cx::Writer& w, Point const& p) noexce -> cx::Res<isize, cx::ErrorCode>
{
    return cx::wprintf(w, "(%d,%d)", p.x, p.y);
}
```
