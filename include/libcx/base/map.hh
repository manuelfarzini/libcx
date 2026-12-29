/** @file libcx/base/map.hh **/

#ifndef CX_BASE_MAP_HH
#define CX_BASE_MAP_HH

#include "libcx/base/allocator.hh"
#include "libcx/base/concept.hh"
#include "libcx/base/context.hh"
#include "libcx/base/hash.hh"
#include "libcx/base/memory.hh"
#include "libcx/base/prelude.hh"
#include "libcx/base/trait.hh"
#include "libcx/base/tuple.hh"

namespace cx {

using MapHash = u64;

odef cons ssize MAP_CACHE_LINE_SIZE = 64;
odef cons usize MAP_MIN_LOG2_CAPACITY = 3;
odef cons uptr MAP_CAP_MASK = 63;
odef cons MapHash MAP_TOMBSTONE_MASK = MapHash(1) << 63;

/**
    Keys compare by `==` and provide `hash(key, seed)` in their associated namespace.
    Equality must be an equivalence relation, and equal keys must hash alike for every seed.
    In particular, NaNs are not valid keys with ordinary floating-point equality.
**/
template<typename K>
concept MapKey = StorageType<K> && !is_array<K> &&
    requires (K const& a, K const& b, u64 seed) {
        { a == b } noexce -> OneOf<bool, b32>;
        { hash(a, seed) } noexce -> SameAs<u64>;
    };

/** The low six bits of a nonzero `data` hold log2 of the slot count. **/
struct RawMap
{
    uptr       data;
    ssize      len;
    Allocator  alc;
};

/**
    An open-addressed Robin Hood map. An empty aggregate can be used immediately.
    @inv
    - `len` counts live entries only, at most three quarters of `cap`.
    - Allocated storage has a power-of-two capacity of at least eight slots.
    @inf
    - An empty allocator handle selects the current allocator on first growth.
    - A shallow copy shares the storage but has its own `data`, `len` and allocator handle.
      Replacing a value is visible through all copies. A structural change (adding or
      removing a key, clearing, resizing or releasing storage) invalidates all other
      copies, even without reallocation. Use references to share a mutable map.
    - Release the storage once. Keys and values have no implicit cleanup.
    - Borrowed key contents must stay accessible and unchanged while stored.
    - Inserting a new key can move entries even without growth. Reallocation invalidates
      all pointers and iterators, as do clear and release. Removal invalidates only
      the removed entry; an iterator at its slot can still be advanced.
    - With an arena that does not support individual release, old blocks live until reset.
**/
template<MapKey K, StorageType V>
struct map
{
    using Key = K;
    using Val = V;

    RawMap raw;
};

CX_DEF_CONCEPT(map, is_map, SomeMap, (typename K, typename V), (K, V));

template<SomeMap M> using KeyIn = typename Plain<M>::Key;
template<SomeMap M> using ValIn = typename Plain<M>::Val;
template<SomeMap M> using CKeyIn = KeyIn<M> const;
template<SomeMap M> using CValIn = ValIn<M> const;

#ifndef key_in
#    define key_in(m) ::cx::KeyIn<declt(m)>
#endif
#ifndef ckey_in
#    define ckey_in(m) ::cx::CKeyIn<declt(m)>
#endif
#ifndef val_in
#    define val_in(m) ::cx::ValIn<declt(m)>
#endif
#ifndef cval_in
#    define cval_in(m) ::cx::CValIn<declt(m)>
#endif

static_assert(size_of(RawMap) == 32);

template<SomeMap M>
cons fn len(M const& m) noexce -> ssize
{
    return m.raw.len;
}

template<SomeMap M>
cons fn cap(M const& m) noexce -> ssize
{
    return m.raw.data ? ssize(usize(1) << (m.raw.data & MAP_CAP_MASK)) : 0;
}

cx_inline fn _map_data(RawMap const& m) noexce -> byteptr
{
    return byteptr(m.data & ~MAP_CAP_MASK);
}

cx_inline cons fn _map_resize_threshold(ssize capacity) noexce -> ssize
{
    return capacity - capacity / 4;
}

template<SomeMap M>
fn _rep_ok(M const& m) noexce -> b32
{
    if (!m.raw.data) {
        return len(m) == 0;
    }
    return m.raw.alc.call && _map_data(m.raw) &&
           (m.raw.data & MAP_CAP_MASK) >= MAP_MIN_LOG2_CAPACITY &&
           cap(m) > 0 && len(m) >= 0 && len(m) <= _map_resize_threshold(cap(m));
}

cx_inline cons fn _map_ceil_log2(usize n) noexce -> usize
{
    return n <= 1 ? 0 : 64 - __builtin_clzll(n - 1);
}

cx_inline fn _map_seed(RawMap const& m) noexce -> u64
{
    return _hash_fold(m.data & ~MAP_CAP_MASK, 0x94d049bb133111ebull);
}

template<MapKey K>
cx_inline fn _map_hash(K const& key, u64 seed) noexce -> MapHash
{
    if constexpr (is_floating<K>) {
        cx_assert(key == key);
    }
    MapHash h = hash(key, seed) & ~MAP_TOMBSTONE_MASK;
    return h | MapHash(h == 0);
}

template<MapKey K>
fn _map_hash_key(readptr key, u64 seed) noexce -> MapHash
{
    return _map_hash(*cast(K const*, key), seed);
}

cx_inline cons fn _map_hash_is_valid(MapHash h) noexce -> b32
{
    return h != 0 && !(h & MAP_TOMBSTONE_MASK);
}

cx_inline cons fn _map_probe_distance(MapHash h, usize pos, usize mask) noexce -> usize
{
    return (pos - h) & mask;
}

// Cells and storage layout

/** Packs whole elements into 64-byte cells, padding larger elements to whole cells. **/
template<StorageType T>
struct align_as(max2(MAP_CACHE_LINE_SIZE, align_of(T))) MapCell
{
    glob cons ssize count = max2(ssize(1), MAP_CACHE_LINE_SIZE / size_of(T));
    T data[count];
};

struct MapCellInfo
{
    ssize  size_of_type;
    ssize  align_of_type;
    ssize  size_of_cell;
    usize  elements_per_cell;
    u64    reciprocal;
};

using MapHashProc = proc (*)(readptr key, u64 seed) noexce -> MapHash;

struct MapInfo
{
    MapCellInfo const*  ks;
    MapCellInfo const*  vs;
    MapHashProc         key_hasher;
};

template<StorageType T>
odef cons MapCellInfo _map_cell_info = {
    size_of(T), align_of(T), size_of(MapCell<T>), usize(MapCell<T>::count),
    MapCell<T>::count == 1 ? 0 : u64(-1) / usize(MapCell<T>::count) + 1,
};

template<SomeMap M>
odef cons MapInfo _map_info = {
    &_map_cell_info<KeyIn<M>>,
    &_map_cell_info<ValIn<M>>,
    _map_hash_key<KeyIn<M>>,
};

template<typename Cell>
cx_inline fn _map_cell_index(Cell* cells, usize i) noexce -> auto*
{
    if constexpr (size_of(Cell) == size_of(Cell::data)) {
        // Packed regions are arrays of elements, with no intermediate cell boundaries.
        return cast(declt(&cells->data[0]), cells) + i;
    }
    cons usize n = usize(Cell::count);
    return &cells[i / n].data[i % n];
}

cx_inline fn _map_cell_index(byteptr base, MapCellInfo const& info, usize i) noexce -> byteptr
{
    usize n = info.elements_per_cell;
    if (n == 1) {
        return base + i * info.size_of_cell;
    }
    usize offset = i * info.size_of_type;
    usize padding = info.size_of_cell - n * info.size_of_type;
    if (padding) {
        // High half of i * ceil(2^64 / n). Here n <= 21 and i < 2^59.
        usize cell = usize((__uint128_t(i) * info.reciprocal) >> 64);
        offset += cell * padding;
    }
    return base + offset;
}

struct MapLayout
{
    ssize  vals;
    ssize  hashes;
    ssize  scratch_keys;
    ssize  scratch_vals;
    ssize  size;
    ssize  align;
};

cx_inline cons fn _map_cell_count(usize count, MapCellInfo const& info) noexce -> usize
{
    return (count + info.elements_per_cell - 1) / info.elements_per_cell;
}

// A region ends after its last whole cell, not at the address of the next logical element.
// Keep offsets wide until the entire allocation is known to fit in ssize.
cx_inline cons fn _map_layout(usize capacity, MapInfo const& info) noexce -> MapLayout
{
    using Wide = __uint128_t;
    auto& k = *info.ks;
    auto& v = *info.vs;
    ssize ka = max2(MAP_CACHE_LINE_SIZE, k.align_of_type);
    ssize va = max2(MAP_CACHE_LINE_SIZE, v.align_of_type);
    Wide km = Wide(ka - 1);
    Wide vm = Wide(va - 1);

    Wide vals = (Wide(_map_cell_count(capacity, k)) * k.size_of_cell + vm) & ~vm;
    Wide hashes = vals + Wide(_map_cell_count(capacity, v)) * v.size_of_cell;
    Wide sk = (hashes + Wide(capacity) * size_of(MapHash) + km) & ~km;
    Wide sv = (sk + Wide(_map_cell_count(2, k)) * k.size_of_cell + vm) & ~vm;
    Wide size = sv + Wide(_map_cell_count(2, v)) * v.size_of_cell;
    return {ssize(vals), ssize(hashes), ssize(sk), ssize(sv),
            size <= Wide(MAX_SSIZE) ? ssize(size) : -1, max2(ka, va)};
}

struct MapStorage
{
    byteptr   ks;
    byteptr   vs;
    MapHash*  hs;
    byteptr   sk;
    byteptr   sv;
    usize     mask;
};

cx_inline fn _map_storage(byteptr data, usize capacity, MapLayout layout) noexce -> MapStorage
{
    return {data, data + layout.vals, cast(MapHash*, data + layout.hashes),
            data + layout.scratch_keys, data + layout.scratch_vals, capacity - 1};
}

template<SomeMap M>
cx_inline fn _map_storage(M const& m) noexce -> MapStorage
{
    cx_assert(m.raw.data);
    usize capacity = usize(1) << (m.raw.data & MAP_CAP_MASK);
    return _map_storage(_map_data(m.raw), capacity, _map_layout(capacity, _map_info<M>));
}

// Lookup

// On a miss, resume insertion at the first tombstone or displacement, skipping the
// already-probed prefix. A tombstone alone does not establish that the key is absent.
template<bool inserting, MapKey K>
cx_inline
fn _map_probe(MapStorage const& s, MapHash h, K const& key) noexce -> Res<usize, b32>
{
    usize pos = h & s.mask;
    usize deleted = s.mask + 1;
    for (usize distance = 0; ; distance += 1) {
        MapHash current = s.hs[pos];
        if (current == h && *_map_cell_index(cast(MapCell<K> const*, s.ks), pos) == key) {
            return {pos, true};
        }
        if (!current || distance > _map_probe_distance(current, pos, s.mask)) {
            return {deleted <= s.mask ? deleted : pos, false};
        }
        if constexpr (inserting) {
            if ((current & MAP_TOMBSTONE_MASK) && deleted > s.mask) {
                deleted = pos;
            }
        }
        pos = (pos + 1) & s.mask;
    }
}

/** Returns the stored value or `null` for a missing key. **/
template<SomeMap M>
fn get(M const& m, CKeyIn<M>& key) noexce -> CValIn<M>*
{
    cx_assert(_rep_ok(m));
    if (len(m) == 0) {
        return null;
    }
    auto s = _map_storage(m);
    auto [pos, found] = _map_probe<false>(s, _map_hash(key, _map_seed(m.raw)), key);
    if (!found) {
        return null;
    }
    using V = ValIn<M>;
    return _map_cell_index(cast(MapCell<V> const*, s.vs), pos);
}

/** Returns a mutable pointer without inserting an absent key. **/
template<SomeMap M>
fn get(M& m, CKeyIn<M>& key) noexce -> ValIn<M>* with (!is_const<M>)
{
    using V = ValIn<M>;
    M const& view = m;
    return cast(V*, get(view, key));
}

template<SomeMap M>
fn contains(M const& m, CKeyIn<M>& key) noexce -> b32
{
    return get(m, key) != null;
}

/** Removes every entry while retaining capacity and the allocator. **/
template<SomeMap M>
fn clear(M& m) noexce -> void with (!is_const<M>)
{
    cx_assert(_rep_ok(m));
    if (m.raw.data) {
        mem_zero(_map_storage(m).hs, cap(m) * size_of(MapHash));
        m.raw.len = 0;
    }
}

/**
    Removes a key without moving any other entry. Removal during iteration is supported.
    @ret
    - The stored key and value, or value-initialized results on a miss.
**/
template<SomeMap M>
fn remove(M& m, CKeyIn<M>& key) noexce -> Res<KeyIn<M>, ValIn<M>> with (!is_const<M>)
{
    cx_assert(_rep_ok(m));
    if (!len(m)) {
        return {};
    }
    auto s = _map_storage(m);
    auto [pos, found] = _map_probe<false>(s, _map_hash(key, _map_seed(m.raw)), key);
    if (!found) {
        return {};
    }
    usize next = (pos + 1) & s.mask;
    MapHash h = s.hs[next];
    if (!h || _map_probe_distance(h, next, s.mask) == 0) {
        s.hs[pos] = 0;
    } else {
        s.hs[pos] |= MAP_TOMBSTONE_MASK;
    }
    m.raw.len -= 1;
    using K = KeyIn<M>;
    using V = ValIn<M>;
    auto stored_key = _map_cell_index(cast(MapCell<K> const*, s.ks), pos);
    auto stored_val = _map_cell_index(cast(MapCell<V> const*, s.vs), pos);
    if constexpr (is_array<V>) {
        Res<K, V> result{*stored_key, {}};
        mem_copy_no_over(&get<1>(result), stored_val, 1);
        return result;
    } else {
        return {*stored_key, *stored_val};
    }
}

// Robin Hood insertion

cx_inline
fn _map_place(
    MapStorage const& s, MapInfo const& info, usize pos, MapHash h, readptr key, readptr val
) noexce -> void {
    mem_copy_no_over(_map_cell_index(s.ks, *info.ks, pos), key, info.ks->size_of_type);
    mem_copy_no_over(_map_cell_index(s.vs, *info.vs, pos), val, info.vs->size_of_type);
    s.hs[pos] = h;
}

// Deferred backward shift from Odin's map_insert_hash_dynamic_with_key. When tombstones
// fill every free slot the shift can wrap around and move the new entry again. Track it
// by slot throughout the shift; mask + 1 means it is currently carried in scratch.
cx_noinline
fn _map_shift(
    MapStorage const&  s,
    MapInfo const&     info,
    usize              pos,
    MapHash            h,
    byteptr            key,
    byteptr            val,
    usize              result
) noexce -> usize {
    auto& k = *info.ks;
    auto& v = *info.vs;
    usize distance = _map_probe_distance(h, pos, s.mask);
    s.hs[pos] = 0;
    usize ahead = 1;
    usize src = (pos + 1) & s.mask;
    MapHash current;

    // Move only entries whose home precedes that of the carried pair. At pos
    // their probe distance would be the current distance at src minus ahead.
    for (;;) {
        current = s.hs[src];
        if (current & MAP_TOMBSTONE_MASK) {
            s.hs[src] = 0;
            ahead += 1;
        } else if (!current || _map_probe_distance(current, src, s.mask) <= distance + ahead) {
            _map_place(s, info, pos, h, key, val);
            if (result > s.mask) {
                result = pos;
            }
            break;
        } else {
            _map_place(s, info, pos, current, _map_cell_index(s.ks, k, src),
                       _map_cell_index(s.vs, v, src));
            if (src == result) {
                result = pos;
            }
            s.hs[src] = 0;
            pos = (pos + 1) & s.mask;
            distance += 1;
        }
        src = (src + 1) & s.mask;
    }

    // The remaining entries are already in Robin Hood order. Instead of carrying
    // each through scratch, shift directly by the remaining gap (often zero).
    // As in Odin, once an entry reaches home the final shift moves the rest of
    // the cluster, including tombstones, until the next home or empty slot.
    usize gap = ahead - 1;
    b32 tail = false;
    while (current) {
        if (!tail && (current & MAP_TOMBSTONE_MASK)) {
            s.hs[src] = 0;
            gap += 1;
        } else {
            usize probed = _map_probe_distance(current, src, s.mask);
            if (!probed) {
                break;
            }
            if (probed <= gap) {
                tail = true;
                gap = probed;
            }
            if (gap) {
                pos = (src - gap) & s.mask;
                _map_place(s, info, pos, current, _map_cell_index(s.ks, k, src),
                           _map_cell_index(s.vs, v, src));
                if (src == result) {
                    result = pos;
                }
                s.hs[src] = 0;
            }
        }
        src = (src + 1) & s.mask;
        current = s.hs[src];
    }
    return result;
}

// The incoming pair is already in scratch slot zero. Inline the swap loop with
// constant cell metadata on the typed path.
cx_inline
fn _map_displace(
    MapStorage const& s, MapInfo const& info, usize pos, MapHash h
) noexce -> usize {
    auto& k = *info.ks;
    auto& v = *info.vs;
    usize result = s.mask + 1;
    usize distance = _map_probe_distance(h, pos, s.mask);
    auto key = s.sk;
    auto val = s.sv;
    auto saved_key = _map_cell_index(s.sk, k, 1);
    auto saved_val = _map_cell_index(s.sv, v, 1);
    for (;;) {
        MapHash current = s.hs[pos];
        if (!current) {
            _map_place(s, info, pos, h, key, val);
            return result <= s.mask ? result : pos;
        }
        if (current & MAP_TOMBSTONE_MASK) {
            return _map_shift(s, info, pos, h, key, val, result);
        }
        usize probed = _map_probe_distance(current, pos, s.mask);
        if (distance > probed) {
            if (result > s.mask) {
                result = pos;
            }
            // Alternate scratch slots instead of copying the carried pair a third time.
            mem_copy_no_over(saved_key, _map_cell_index(s.ks, k, pos), k.size_of_type);
            mem_copy_no_over(saved_val, _map_cell_index(s.vs, v, pos), v.size_of_type);
            _map_place(s, info, pos, h, key, val);
            auto prev_key = key;
            auto prev_val = val;
            key = saved_key;
            val = saved_val;
            saved_key = prev_key;
            saved_val = prev_val;
            h = current;
            distance = probed;
        }
        pos = (pos + 1) & s.mask;
        distance += 1;
    }
}

// Capacity changes

// A freshly allocated table contains neither tombstones nor duplicate keys.
cx_noinline
fn _map_rehash_insert(
    MapStorage const& s, MapInfo const& info, u64 seed, readptr key, readptr val
) noexce -> usize {
    MapHash h = info.key_hasher(key, seed);
    usize pos = h & s.mask;
    for (usize distance = 0; ; distance += 1) {
        MapHash current = s.hs[pos];
        if (!current) {
            _map_place(s, info, pos, h, key, val);
            return pos;
        }
        if (distance > _map_probe_distance(current, pos, s.mask)) {
            mem_copy_no_over(s.sk, key, info.ks->size_of_type);
            mem_copy_no_over(s.sv, val, info.vs->size_of_type);
            return _map_displace(s, info, pos, h);
        }
        pos = (pos + 1) & s.mask;
    }
}

fn _map_free(RawMap const& m, ssize size, SourceLoc loc) noexce -> AllocError
{
    auto err = mem_free_size(m.alc, _map_data(m), size, loc);
    if (err == AllocError_ModeNotImplemented) {
        return none;
    }
    return err;
}

// Optional incoming arguments can alias the old allocation. Consume them before release.
cx_noinline
fn _map_rebuild(
    RawMap&         m,
    MapInfo const&  info,
    usize           log2_cap,
    AllocMode       mode,
    SourceLoc       loc,
    readptr         key       =  null,
    readptr         val       =  null
) noexce -> Res<usize, AllocError> {
    // At 2^60 slots even the hashes alone would exceed MAX_SSIZE.
    if (log2_cap >= 60) {
        return {0, AllocError_Exhausted};
    }
    usize capacity = usize(1) << log2_cap;
    auto layout = _map_layout(capacity, info);
    if (layout.size < 0) {
        return {0, AllocError_Exhausted};
    }
    Allocator alc = m.alc.call ? m.alc : current_allocator();
    auto [bytes, err] = _mem_alloc_bytes(alc, mode, layout.size, layout.align, loc)
      or_return {0, err};
    auto ptr = bytes.buf;
    cx_assert(is_aligned(ptr, layout.align));
    RawMap next{uptr(ptr) | log2_cap, m.len, alc};
    // One implicit-lifetime creation operation covers all regions: flat arrays when
    // packed, arrays of MapCell otherwise, plus the hashes and scratch space.
    auto s = _map_storage(_storage_as<u8>(ptr, layout.size), capacity, layout);
    if (mode == AllocMode_AllocNonZeroed) {
        mem_zero(s.hs, ssize(capacity) * size_of(MapHash));
    }

    u64 seed = _map_seed(next);
    ssize old_size = 0;
    if (m.data) {
        usize old_cap = usize(1) << (m.data & MAP_CAP_MASK);
        auto old_layout = _map_layout(old_cap, info);
        old_size = old_layout.size;
        auto src = _map_storage(_map_data(m), old_cap, old_layout);
        ssize remaining = m.len;
        for (usize i = 0; remaining; i += 1) {
            cx_assert(i < old_cap);
            if (!_map_hash_is_valid(src.hs[i])) {
                continue;
            }
            auto k = _map_cell_index(src.ks, *info.ks, i);
            auto v = _map_cell_index(src.vs, *info.vs, i);
            _map_rehash_insert(s, info, seed, k, v);
            remaining -= 1;
        }
    }
    usize pos = 0;
    if (key) {
        pos = _map_rehash_insert(s, info, seed, key, val);
        next.len += 1;
    }

    err = _map_free(m, old_size, loc) or_else {
        auto cleanup_err = mem_free_size(alc, ptr, layout.size, loc);
        cx_assert_hard(!cleanup_err, "allocator could not release the replacement map");
        return {0, err};
    }
    m = next;
    return {pos, none};
}

template<SomeMap M>
fn _map_reserve(M& m, ssize capacity, AllocMode mode, SourceLoc loc) noexce -> AllocError
{
    cx_assert(_rep_ok(m));
    if (capacity < 0) {
        return AllocError_InvalidArgument;
    }
    if (capacity <= cap(m)) {
        return none;
    }
    usize log2_cap = max2(MAP_MIN_LOG2_CAPACITY, _map_ceil_log2(usize(capacity)));
    return get<1>(_map_rebuild(m.raw, _map_info<M>, log2_cap, mode, loc));
}

/**
    Reserves at least `capacity` slots, rounded up to a power of two.
    @ret
    - `AllocError_InvalidArgument` for a negative capacity. Failure preserves the map.
    @inf
    - At 75% occupancy the next new key grows the table.
**/
template<SomeMap M>
fn reserve(
    M& m, ssize capacity, SourceLoc loc = source_location()
) noexce -> AllocError with (!is_const<M>) {
    return _map_reserve(m, capacity, AllocMode_Alloc, loc);
}

/** Reserves slots without zeroing the payload. Hashes are always initialized. **/
template<SomeMap M>
fn reserve_non_zeroed(
    M& m, ssize capacity, SourceLoc loc = source_location()
) noexce -> AllocError with (!is_const<M>) {
    return _map_reserve(m, capacity, AllocMode_AllocNonZeroed, loc);
}

/**
    Shrinks to the smallest usable capacity when below the half-size table's threshold.
    @ret
    - Whether the capacity changed, and an allocation error on failure.
**/
template<SomeMap M>
fn shrink(
    M& m, SourceLoc loc = source_location()
) noexce -> Res<b32, AllocError> with (!is_const<M>) {
    cx_assert(_rep_ok(m));
    if ((m.raw.data & MAP_CAP_MASK) <= MAP_MIN_LOG2_CAPACITY ||
        len(m) >= _map_resize_threshold(cap(m) / 2))
    {
        return {false, none};
    }
    usize log2_cap = max2(MAP_MIN_LOG2_CAPACITY, _map_ceil_log2(usize(len(m))));
    if (len(m) > _map_resize_threshold(ssize(1) << log2_cap)) {
        log2_cap += 1;
    }
    auto err = get<1>(_map_rebuild(m.raw, _map_info<M>, log2_cap, AllocMode_AllocNonZeroed, loc))
      or_return {false, err};
    return {true, none};
}

// Typed insertion

// Value-initialize one element at a time for native arrays. StorageType does not
// require assignment (e.g. an aggregate can contain a const member).
template<StorageType V>
fn _map_init_value(V* dst) noexce -> void
{
    if constexpr (is_array<V>) {
        for (auto& elem : *dst) {
            _map_init_value(&elem);
        }
    } else if constexpr (__is_trivially_assignable(V&, V)) {
        *dst = V{};
    } else {
        // The address comparison in mem_copy_no_over forces Clang to materialize
        // the temporary on the stack. A direct memcpy can fold into initialization.
        V const& value = V{};
        ::memcpy(dst, &value, size_of(V));
    }
}

template<bool initialize, SomeMap M>
fn _map_put(
    M& m, CKeyIn<M>& key, CValIn<M>* val, SourceLoc loc
) noexce -> Res<CKeyIn<M>*, ValIn<M>*, b32, AllocError> {
    cx_assert(_rep_ok(m));
    using K = KeyIn<M>;
    using V = ValIn<M>;
    if (!m.raw.data) {
        auto err = reserve_non_zeroed(m, 1, loc) or_return {null, null, false, err};
    }
    auto s = _map_storage(m);
    auto h = _map_hash(key, _map_seed(m.raw));
    auto [pos, found] = _map_probe<true>(s, h, key);
    auto stored_key = _map_cell_index(cast(MapCell<K>*, s.ks), pos);
    auto stored_val = _map_cell_index(cast(MapCell<V>*, s.vs), pos);
    if (found) {
        if constexpr (!initialize) {
            if (val != stored_val) {
                mem_copy_no_over(stored_val, val, 1);
            }
        }
        return {stored_key, stored_val, false, none};
    }

    b32 grow = len(m) >= _map_resize_threshold(ssize(s.mask + 1));
    if (!grow && !s.hs[pos]) {
        mem_copy_no_over(stored_key, &key, 1);
        if constexpr (initialize) {
            _map_init_value(stored_val);
        } else {
            mem_copy_no_over(stored_val, val, 1);
        }
        s.hs[pos] = h;
        m.raw.len += 1;
        return {stored_key, stored_val, true, none};
    }

    // Both displacement and growth can use scratch slot zero. Rebuild uses the
    // new block's scratch for rehashing and consumes the inputs before release.
    if constexpr (initialize) {
        _map_init_value(cast(V*, s.sv));
        val = cast(V*, s.sv);
    }
    if (grow) {
        usize log2_cap = (m.raw.data & MAP_CAP_MASK) + 1;
        auto [index, err] = _map_rebuild(
            m.raw, _map_info<M>, log2_cap, AllocMode_AllocNonZeroed, loc, &key, val
        ) or_return {null, null, false, err};
        s = _map_storage(m);
        pos = index;
    } else {
        // Either input can refer to the entry about to be displaced.
        mem_copy_no_over(cast(K*, s.sk), &key, 1);
        if constexpr (!initialize) {
            mem_copy_no_over(cast(V*, s.sv), val, 1);
        }
        pos = _map_displace(s, _map_info<M>, pos, h);
        m.raw.len += 1;
    }
    return {_map_cell_index(cast(MapCell<K> const*, s.ks), pos),
            _map_cell_index(cast(MapCell<V>*, s.vs), pos), true, none};
}

/**
    Inserts a pair or replaces only the value of an equivalent key.
    @ret
    - A pointer to the stored value, or `null` and an error with the map unchanged.
**/
template<SomeMap M>
fn insert(
    M&          m,
    CKeyIn<M>&  key,
    CValIn<M>&  val,
    SourceLoc   loc  =  source_location()
) noexce -> Res<ValIn<M>*, AllocError> with (!is_const<M>) {
    auto [stored_key, stored_val, inserted, err] = _map_put<false>(m, key, &val, loc);
    return {stored_val, err};
}

/**
    Inserts or replaces a value, reporting the original key on replacement.
    @ret
    - The previous key, the stored value pointer and `true` on replacement.
    - A value-initialized key, the stored value pointer and `false` on insertion.
    - A null value pointer on failure. Use `insert` for the allocation error.
**/
template<SomeMap M>
fn upsert(
    M&          m,
    CKeyIn<M>&  key,
    CValIn<M>&  val,
    SourceLoc   loc  =  source_location()
) noexce -> Res<KeyIn<M>, ValIn<M>*, b32> with (!is_const<M>) {
    auto [stored_key, stored_val, inserted, err] = _map_put<false>(m, key, &val, loc) or_return {};
    if (inserted) {
        return {{}, stored_val, false};
    }
    return {*stored_key, stored_val, true};
}

/**
    Looks up an entry, inserting `Val{}` only on a miss.
    @ret
    - The stored key and value pointers, whether insertion took place, and `none`.
    - Null pointers, `false` and an error on failure, leaving the map unchanged.
**/
template<SomeMap M>
fn entry(
    M& m, CKeyIn<M>& key, SourceLoc loc = source_location()
) noexce -> Res<CKeyIn<M>*, ValIn<M>*, b32, AllocError> with (!is_const<M>) {
    return _map_put<true>(m, key, null, loc);
}

// Iteration

/** Scans live slots in storage order, yielding pointers to the immutable key and the value. **/
template<typename K, typename ValCell>
struct MapIterator
{
    MapCell<K> const*  ks;
    ValCell*           vs;
    MapHash const*     hs;
    usize              pos;
    usize              capacity;
};

template<typename K, typename ValCell>
fn operator*(MapIterator<K, ValCell> const& it) noexce -> auto
{
    return tuple{_map_cell_index(it.ks, it.pos), _map_cell_index(it.vs, it.pos)};
}

template<typename K, typename ValCell>
fn operator++(MapIterator<K, ValCell>& it) noexce -> MapIterator<K, ValCell>&
{
    do {
        it.pos += 1;
    } while (it.pos < it.capacity && !_map_hash_is_valid(it.hs[it.pos]));
    return it;
}

template<typename K, typename ValCell>
fn operator!=(MapIterator<K, ValCell> const& it, EmptyType) noexce -> b32
{
    return it.pos < it.capacity;
}

template<typename K, typename ValCell, SomeMap M>
fn _map_begin(M const& m) noexce -> MapIterator<K, ValCell>
{
    if (!len(m)) {
        return {};
    }
    auto s = _map_storage(m);
    usize pos = 0;
    while (!_map_hash_is_valid(s.hs[pos])) {
        pos += 1;
    }
    return {cast(MapCell<K> const*, s.ks), cast(ValCell*, s.vs), s.hs, pos, s.mask + 1};
}

template<SomeMap M>
fn begin(M& m) noexce -> auto with (!is_const<M>)
{
    return _map_begin<KeyIn<M>, MapCell<ValIn<M>>>(m);
}

template<SomeMap M>
fn begin(M const& m) noexce -> auto
{
    return _map_begin<KeyIn<M>, MapCell<ValIn<M>> const>(m);
}

template<SomeMap M>
cons fn end(M const&) noexce -> EmptyType
{
    return {};
}

}       // namespace cx
#endif  // CX_BASE_MAP_HH
