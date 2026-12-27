/** @file libcx/base/iterator.hh **/

#ifndef CX_BASE_ITERATOR_HH
#define CX_BASE_ITERATOR_HH

#include "libcx/base/trait.hh"

namespace cx {

/** Points one position past the element visited in reverse order. **/
template<typename It>
struct RevIterator
{
    It cur;
};

template<typename It>
cons fn operator*(RevIterator<It> it) noexce -> declt(auto)
{
    return *(it.cur - 1);
}

template<typename It>
cons fn operator++(RevIterator<It>& it) noexce -> RevIterator<It>&
{
    it.cur -= 1;
    return it;
}

template<typename It>
cons fn operator!=(RevIterator<It> a, RevIterator<It> b) noexce -> b32
{
    return a.cur != b.cur;
}

/** A borrowed range with reversed traversal. **/
template<typename It>
struct ReverseRange
{
    It first;
    It last;
};

template<typename It>
cons fn begin(ReverseRange<It> range) noexce -> RevIterator<It>
{
    return {range.last};
}

template<typename It>
cons fn end(ReverseRange<It> range) noexce -> RevIterator<It>
{
    return {range.first};
}

}  // namespace cx
#endif  // CX_BASE_ITERATOR_HH
