# libcx

libcx is a minimal C++23 library with a procedural, “C with concepts” design and the
ambition to be a genuine alternative to the C++ standard library. This guide is
self-contained: **must** denotes a design constraint; **prefer** denotes a guideline
that may yield to clearer local code. Examples illustrate conventions, not authorization
for new APIs or changed semantics. Existing code may predate these conventions.

## Design philosophy

- Pragmatic minimalism is fundamental. Keep common operations simple and ergonomic without
  hiding costs, ownership, or consequences. Favor predictable behavior and measured performance
  over speculative safety machinery, boilerplate, and abstraction.
- Structs describe data and representation; **ordinary operations must be free functions**.
  Keep allocation, ownership, cleanup, and control flow explicit. Do not introduce OOP
  architecture, object-centered or fluent APIs, ordinary member or friend functions,
  inheritance, virtual dispatch as a normal pattern, routine RAII, or implicit resource
  management. A genuine low-level or ABI mechanism can justify a narrow exception.
  Existing minimal iterator members are provisional, not a precedent.
- Functional ideas may inform pure transformations and composition, but do not displace the
  procedural model. No exceptions, RTTI, implicit allocations, or abandoned error abstractions.
- Use named procedures rather than handwritten lambdas in ordinary code. Macros and special
  utilities such as `defer` may use lambdas internally when the mechanism requires them.
- Favor cohesion, locality, and understandable control flow over prescriptive Clean Code
  rules. There are no arbitrary limits on function length, parameter count, or header length.
  Avoid speculative abstractions, wrappers that merely rename, unnecessary defensive checks,
  one-field options objects made only to reduce parameters, and mechanical extraction into
  single-use helpers. Extract when there is meaningful independent value, reuse, clarity,
  or a demonstrable testing benefit; some local duplication is acceptable.
- Odin is the primary outside reference for architecture, API ergonomics, error handling, and
  programmer responsibility. Also consult existing libcx patterns (especially `include/libcx/arr/`)
  and the Odin compiler's C++ source. Apply their lessons in context rather than copying them.

### Standard-library independence

Do not silently introduce C++ standard-library dependencies such as `<vector>`, `<memory>`,
`<type_traits>`, or `<new>`. First look for libcx primitives, then compiler builtins and
existing platform/OS facilities. If appropriate and within scope, implement a small libcx
alternative; otherwise surface the dependency or design question. Do not reimplement
unrelated facilities or redesign an API merely to remove a dependency without authorization.
Existing low-level runtime and OS/ABI interfaces must be inspected in context.

## Styling and conventions

### Naming, namespaces, and semantic macros

- Types and concepts use `UpperCamelCase`; functions and variables use `snake_case`;
  traits/propositions use `is_snake_case`; modules use singular lowercase names.
  Enumerators use `EnumName_Value`, e.g. `Color_Red`.
- Established fundamental types and aliases such as `initls`, `cstring`, and `dtype`
  retain lowercase names. Do not mechanically rename primitive-like facilities.
- Prefer full type names (`Allocator`); abbreviations are appropriate in related flag/mode
  families (`AllocFlag_*`, `AllocMode_*`). Use short parameter names where the type supplies
  context (`Allocator a`), descriptive names otherwise.
- Name private implementation procedures with exactly one leading underscore (`_helper`).
  Use `intern` only for intentional internal linkage, such as test case procedures, not
  to mark implementation details in shared headers.
- `cx` is the only non-inline namespace. Most modules use `inline namespace <module>`;
  foundational traits, concepts, and similar facilities may live directly in `cx`. Free
  functions in `cx` do not carry a redundant `cx_` prefix. The Odin-style procedures
  `cx_new`, `cx_make`, `cx_free`, and `cx_delete` intentionally retain that prefix.
- Public helper macros use `cx_snake_case`, code-generation macros `CX_UPPER_CASE`;
  implementation macros use `cx__snake_case` or `CX__UPPER_CASE`. Keyword aliases are
  exceptions. Do not expose internal macros as public APIs.
- Use `fn` (`inline auto`) for functions, and reserve `proc` (`auto`) for function types and
  pointers. Use `odef` (`inline`) for shared variable definitions, including per-thread state
  with `odef thread_local`. `inln` and `noinln` are code generation hints, not linkage.
  `CX_HIDE` controls symbol visibility where supported, not linkage or privacy.
  Preserve semantic aliases such as `cons`, `noexce`, `intern`, and `with`. Do not rename,
  remove or add aliases without a specific need and approval.
- Prefer function-style casts such as `int(x)` where the type syntax permits. Otherwise
  use `cast(T, x)`. Do not spell raw C-style casts such as `(int)x` or use named C++ casts.
  An unevaluated language trait may name the exact cast it is testing.
- `none` and `null` are both `ZeroType` values: use `none` for zero/no-error results and
  `null` for null pointers. Zero need not be a named error enumerator.

### Macro layout and preprocessor comments

- Keep a short macro definition and its replacement on one line when readable and within
  100 columns. Compact syntax/keyword macros need not be expanded into statement-per-line
  definitions. Preserve intentional expansion behavior, including error-propagation syntax.
- For multiline definitions, indent the replacement normally and break at meaningful
  expression/call boundaries. Keep related generated declarations or structured statements
  on separate lines where that improves scanning; do not flatten them just because they fit.
- Align continuation backslashes locally within each definition, one space after its longest
  continued line. A single continuation needs only one space before `\`. Do not pad to a fixed
  right margin, include the final noncontinued line in the alignment calculation, or align
  across unrelated macros. The space and `\` count toward the line limit; no trailing spaces.
- Preserve grouping by purpose. Put short, plain section comments above the section they
  introduce, separated by a blank line. Never turn a standalone comment into a trailing
  comment by changing or consuming its preceding newline.
- Leave a blank line both before and after section labels such as `// Testing`.
- When a call is followed by `or_return`, break before `or_return`; keep the assignment and
  call together when that line fits. Use keyword macros such as `declt` rather than spelling
  their language-keyword equivalents directly.
- Conditional directives (`#if`, `#ifdef`, `#ifndef`, `#elif`, `#else`, `#endif`) have no
  trailing comments, except the `#endif` that closes the actual header include guard.
  Move useful branch explanations to standalone comments beside the relevant branch, and
  section labels above the following section. Keep namespace-closing comments as established.

**Preferred:**

```text
#define or_return ; if (err) unlike return

#define CX_DEFINE_PAIR(T) \
    using First = T;      \
    using Second = T

// Feature operations

#if CX_FEATURE
<declarations...>
#endif

}       // namespace cx
#endif  // CX_EXAMPLE_HH
```

The feature declarations are schematic; the final `#endif` represents the surrounding
header guard. **Avoid:** distant right-margin backslashes, padding unrelated macros to the
same column, `#endif  // Next section`, or comments appended to feature-condition directives.

### Boolean types

- Use `b32` for ordinary boolean parameters, return values, local variables, and fields.
  This is the project's default; use `b8` or `b16` when storage size matters. A possible
  switch to `b64` remains a future evaluation, not the current convention.
- Keep C++ `bool` where needed for metaprogramming: `proposition`, concepts, boolean
  template parameters, and compile-time trait helpers/constants. Do not mechanically
  replace it in language interoperability mechanisms such as contextual `operator bool`
  conversions or the low-level C compatibility definitions.
- Built-in comparison/logical expressions still produce C++ `bool`; the rule concerns
  ordinary declared boolean interfaces and storage, not changing the language's operators.
- When equality operators return `b32`, provide an explicit `operator!=` if needed;
  C++'s rewritten `!=` candidates require `operator==` to return exactly `bool`.

### Layout and braces

Use four-space indentation, east const (`T const&`), and normally at most 100 columns.
Short traits/concepts may slightly exceed the limit when that preserves clarity. Put struct,
class, enum, and union opening braces on a new line. Function braces follow the signature
decision tree below, not an unconditional Allman rule; empty functions use that same decision
tree. Namespace and control-flow braces stay on the same line for single-line conditions;
multiline `if`, `for`, `while`, and similar conditions put the opening brace on a separate line.
Keep `else` attached to the preceding closing brace. Always brace handwritten conditional
bodies, even for a single statement. Indent `case` and `default` labels one level inside
`switch`; indent unbraced statements under a label one more level. `catch`, `while`, and
`extern` braces follow the same compact style. Empty records stay compact. Traits/concepts can
use compact braces.

For member operators defined inside a struct, keep the complete definition on one line
when it fits within 100 columns. Related overloads form a family (for example, const and
non-const `operator[]`): if any overload cannot fit on one line, use multiline definitions
for the whole family. This is a narrow exception to the ordinary function-brace convention;
it does not apply to free operators or unrelated member functions.

Apply the same family-layout rule to the accepted iterator members (`begin`/`end`, including
const overloads): keep the complete family on one line per member when all definitions fit;
otherwise format the family consistently as multiline definitions.

`clang-format` supplies the supported baseline, including multiline control-statement braces.
It cannot express the complete signature decision tree or documentation contracts below;
this guide remains authoritative. Do not force those custom conventions into formatter options.

```cpp
if (short_condition) {
    act();
}

if (first_long_condition && second_long_condition &&
    third_long_condition)
{
    act();
}
```

**Avoid** attaching `{` to the final line of a multiline control condition, or moving it
below a short, single-line condition. Function-signature wrapping is a separate decision.

```cpp
namespace cx {
inline namespace mem {
struct Span
{
    byteptr  buf;
    isize    len;
};

inln fn valid(Span const& span) noexce -> b32
{
    if (span.buf == null) {
        return false;
    } else {
        return true;
    }
}
}       // namespace mem
}       // namespace cx
```

Keep simple expressions, loop headers, and conditions inline. Use one struct field or enum
item per line. Align related parameters, call arguments, enum items/constants, and struct
fields where useful, with two-space column separation where applicable. Do not align unrelated
local declarations, assignments, or conditions.

**Preferred — align related fields, enum-like constants, and paired call arguments:**

```cpp
T*     buf;
isize  len;

odef cons isize PTR_SIZE   = size_of(mutaptr);
odef cons isize PTR_ALIGN  = align_of(mutaptr);

select_pairs(
    first_left,   first_right,
    second_left,  second_right
);
```

**Avoid — alignment of ordinary, unrelated locals:**

```text
auto left  = <expression>;
auto right = <other_expression>;
```

Use one space around `=` for those locals; adjacency alone does not justify alignment.

### Signatures, templates, and constraints

Put declaration attributes such as `inln`, `noinln`, and `nodisc` before linkage markers
and other declaration keywords, for example `noinln intern fn helper()` or
`inln fn _helper()`. A preceding `template` or template constraint stays separate.

**Rule — decide wrapping in this order.** Count the complete signature, including indentation,
attributes, function name, parameters, qualifiers, return type, and any trailing `with`.
The template declaration is considered independently. The limit is 100 columns, inclusive.

1. If the complete signature fits on one line, keep it there and put `{` on the next line.
2. If only the trailing `with` causes overflow, keep the rest of the signature on one line,
   move `with` to a separate line indented four spaces, and put `{` on the following line.
3. Otherwise put `(` at the end of the first line. Keep the parameters together on the next
   line when they fit within 100 columns and no more than one parameter has a default value.
   If they do not fit, or two or more parameters have defaults, put one parameter per line.
   Keep `(` attached to the function name and start the closing line with `)`, followed by
   qualifiers and the return type. If that line,
   its optional `with`, and the final ` {` fit within 100 columns, put `{` on that same line.
   This rule applies both with and without a constraint; include the space and brace in the
   column count. Without a constraint, keep a separate brace only if adding ` {` would overflow
   the closing line. Do not keep it separate merely because a formatter prefers it.
4. If the trailing constraint cannot share that closing line with ` {`, move `with` to its
   own line indented four spaces and put `{` on the following line. If the constraint line
   itself exceeds 100 columns, wrap its conditions, aligned beneath the first condition or
   another clearly related column. A separate `with` line always implies a separate brace.
5. Independently, wrap an overlong `template<...>` list one parameter per line, with `>` on
   its own line. A multiline template alone does not change the function's brace placement.

Align multiline parameter names and defaults. A single trailing default is allowed in a
packed parameter line; multiple defaulted parameters require one parameter per line. The
following are schematic layouts, not C++
declarations or new APIs: `<templates>` stands for a template declaration, `<attributes>`
for the applicable semantic keywords/attributes, and other placeholders for actual text.
Choose the case from the length of the expanded text, not the short placeholder spelling.

**Preferred — the complete signature fits:**

```text
<templates>
<attributes> fn func_name(<args>) noexce -> <Ret> with (<constraints>)
{
    ...
}
```

**Preferred — only the constraint needs a separate line:**

```text
<templates>
<attributes> fn func_name(<args>) noexce -> <Ret>
    with (<constraints>)
{
    ...
}
```

**Preferred — parameters wrap, and the complete closing line fits:**

```text
<templates>
<attributes> fn func_name(
    <type>         arg,
    <longer_type>  other_arg  = <default>
) noexce -> <Ret> with (<constraints>) {
    ...
}

<attributes> fn func_name(
    <args...>
) noexce -> <Ret> {
    ...
}
```

**Preferred — parameters wrap, but the constraint needs its own line:**

```text
<templates>
<attributes> fn func_name(
    <args...>
) noexce -> <Ret>
    with (<constraints>)
{
    ...
}
```

**Preferred — the constraint itself also needs wrapping:**

```text
<templates>
<attributes> fn func_name(
    <args...>
) noexce -> <Ret>
    with (<first_constraint> &&
          <next_constraint>)
{
    ...
}
```

**Preferred — the template list independently exceeds the limit (worst case):**

```text
template<
    <template_parameter>,
    <next_template_parameter>
>
<attributes> fn func_name(
    <args...>
) noexce -> <Ret>
    with (<first_constraint> &&
          <next_constraint>)
{
    ...
}
```

**Avoid:** putting `{` on the next line after a wrapped parameter list whose complete closing
line fits; attaching it to a standalone `with` line; wrapping parameters before trying a
standalone constraint; changing control-flow bracing to match function bracing.

```text
// Avoid: the closing line fits, so its brace should be inline.
) noexce -> <Ret> with (<constraints>)
{

// Avoid: a standalone constraint requires a separate brace.
    with (<constraints>) {
```

For ordinary functions, structs, and aliases, put the template declaration on its own line;
keep `with` outside the angle brackets. Do not wrap short template lists merely because they
contain several parameters. Short traits and concepts may put the template and declaration on
one line. Compose concepts from existing propositions, not duplicated builtin checks or
aliases that merely rename another concept. Keep simple compositions inline, even with several
traits; use compact braced multiline form mainly for noisy `requires` expressions:

```cpp
template<typename T> proposition is_triv_copyable = __is_trivially_copyable(T);
template<typename... Ts> concept TrivCopyable = (is_triv_copyable<Ts> && ...);

template<typename T> proposition is_value_initble = {
    is_def_initble<T> &&
    requires { T(); }
};

template<typename T> with PassiveType<T>
struct Holder
{
    T value;
};
```

**Preferred — independently wrap a long constrained struct template:**

```text
template<
    <template_parameter>,
    <next_template_parameter>
> with (<constraints>)
struct <Name>
{
    <fields...>
};
```

**Avoid:** `template<parameters... with (<constraints>)>` (constraint inside the angles),
putting an ordinary declaration on the `template` line, or expanding clean trait compositions
merely because they contain several terms. The braced proposition form is for noisy `requires`
expressions, not a reason to split every short trait.

### Parameters and data structures

Pass cheap scalars, handles, and small passive values by value; ordinarily use `T const&`
for read-only substantial objects and `T&` for mutable objects. Pointers express raw memory,
nullable data, pointer arithmetic, or inherently pointer-oriented APIs, not merely mutation.
References to raw arrays can preserve their extent. For structure operations put the structure
first, normally by reference; factories naturally need no existing structure.

Prefer aggregates and explicit factories; avoid custom constructors, destructors, copy/move
operations, and routine RAII. Keep operator overloading minimal; equality and ordering are free
functions outside the struct, not friends. Iterator/range member support remains provisional.
`defer` is an accepted narrow destructor-based scope-exit exception, not a precedent for
routine RAII or implicit resource ownership.

### Preconditions and recoverable failures

Use concepts and `with` for straightforward static constraints. Programmers are responsible for
runtime contracts: state their obligations in `@req` and use `cx_assert` where useful. Do not
recheck guarantees or turn out-of-contract values into routine recoverable errors merely for
defense. Prevent overflow possible during valid operation and keep any documented failure
behavior well-defined when assertions are off.

### Memory, lifetime, and ownership

`PassiveType` means scalar or aggregate, trivially copyable, and trivially destructible.
A passive type need not be default-initializable. Container `resize` operations zero newly
exposed element bytes by default and accept `AllocFlag_None` to leave the bytes unchanged.
Zero bytes need not be a valid representation of every passive type. A caller must not read
an element until its representation and any required subobject lifetimes are valid.
A passive struct may explicitly own storage through a pointer, but its trivial destructor does
not release it. Do not infer ownership from pointer representation or perform automatic
recursive cleanup. Resource-specific cleanup must respect allocator capabilities and existing
error contracts.

Keep raw allocation, byte zeroing, value initialization (`T{}`), and resource cleanup /
deallocation distinct. A `T{}` value can have a nonzero member initializer; `AllocFlag_Zero`
zeroes bytes and does not construct values, while `AllocFlag_None` omits zeroing and does not
construct values either. Use `Allocator` and preserve size and alignment. Prefer libcx memory
primitives and copying over placement construction for passive types:

- `init_value` creates one `T{}` template value and copies it into valid aligned slots.
- `init_zero` zeroes element bytes and uses `memmove` for implicit lifetime creation.
- `init_args` creates a value from the supplied arguments and copies it as appropriate;
  repetition ordinarily does not require repeated construction.
- `init_list` copies supplied elements. None of these helpers recursively manages resources.

`cx_new` and `cx_make` allocate storage and zero bytes by default without running C++
initializers. `cx_free` releases raw storage. `cx_delete` releases a structure's owned
allocation without destroying elements or resetting the descriptor. `mem_free` dispatches
unsized release. `mem_free_size` supplies the exact allocation extent with zero alignment.

Optional tagged placement support (`CX_ENABLE_PLACEMENT`) is separate and disabled by default.
Keep custom placement new and matching delete, but do not use them unless explicitly
requested; retain a `NOTE:(manu)` beside their definitions stating this restriction.
Verify C++23 lifetime and implicit-object-creation rules against the actual memory primitive
when a byte-copy technique relies on them; do not hide undefined behavior or silently change
API semantics.

For `DynamicArray` specifically, the intended aggregate fields are `buf`, `len`, `cap`, `alc`
in that order, without default member initializers; elements are `PassiveType`. `make` uses
explicit allocation, by default `default_allocator()` and `AllocFlag_Zero`; its minimum
allocated capacity is 16. `cx_make` uses the supplied length and capacity exactly.
`dynamic_array` is an explicit value factory; `reserve`
changes capacity, `resize` zeroes newly exposed element bytes by default, `shrink` preserves live
data and allocator limitations, and `free` explicitly deallocates while preserving ownership
on recoverable failure. Maintain alignment, elements, and `0 <= len <= cap`. These examples
do not authorize API changes or impose the same capacity policy on other containers.

### Errors and contracts

Choose how to report failure by its likelihood, consequences, and what callers can usefully do
about it. A rare failure is not by itself a reason to ignore it. Preserve invariants, ownership,
and any documented partial progress. Do not hide failures that could corrupt state or cause
significant unintended behavior.

Return a value directly when a status adds no useful decision, including a partial result when
appropriate. Document what an incomplete result means and whether callers can distinguish it.
Use Go/Odin-style `ErrorCode` and `Res<Ts...>` when callers can act on failure, especially for
primitive I/O and allocation. Do not add codes or propagate them through layers without a
purpose. Prefer `or_return` and `or_else` when they clarify propagation. Do not revive
`ResultPair`/error-pointer or invent another error framework without approval.

- `ErrorCode` / `Res`: explicit status where useful to a caller, meaningful in release builds.
- `cx_assert`: soft debug check for unchecked caller contracts or expected internal
  invariants; may disappear in release. Distinguish incoming caller obligations from internal
  consistency checks and postconditions.
- `cx_debug`: debug diagnostics, potentially disabled in release.
- `cx_assert_hard`: mandatory runtime assertion; `cx_panic`: fatal failure. Both remain active.
- `cx_assume`: optimization assumption, not runtime validation; use only when the condition is
  already guaranteed by the contract or implementation.

Do not rely on a soft assertion for a legitimate recoverable failure. Avoid rechecking facts
already guaranteed by types, constraints, or contracts.

### Documentation and comments

Documentation is compact and proportional to complexity. Use `/** ... **/`, four-space
interior indentation, no leading `*`, backticks around identifiers, and compact lists with
periods. Keep sections adjacent unless spacing materially helps; omit irrelevant sections.
A simple function may need only a sentence.

For specification prose, use complete and consistent semi-formal sentences with articles
where natural. Avoid semicolons and minimize commas. When a quantity has a relevant unit,
include it in square brackets after the quantity name, such as `size [B]`, `align [B]`,
`timeout [ms]`, or `rate [Hz]`. Use the unit appropriate to the API rather than treating
`[B]` as a general marker. Write tuple results without braces, such as `null, none`. Expand
existing specifications when needed to make behavior, arguments, requirements, and results
clear. One-line specifications remain appropriate for genuinely elementary functions; do
not mechanically expand them. A focused documentation pass may still choose to make all
specifications in its scope extended for consistency.

**Reference specification:**

```cpp
/**
    Allocates aligned storage through the given allocator.
    @arg
    - `a`: the allocator.
    - `size`: the requested storage size [B].
    - `align`: the required alignment [B].
    - `flags`: the allocation options.
    @ret
    - `ptr, none` if the allocation succeeds.
    - `null, err` if the allocation fails.
**/
```

Function tags: `@par` for template parameter meaning, `@arg` for non-obvious runtime
parameters, `@req` for unchecked runtime caller obligations, `@ret` for useful non-void
results and recoverable errors, `@inf` for additional important information. Omit `@ret` for
void. The opening sentence describes behavior/effects; avoid repetition.

**Rule — `@req` and soft assertions:** document a condition there only if the caller must
ensure it at runtime and the function does not handle it as a recoverable error or enforce it
with an always-active check. A soft `cx_assert` of a caller precondition must match a positive
`@req` condition (e.g. `ptr != null` means “`ptr` is not null”). Also document genuine
unchecked obligations such as alignment, extent, accessibility, or non-overlap when relevant;
do not invent checks just to match documentation. Internal invariants and postconditions are
not caller requirements. Compile-time constraints, traits, concepts, static checks, recoverable
error cases, and hard-asserted failures do not belong in `@req`; describe meaningful errors in
`@ret` and hard-check behavior in `@inf` when useful.

| Condition | Preferred | Avoid |
| --- | --- | --- |
| Caller contract checked by `cx_assert(ptr != null)` | `@req`: `ptr` is not null. | The opposite predicate, or omitting the contract. |
| Null input checked and returned as `Invalid_Ptr` | Describe the recoverable result in `@ret` when useful. | Also requiring non-null input in `@req`. |
| `<constraints>` / `static_assert` | Keep the guarantee in the declaration/static check. | A compile-time condition in `@req`. |
| Internal invariant or postcondition | Implementation check; struct `@inv` when relevant. | Inventing a caller obligation. |
| Always-active hard check | Behavior / `@inf` if useful. | An unchecked caller requirement in `@req`. |

```cpp
/**
    Returns the first element's address in a nonempty range.
    @arg
    - `ptr`: pointer to the first element.
    - `num`: number of elements in the range.
    @req
    - `ptr` is not null.
    - `num` is greater than zero.
    @ret
    - `ptr`, the address of the first element.
**/
template<typename T>
inln fn first_element(T* ptr, isize num) noexce -> T*
{
    cx_assert(ptr != null);
    cx_assert(num > 0);
    return ptr;
}
```

Struct documentation describes purpose, representation, invariants, and ownership, using
`@par`, `@rep`, `@inv`, and `@inf` as needed. Do not use function tags `@arg`/`@ret` or an
`@ope` catalog that duplicates the free-function API. `@inv` describes valid object state,
not a function's `@req`.

**Preferred — a compact struct block (omit sections that add no information):**

```text
/**
    <Purpose>.
    @par
    - `T`: <template parameter meaning>.
    @rep
    - `buf`: <member meaning>.
    @inv
    - <valid-state predicate>.
    @inf
    - <ownership convention>.
**/
```

**Avoid:** field descriptions under `@arg`, struct invariants under function `@req`, or an
`@ope` list duplicating free-function documentation. Document effects/results rather than
repeating the same fact in the opening sentence, `@req`, and `@ret`.

Ordinary comments are usually short `//` lines above the code. Use substantial annotations
sparingly, in the exact form `// TODO:(manu) ...`, `// NOTE:(manu) ...`, `// FIX:(manu) ...`,
or `// XXX:(manu) ...`. When an end-of-line comment helps, put exactly two spaces before
`//`. Avoid decorative banners, obvious comments, and lengthy editorial notes in critical paths.

### Header and API organization

Use `.hh` headers, file comments where appropriate, include guards, direct libcx includes,
and coherent module namespaces. Keep system, C/C++ library, and compiler headers in
`libcx/conf/hal.hh` only, with platform or language guards as needed. Include libcx
dependencies directly rather than relying on unrelated transitive libcx headers. Do not
introduce a lower-level header's dependency on a higher-level abstraction. Prefer cohesive
headers over arbitrary splitting. Subject to declaration dependencies, order contents as follows:

1. File comment, guard, direct includes, namespace opening.
2. Foundational constants/definitions; types, structs, enums, and aliases; module traits and
   concepts (earlier if needed).
3. Free comparisons; factories; memory management; primary operations; utilities/helpers.
4. Authorized local tests if appropriate, namespace closure, guard closure.

Do not add decorative section banners merely to show this order.
Mark an entirely embryonic/prototype module directory with a `__` prefix; in an otherwise
usable module, prefix only its prototype files. Do not add redundant prefixes to every file
inside an already marked prototype directory. Preserve extensions. Archived implementations
use `__<name>_old.<extension>`, for example `arr/__multi_array_old.hh`. Update includes,
file-path comments, and include guards when moving files. Prototype markers indicate work
status, not additional C++ namespaces, and do not imply the remaining code is finished.

At module header closures, keep namespace and include-guard closures adjacent, with their
comments aligned consistently for visual grouping. The point is visual order, not enforcing
column 9:

```cpp
}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_ALLOCATOR_HH
```

Keep section labels such as `// Testing` separated from neighboring code by a blank line
before and after the label.

### Local validation tests

- Do not use the global `CX_TEST` switch. Gate important structures' local tests with
  meaningful contextual flags such as `CX_TEST_DYNAMIC_ARRAY`, enabled only through compiler
  flags when needed. Headers must not define their own test-enabling flags.
- Use one simple executable per module (for example `arr/test_array.cc`) to invoke cases
  through `CX_TEST_DEFINE`, `CX_TEST_CASE`, and `CX_TEST_RUN`.
- Local tests check basic behavior and the caller-side interface; broader testing lives in
  `./test`. This does not lift the workflow restriction on that directory.
- For now correct existing documentation; do not add missing documentation or specifications
  unless requested.

## Development workflow and restrictions

- libcx is header-only. Put implementations in cohesive headers under `include/`. The CMake
  `libcx` target is an interface, not a compiled archive.
- Work primarily in `include/`; inspect relevant code and direct dependencies.
- Do not inspect or modify `test/`, `extern/`, `build/`, `.cache/`, `.clang-format`,
  or `Doxyfile*` unless requested.
- Preserve user changes and unrelated code; make focused changes. Add no dependencies
  without approval. Report unavoidable dependencies and design tradeoffs.
- Ask before changing public APIs or making broad structural changes.
- Verify affected headers with targeted compile checks when feasible; use tests appropriate
  to the authorized scope. Do not undertake unrelated test-suite or repository-wide refactors.
- Update this guide when a reusable convention is accepted, not for every local edit.

## Provisional decisions and migration

- The separate empty sentinel is officially `EmptyType`, with value `Empty`; retain
  `ZeroType`, `none`, and `null` for their distinct zero/no-error/null semantics.
- Retain the existing `<initializer_list>` dependency for now; its replacement is deferred.
- The iterator/range/member-operator API remains a separate design discussion.
- `CX_UNDEF_KEYWORDS` is unresolved: macro expansion cannot execute `#undef` directives.
  Formatting its replacement does not make it operational; decide its replacement separately.
- The granularity of struct `@rep`/`@inv` and whether mundane errors need `@ret` remain
  subject to review. Verify external documentation-tool compatibility if machine parsing
  is required.
- Legacy tags, placement construction, and old layout are not endorsements. Audit existing
  standard-library includes and replace them as focused, authorized work, not a silent
  repository-wide rewrite.
