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
  For an owned long `str8`, it requests unsized release: the allocator receives
  zero for both extent and alignment. If the exact allocation extent is known,
  `free(s, allocator, extent)` supplies it at byte alignment. Use `len(s)` as
  the extent only when it is known to match, such as for a clone. For an owned
  long `str16`, `free(s, allocator)` still supplies `2 * len(s)` and alignment 2.
  Failed release leaves `s` unchanged. Never free borrowed storage or multiple
  copies of the same owned string.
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
| Borrowed stdout from `Io` | `print`, `printn` | `printf`, `printfn` | `isize` |
| `Io`, `File` | `fprint`, `fprintn` | `fprintf`, `fprintfn` | `isize` |
| `Writer&` | `wprint`, `wprintn` | `wprintf`, `wprintfn` | `isize` |
| `Slice<u8>` | `bprint`, `bprintn` | `bprintf`, `bprintfn` | `str8` |
| Optional first `Allocator` | `aprint`, `aprintn` | `aprintf`, `aprintfn` | `str8` |

Each `n` variant attempts to append one LF after successfully formatting the
body, even for an empty argument list. It does not attempt LF if the body
stops early. The ordinary forms insert one ASCII space between adjacent
arguments. Explicit format strings are `str8` or a source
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

The caller supplies valid format syntax, exactly one argument per field (not
counting `%%`), compatible types and options, and a total byte count that fits
in `isize`. Unsupported argument types are rejected at compile time. Format
strings, including literals, are checked incrementally at runtime. Violating
the format contract triggers `cx_assert` when enabled and otherwise stops
formatting at the invalid request. A valid prefix may already have been emitted.
Invalid Unicode in text arguments or literal spans is repaired, not treated as
an invalid format request.

### Output and ownership

These procedures stop on the first operational failure and return the result
actually retained. There is no status to distinguish a complete result from a
partial one. An interruption may omit the LF or split a UTF-8 scalar. Use the
underlying I/O, Writer, or allocator procedures when exact failure information
matters.

- Writer forms return the count [B] accepted during this call. They do not
  flush at the end. Writes may drain earlier buffered data to make room, but
  that data does not count toward this call. Accepted bytes may remain buffered.
- File and stdout forms use a 1024-byte stack buffer and count only bytes
  accepted by the file backend. They drain that buffer when formatting
  completes and discard any unsubmitted suffix when interrupted. If stdout
  cannot be obtained, they return zero. They never close or synchronize a file.
- Buffer forms truncate to the supplied capacity and return the accepted
  prefix. Up to 15 bytes are copied inline. Longer results borrow the buffer,
  which must remain alive and unchanged while the result is in use.
- Allocated forms default to `heap_allocator()`. Up to 15 bytes are copied
  inline without allocation. A 4 KiB stack buffer batches small writes. The
  first allocation requests the size needed. On growth, the builder doubles
  capacity below 512 KiB and adds one quarter at or above it, rounding that
  increment down. It always requests at least the needed bytes. If the
  geometric size would overflow, it requests just the needed bytes.
- The builder passes the previous **capacity**, not its committed length, to
  resize. The allocator must preserve the old block and its contents on
  failure. On an exhausted or unsupported allocation or resize, formatting
  copies only what fits in the existing allocation or inline storage, then
  stops. There is no retry with a smaller request. Bytes left only in the
  stack buffer are not part of the result.
- Formatting transfers the backing allocation and its logical length without
  a final shrink, copy, or individual free. The returned `str8` does not
  store capacity. Free long results with `free(s, original_allocator)` if
  the allocator supports unsized release, or reclaim them through the
  allocator's bulk lifetime. An arena reset or deinit invalidates long
  results but not copies held inline. If a custom allocator requires sized
  release and has no bulk lifetime, the caller must independently know the
  exact extent and use the sized overload. Do not pass the string length
  as a guess or use an allocator with no suitable release path.
- Input storage and the destination's writable storage must not overlap.
  Valid input and borrowed pointers must remain alive for the synchronous call.

Floating inputs are `f32` and `f64`, or `long double` when it has binary64
precision and range. Wider floating formats are unsupported. Validation
is runtime for both literal and runtime format strings.

```cpp
u8 bytes[64];
auto line = cx::bprintfn(cx::slice(bytes), "%+06d %s", 42, u"café");
auto message = cx::aprintf("Value: %d", 42);  // Short and allocation-free.
```

Custom types provide `fmt_value` in the type's own namespace. The hook supports
plain `%v`, is called once per field, and returns the number of bytes accepted.
The supplied Writer is unbuffered and forwards to the destination, so use
`wprint` or `write_all` rather than relying on `writable` room. The engine
records the first operational failure, rejects subsequent writes from the hook,
and stops the outer format when the hook returns. Hooks must not flush, replace,
or retain the Writer.

```cpp
struct Point { i32 x, y; };

fn fmt_value(cx::Writer& w, Point const& p) noexce -> isize
{
    return cx::wprintf(w, "(%d,%d)", p.x, p.y);
}
```
