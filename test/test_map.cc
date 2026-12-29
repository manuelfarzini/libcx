#include "libcx/base/builtin.hh"
#include "libcx/base/hash.hh"
#include "libcx/base/map.hh"

// Keep custom keys outside cx to exercise argument-dependent lookup.
namespace game {
using namespace cx;

struct Entity
{
    u8      kind;
    u32     id;
    string  name;
};

fn operator==(Entity const& a, Entity const& b) noexce -> b32
{
    return a.id == b.id;
}

fn hash(Entity const& key, u64 seed) noexce -> u64
{
    return cx::hash(key.id, seed);
}

struct Probe
{
    u64  code;
    u32  id;
};

fn operator==(Probe a, Probe b) noexce -> bool
{
    return a.id == b.id && a.code == b.code;
}

fn hash(Probe key, u64) noexce -> u64
{
    return key.code;
}

template<ssize n, ssize alignment = 1>
struct align_as(alignment) Bytes
{
    u8 data[n];
};

template<ssize n, ssize alignment>
fn operator==(Bytes<n, alignment> const& a, Bytes<n, alignment> const& b) noexce -> b32
{
    return mem_equal(a.data, b.data, n);
}

template<ssize n, ssize alignment>
fn hash(Bytes<n, alignment> const& key, u64 seed) noexce -> u64
{
    return cx::hash(string{key.data, n}, seed);
}

}  // namespace game

namespace cx {

using game::Probe;
using Counts = map<string, ssize>;
using CX_DISTINCT(UserID, u64);

struct Unhashed
{
    s32 id;
};

fn operator==(Unhashed a, Unhashed b) noexce -> b32
{
    return a.id == b.id;
}

static_assert(MapKey<game::Entity> && MapKey<Probe> && MapKey<UserID>);
static_assert(!MapKey<Unhashed> && !MapKey<s32[4]> && !MapKey<s32 const>);
static_assert(!MapKey<slice<u8>> && !MapKey<array<s32>>);
static_assert(MapKey<f32> && MapKey<f64> && MapKey<AllocMode> && MapKey<readptr>);
static_assert(StorageType<Counts> && SomeMap<Counts const&> && size_of(Counts) == 32);
static_assert(SameAs<Counts::Key, string> && SameAs<Counts::Val, ssize>);
static_assert(SameAs<KeyIn<Counts>, string> && SameAs<ValIn<Counts>, ssize>);
static_assert(SameAs<KeyIn<Counts const&>, string> && SameAs<ValIn<Counts volatile&&>, ssize>);
static_assert(SameAs<CKeyIn<Counts const&>, string const>);
static_assert(SameAs<CValIn<Counts const&>, ssize const>);
static_assert(SameAs<key_in(Counts{}), string> && SameAs<val_in(Counts{}), ssize>);
static_assert(SameAs<ckey_in(Counts{}), string const> && SameAs<cval_in(Counts{}), ssize const>);
using ArrayValues = map<u32, u8[4]>;
using PointerValues = map<u32, s32*>;
static_assert(SameAs<CValIn<ArrayValues>, u8 const[4]>);
static_assert(SameAs<CValIn<PointerValues>, s32* const>);
static_assert(SameAs<declt(get(Counts{}, string{})), ssize const*>);
static_assert(len(Counts{}) == 0 && cap(Counts{}) == 0);

template<SomeMap M>
fn _test_map_type_operators(M& m) noexce -> void
{
    using K = KeyIn<M>;
    using V = ValIn<M>;
    static_assert(SameAs<key_in(m), K> && SameAs<val_in((m)), V>);
    static_assert(SameAs<ckey_in((m)), K const> && SameAs<cval_in(m), V const>);
    M const& view = m;
    static_assert(SameAs<key_in(view), K> && SameAs<val_in(view), V>);
    s32 calls = 0;
    static_assert(SameAs<key_in((calls += 1, m)), K>);
    static_assert(SameAs<cval_in((calls += 1, view)), V const>);
    cx_assert_hard(calls == 0);
}

CX_TEST_DEFINE(map_hash)
{
    // Independent vectors for the short, whole-word and overlapping-tail cases.
    char const* text = "_abcdefghijklmnopqrstuvwxyz012345";
    if constexpr (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) {
        cons ssize sizes[]{0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32};
        cons u64 expected[]{
            0x647bb7e6bd8db045, 0x0e596ecf190f11ad, 0x9618c7d418e3ab33, 0xf74c23982562511b,
            0x797dfb28ee93606d, 0xd6a37aa09a0c0bd6, 0x2628b7be859f293a, 0x4df53b2c8b4a37d5,
            0x2ee16e4581dc9088, 0x3a6a8338b44d6526, 0xe746b22b53a82808, 0x963ce01a292d2ed6,
            0xfdf656ca4cbc92db, 0xcc8d6c8e7d2cc33a,
        };
        for (ssize i = 0; i < count_of(sizes); i += 1) {
            cx_assert_hard(hash(string_from_ptr(text + 1, sizes[i]), 42) == expected[i]);
        }
    }
    cx_assert_hard(hash(UserID{17}, 43) == hash(u64(17), 43));
    cx_assert_hard(hash(+0.0, 42) == hash(-0.0f, 42));
    cx_assert_hard(hash(3.125f, 17) == hash(3.125, 17));
    map<f64, s32> floats{};
    cx_assert_hard(!get<1>(insert(floats, -0.0, 7)));
    cx_assert_hard(!get<1>(insert(floats, +0.0, 8)));
    cx_assert_hard(len(floats) == 1 && *get(floats, -0.0) == 8);
    cx_assert_hard(!cx_delete(floats));

    char a[] = "abc";
    char b[] = "abc";
    map<char const*, s32> pointers{};
    cx_assert_hard(!get<1>(insert(pointers, a, 17)));
    cx_assert_hard(!get<1>(insert(pointers, null, 18)));
    cx_assert_hard(!get(pointers, b) && *get(pointers, null) == 18);
    cx_assert_hard(!cx_delete(pointers));

    map<cstring, s32> cstrings{};
    cx_assert_hard(!get<1>(insert(cstrings, {a}, 7)));
    cx_assert_hard(*get(cstrings, {b}) == 7);
    cx_assert_hard(!get<1>(insert(cstrings, {}, 42)));
    cx_assert_hard(!get<1>(insert(cstrings, {""}, 11)));
    cx_assert_hard(*get(cstrings, {}) == 42 && *get(cstrings, {""}) == 11);
    cx_assert_hard(!cx_delete(cstrings));

    u16 x[]{'a', 'b', 'c', 'd', 0};
    u16 y[]{'a', 'b', 'X', 'Y', 0};
    cx_assert_hard(hash(string16{x, 4}, 42) != hash(string16{y, 4}, 42));
    cx_assert_hard(hash(cstring16{x}, 42) == hash(string16{x, 4}, 42));
    map<string16, s32> wide{};
    cx_assert_hard(!get<1>(insert(wide, {x, 4}, 11)));
    cx_assert_hard(!get<1>(insert(wide, {y, 4}, 22)));
    cx_assert_hard(*get(wide, {x, 4}) == 11 && *get(wide, {y, 4}) == 22);
    cx_assert_hard(!cx_delete(wide));
}

CX_TEST_DEFINE(map_entries)
{
    struct Defaults
    {
        s32 value = 42;
    };
    map<game::Entity, Defaults> m{};
    game::Entity a, b;
    mem_set(&a, 0xAA, size_of(a));
    mem_set(&b, 0xBB, size_of(b));
    a.kind = 5;
    b.kind = 7;
    a.id = b.id = 99;
    a.name = string_from_ptr("first", 5);
    b.name = string_from_ptr("second", 6);
    auto [key, val, added, err] = entry(m, a);
    static_assert(SameAs<declt(key), game::Entity const*> && SameAs<declt(val), Defaults*>);
    cx_assert_hard(!err && added && val->value == 42);
    val->value = 17;
    auto [stored, found, inserted, lookup_err] = entry(m, b);
    cx_assert_hard(!lookup_err && !inserted && stored == key && found == val);
    cx_assert_hard(found->value == 17 && stored->name == a.name);
    auto [replaced, replace_err] = insert(m, b, {123});
    cx_assert_hard(!replace_err && replaced == val && key->kind == 5 && len(m) == 1);
    cx_assert_hard(!get<1>(insert(m, *key, *val)));
    auto [previous, updated, existed] = upsert(m, b, {321});
    cx_assert_hard(existed && previous.name.buf == a.name.buf && updated == val);
    auto [old_key, old_val] = remove(m, b);
    cx_assert_hard(old_key.name.buf == a.name.buf && old_val.value == 321);
    auto [missing, fallback] = remove(m, a);
    cx_assert_hard(!missing.id && fallback.value == 42 && !len(m));
    auto [absent, fresh, found_previous] = upsert(m, b, {11});
    cx_assert_hard(!found_previous && !absent.id && fresh == get(m, a) && fresh->value == 11);
    cx_assert_hard(!cx_delete(m));

    map<u32, u8[4]> arrays{};
    u8 bytes[]{1, 2, 3, 4};
    cx_assert_hard(!get<3>(entry(arrays, 7)));
    cx_assert_hard(!get<1>(insert(arrays, 7, bytes)));
    auto [id, copy] = remove(arrays, 7);
    static_assert(SameAs<declt(copy), u8[4]>);
    cx_assert_hard(id == 7 && mem_equal(copy, bytes, 4));
    auto missing_array = remove(arrays, 7);
    static_assert(SameAs<declt(get<1>(missing_array)), u8 (&)[4]>);
    cx_assert_hard(!get<1>(missing_array)[0]);
    cx_assert_hard(!cx_delete(arrays));

    // Both arguments refer to the entry displaced by this insertion.
    map<Probe, Probe> aliases{};
    cx_assert_hard(!get<1>(insert(aliases, {8, 1}, {23, 2})));
    auto [k0, v0, added0, err0] = entry(aliases, {9, 3});
    cx_assert_hard(!err0 && added0);
    *v0 = {16, 4};
    auto [v1, err1] = insert(aliases, *v0, *k0);
    cx_assert_hard(!err1 && v1 == get(aliases, {16, 4}) && v1->id == 3);
    cx_assert_hard(get(aliases, {9, 3})->id == 4 && !cx_delete(aliases));

    Counts counts{};
    _test_map_type_operators(counts);
    string prefix = string_from_ptr("a", 1);
    string full = string_from_ptr("a\0b", 3);
    cx_assert_hard(!get<1>(insert(counts, prefix, 1)));
    cx_assert_hard(!get<1>(insert(counts, full, 2)));
    cx_assert_hard(!get<1>(insert(counts, {}, 3)));
    for (auto [k, v] : counts) {
        static_assert(SameAs<declt(k), string const*> && SameAs<declt(v), ssize*>);
        *v += 10;
    }
    Counts const& view = counts;
    ssize sum = 0;
    for (auto [k, v] : view) {
        static_assert(SameAs<declt(v), ssize const*>);
        cx_assert_hard(v == get(view, *k));
        sum += *v;
    }
    cx_assert_hard(sum == 36 && *get(view, string_from_ptr("a\0b", 3)) == 12);
    cx_assert_hard(!cx_delete(counts));
}

CX_TEST_DEFINE(map_entry_init)
{
    sloc u32 serial;
    serial = 0;
    struct Value
    {
        u32 const  id = ++serial;
        u32        count;
    };
    map<Probe, Value[2]> m{};
    Value pair[]{{11, 1}, {22, 2}};
    cx_assert_hard(!get<1>(insert(m, {8, 0}, pair)));
    cx_assert_hard(get<1>(upsert(m, {9, 1}, pair)) && !serial);

    // Displace the pair at slot one. Only the new array runs its initializers.
    auto [key, val, added, err] = entry(m, {16, 2});
    cx_assert_hard(!err && added && val == get(m, *key));
    cx_assert_hard((*val)[0].id == 1 && (*val)[1].id == 2 && !(*val)[1].count);
    cx_assert_hard((*get(m, {9, 1}))[1].count == 2);
    (*val)[1].count = 7;
    cx_assert_hard(get<1>(entry(m, *key)) == val && serial == 2 && (*val)[1].count == 7);

    for (u32 i = 3; i < 6; i += 1) {
        cx_assert_hard(!get<1>(insert(m, {8 + i, i}, pair)));
    }
    // Growth consumes the old scratch before releasing that allocation.
    auto [fresh, next, inserted, grow_err] = entry(m, {8, 6});
    cx_assert_hard(!grow_err && inserted && cap(m) == 16 && next == get(m, *fresh));
    cx_assert_hard(serial == 4 && (*next)[0].id == 3 && (*next)[1].id == 4);
    cx_assert_hard(!(*next)[1].count && (*get(m, {16, 2}))[1].count == 7);
    cx_assert_hard(!cx_delete(m));
}

CX_TEST_DEFINE(map_tombstones)
{
    map<Probe, u32> m{};
    // Four pairs with distinct homes leave no physical empty slot at only 50% live load.
    for (u32 i = 0; i < 8; i += 2) {
        u64 code = i + 8;
        cx_assert_hard(!get<1>(insert(m, {code, i}, i)));
        cx_assert_hard(!get<1>(insert(m, {code, i + 1}, i + 1)));
        auto ptr = get(m, {code, i + 1});
        cx_assert_hard(get<0>(remove(m, {code, i})).code == code);
        cx_assert_hard(get(m, {code, i + 1}) == ptr);
    }
    cx_assert_hard(cap(m) == 8 && len(m) == 4);
    cx_assert_hard(!contains(m, {9, 90}));
    cx_assert_hard(!get<1>(insert(m, {8, 1}, 100)));
    cx_assert_hard(len(m) == 4 && *get(m, {8, 1}) == 100);
    auto [key, val, added, err] = entry(m, {9, 90});
    cx_assert_hard(!err && added && key->id == 90 && val == get(m, {9, 90}));
    for (u32 i = 0; i < 8; i += 2) {
        cx_assert_hard(contains(m, {i + 8, i + 1}));
    }
    clear(m);
    cx_assert_hard(!len(m) && cap(m) == 8);

    // A single cluster wraps around slot zero. Delete every second entry in place.
    for (u32 i = 0; i < 96; i += 1) {
        auto [p, insert_err] = insert(m, {127, i}, i);
        cx_assert_hard(!insert_err && p == get(m, {127, i}));
    }
    ssize visits = 0;
    for (auto [k, v] : m) {
        visits += 1;
        cx_assert_hard(*v == k->id);
        if (!(*v & 1)) {
            cx_assert_hard(get<0>(remove(m, *k)).code == 127);
        }
    }
    cx_assert_hard(visits == 96 && len(m) == 48);
    for (u32 i = 0; i < 96; i += 1) {
        auto [k, p, fresh, entry_err] = entry(m, {127, i});
        cx_assert_hard(!entry_err && fresh == !(i & 1) && p == get(m, {127, i}));
        cx_assert_hard(k->id == i && *p == (fresh ? 0 : i));
        *p = i;
    }
    cx_assert_hard(cap(m) == 128 && len(m) == 96);
    cx_assert_hard(!cx_delete(m));
}

CX_TEST_DEFINE(map_shift_wrap)
{
    // Maintain 75% live load. At step 20 the new entry lands at slot 6, but the
    // backward shift through slots 7 and 0 eventually moves it again, to slot 5.
    map<Probe, u32> m{};
    u64 random = 34523;
    Probe keys[6];
    for (u32 j = 0; j < count_of(keys); j += 1) {
        keys[j] = {8 + j, j};
        cx_assert_hard(!get<1>(insert(m, keys[j], j)));
    }
    for (u32 i = 0; i < 10000; i += 1) {
        random = 6364136223846793005ull * random + 1;
        auto j = u32((random >> 32) % count_of(keys));
        auto [old, value] = remove(m, keys[j]);
        cx_assert_hard(old == keys[j] && value == j);
        keys[j].code = (i + 2) * 8 + ((random >> 23) & 7);
        auto [key, val, added, err] = entry(m, keys[j]);
        cx_assert_hard(!err && added && *key == keys[j] && val == get(m, keys[j]));
        *val = j;
    }
    cx_assert_hard(cap(m) == 8 && len(m) == 6 && !cx_delete(m));
}

template<typename K, typename V>
fn _test_map_layout() noexce -> void
{
    map<K, V> m{};
    for (u32 i = 0; i < 201; i += 1) {
        K key{};
        V val{};
        key.data[0] = u8(i);
        val.data[0] = u8(i + 1);
        auto [ptr, err] = insert(m, key, val);
        cx_assert_hard(!err && ptr == get(m, key));
    }
    for (u32 i = 0; i < 201; i += 1) {
        K key{};
        key.data[0] = u8(i);
        auto ptr = get(m, key);
        cx_assert_hard(ptr && ptr->data[0] == u8(i + 1));
    }
    for (auto [k, v] : m) {
        cx_assert_hard(is_aligned(k, align_of(K)) && is_aligned(v, align_of(V)));
        cx_assert_hard(v->data[0] == k->data[0] + 1);
        if constexpr (size_of(K) <= 64) {
            cx_assert_hard((uptr(k) % 64) + size_of(K) <= 64);
        }
        if constexpr (size_of(V) <= 64) {
            cx_assert_hard((uptr(v) % 64) + size_of(V) <= 64);
        }
    }
    cx_assert_hard(!cx_delete(m));
}

CX_TEST_DEFINE(map_layout)
{
    using game::Bytes;
    _test_map_layout<Bytes<3>, Bytes<12>>();
    _test_map_layout<Bytes<12>, Bytes<24>>();
    _test_map_layout<Bytes<48>, Bytes<72>>();
    using Wide = Bytes<256, 256>;
    _test_map_layout<Bytes<1>, Wide>();
    _test_map_layout<Wide, Bytes<3>>();
    map<u8, Wide> m{};
    auto [p, err] = insert(m, 1, {});
    cx_assert_hard(!err && cap(m) == 8 && is_aligned(p, 256));
    auto s = _map_storage(m);
    cx_assert_hard(is_aligned(s.hs, 64) && is_aligned(s.sv, 256));
    cx_assert_hard(!cx_delete(m));
}

struct MapAllocator
{
    b32      reject_alloc;
    mutaptr  reject_free;
    ssize    allocated;
    ssize    released;
    ssize    calls;
};

fn _test_map_allocator(
    mutaptr    data,
    AllocMode  mode,
    ssize      size,
    ssize      align,
    mutaptr    ptr,
    ssize      old_size,
    SourceLoc  loc
) noexce -> Res<slice<u8>, AllocError> {
    auto& a = *cast(MapAllocator*, data);
    a.calls += 1;
    if (mode == AllocMode_Free) {
        if (ptr == a.reject_free) {
            return {{}, AllocError_InvalidPointer};
        }
        a.released += old_size;
        return {{}, mem_free_size(heap_allocator(), ptr, old_size, loc)};
    }
    cx_assert_hard(mode == AllocMode_Alloc || mode == AllocMode_AllocNonZeroed);
    if (a.reject_alloc) {
        return {{}, AllocError_Exhausted};
    }
    auto [bytes, err] = mem_alloc_bytes_non_zeroed(heap_allocator(), size, align, loc);
    cx_assert_hard(!err);
    a.allocated += size;
    mem_set(bytes.buf, mode == AllocMode_Alloc ? 0 : 0xCC, size);
    return {bytes, none};
}

CX_TEST_DEFINE(map_allocator)
{
    using M = map<s32, s32>;
    MapAllocator state{};
    Allocator alc{_test_map_allocator, &state};
    auto m = cx_make<M>(alc);
    cx_assert_hard(!cap(m) && !len(m) && state.calls == 0);
    cx_assert_hard(reserve(m, -1) == AllocError_InvalidArgument);
    cx_assert_hard(reserve(m, MAX_SSIZE) == AllocError_Exhausted);
    cx_assert_hard(reserve(m, ssize(1) << 59) == AllocError_Exhausted);
    cx_assert_hard(!state.calls && !cx_delete(m));

    auto [reserved, reserve_err] = cx_make_non_zeroed<M>(9, alc);
    cx_assert_hard(!reserve_err && cap(reserved) == 16 && !len(reserved));
    cx_assert_hard(!get<1>(insert(reserved, 1, 42)) && *get(reserved, 1) == 42);
    cx_assert_hard(!cx_delete(reserved) && state.allocated == state.released);

    state.reject_alloc = true;
    auto [empty, make_err] = cx_make<M>(9, alc);
    cx_assert_hard(make_err == AllocError_Exhausted && !cap(empty) && empty.raw.alc.data == &state);
    auto [key, val, added, err] = entry(m, 0);
    cx_assert_hard(err && !key && !val && !added && !cap(m));
    state.reject_alloc = false;
    for (s32 i = 0; i < 6; i += 1) {
        cx_assert_hard(!get<1>(insert(m, i, 2 * i)));
    }
    cx_assert_hard(cap(m) == 8 && len(m) == 6);
    auto ptr = get(m, 2);
    state.reject_alloc = true;
    auto [updated, update_err] = insert(m, 2, 100);
    cx_assert_hard(!update_err && updated == ptr && *ptr == 100);
    cx_assert_hard(!get<3>(entry(m, 2)));
    auto [failed, grow_err] = insert(m, 6, *ptr);
    cx_assert_hard(!failed && grow_err == AllocError_Exhausted);
    cx_assert_hard(!get<1>(upsert(m, 6, *ptr)));
    cx_assert_hard(len(m) == 6 && get(m, 2) == ptr && !contains(m, 6));
    state.reject_alloc = false;
    state.reject_free = _map_data(m.raw);
    cx_assert_hard(reserve(m, 16) == AllocError_InvalidPointer);
    cx_assert_hard(cap(m) == 8 && get(m, 2) == ptr && *ptr == 100);
    state.reject_free = null;
    cx_assert_hard(!get<1>(insert(m, 6, *ptr)));
    cx_assert_hard(cap(m) == 16 && *get(m, 6) == 100);
    cx_assert_hard(!reserve_non_zeroed(m, 129) && cap(m) == 256);
    state.reject_alloc = true;
    cx_assert_hard(get<1>(shrink(m)) == AllocError_Exhausted && cap(m) == 256);
    state.reject_alloc = false;
    cx_assert_hard(get<0>(shrink(m)) && cap(m) == 16 && len(m) == 7);
    remove(m, 0);
    cx_assert_hard(len(m) == 6 && !get<0>(shrink(m)));
    clear(m);
    cx_assert_hard(get<0>(shrink(m)) && cap(m) == 8);
    cx_assert_hard(!cx_delete(m) && state.allocated == state.released);

    M lazy{};
    auto previous = current_allocator();
    current_context().allocator = alc;
    cx_assert_hard(!reserve(lazy, 5));
    current_context().allocator = previous;
    cx_assert_hard(!reserve(lazy, 10) && lazy.raw.alc.data == &state);
    cx_assert_hard(!cx_delete(lazy) && state.allocated == state.released);

    DefaultTempAllocator arena{};
    auto temp = cx_make<M>(default_temp_allocator(arena));
    for (s32 i = 0; i < 65; i += 1) {
        cx_assert_hard(!get<1>(insert(temp, i, i)));
    }
    cx_assert_hard(*get(temp, 7) == 7);
    cx_assert_hard(cx_delete(temp) == AllocError_ModeNotImplemented);
    cx_assert_hard(!default_temp_allocator_destroy(arena));
}

// Exercise mixed operations against a dense reference set, with forced collisions and
// reserved hash bits. The seed-independent hashes make failures reproducible.
CX_TEST_DEFINE(map_churn)
{
    map<Probe, u32> m{};
    u32 random = 1234567;
    cons u32 widths[]{9, 19, 47, 127};
    for (u32 width : widths) {
        u32 values[128]{};
        ssize count = 0;
        for (u32 i = 1; i <= 50000; i += 1) {
            random = 1664525 * random + 1013904223;
            u32 id = (random >> 8) % width;
            Probe key{(id % 3 == 0 ? MAP_TOMBSTONE_MASK : 0) | (id * 17 % width), id};
            if (random >> 31) {
                auto [k, v] = remove(m, key);
                cx_assert_hard(v == values[id]);
                if (v) {
                    cx_assert_hard(k == key);
                    values[id] = 0;
                    count -= 1;
                }
            } else {
                auto [k, p, fresh, err] = entry(m, key);
                cx_assert_hard(!err && fresh == !values[id] && *k == key && *p == values[id]);
                cx_assert_hard(p == get(m, key));
                count += fresh;
                *p = values[id] = i;
            }
            cx_assert_hard(len(m) == count);
            if (i % 31 == 0) {
                ssize seen = 0;
                for (auto [k, v] : m) {
                    cx_assert_hard(*v == values[k->id] && get(m, *k) == v);
                    seen += 1;
                }
                cx_assert_hard(seen == count);
            }
        }
        clear(m);
    }
    cx_assert_hard(!cx_delete(m));
}

}  // namespace cx

using OutsideMap = cx::map<cx::string, cx::s32>;
static_assert(cx::SameAs<key_in(OutsideMap{}), cx::string>);
static_assert(cx::SameAs<cval_in(OutsideMap{}), cx::s32 const>);

int main()
{
    CX_TEST_CASE(map_hash);
    CX_TEST_CASE(map_entries);
    CX_TEST_CASE(map_entry_init);
    CX_TEST_CASE(map_tombstones);
    CX_TEST_CASE(map_shift_wrap);
    CX_TEST_CASE(map_layout);
    CX_TEST_CASE(map_allocator);
    CX_TEST_CASE(map_churn);
}
