// Suffix array by induced sorting (SA-IS), linear time. The smaller problem it
// makes of itself, and that problem's answer, live at the two ends of the same
// array, so sorting takes about four bytes a symbol.
#pragma once
#include <algorithm>
#include <vector>

namespace pith {

namespace sais {

// Where each symbol's bucket begins in the sorted array, or where it ends.
template <class T>
void buckets(const T* s, int n, int* b, int k, bool ends) {
    std::fill(b, b + k, 0);
    for (int i = 0; i < n; i++) b[s[i]]++;
    for (int i = 0, sum = 0; i < k; i++) {
        const int here = b[i];
        sum += here;
        b[i] = ends ? sum : sum - here;
    }
}

// The entries a little way ahead point all over the string. Ask for them early.
const int kAhead = 32;
template <class T>
inline void ahead(const T* s, const int* sa, int i) {
#if defined(__GNUC__)
    const int v = sa[i];
    if (v > 0) __builtin_prefetch(s + v - 1);
#else
    (void)s, (void)sa, (void)i;
#endif
}

// From the suffixes already placed, place the one before each: first those
// larger than what follows them, left to right, then the rest, right to left.
// Which kind the one before is can be read off the two symbols there, which are
// next to each other in memory. Only a tie needs the list of types, and only on
// the way back.
template <class T>
void induce(const T* s, int* sa, int n, int* b, int k, const std::vector<bool>& small) {
    buckets(s, n, b, k, false);
    sa[b[s[n - 1]]++] = n - 1;
    for (int i = 0; i < n; i++) {
        if (i + kAhead < n) ahead(s, sa, i + kAhead);
        const int v = sa[i];
        if (v >= 1 && s[v - 1] >= s[v]) sa[b[s[v - 1]]++] = v - 1;
    }
    buckets(s, n, b, k, true);
    for (int i = n - 1; i >= 0; i--) {
        if (i >= kAhead) ahead(s, sa, i - kAhead);
        const int v = sa[i];
        if (v >= 1 && (s[v - 1] < s[v] || (s[v - 1] == s[v] && small[v]))) sa[--b[s[v - 1]]] = v - 1;
    }
}

// s is n symbols, each under k, and sa gets its n suffixes in order. spare is
// room ints that nothing else is using.
template <class T>
void sort(const T* s, int* sa, int n, int k, int* spare, int room) {
    std::vector<int> own;
    int* b = spare;
    if (room < k) own.resize(size_t(k)), b = own.data();
    std::vector<bool> small(size_t(n), false);  // true: smaller than the suffix after it
    for (int i = n - 2; i >= 0; i--) small[i] = s[i] == s[i + 1] ? small[i + 1] : s[i] < s[i + 1];
    // The leftmost of each run of small suffixes. Sorting these sorts the rest.
    auto left = [&](int i) { return i > 0 && small[i] && !small[i - 1]; };

    std::fill(sa, sa + n, -1);
    buckets(s, n, b, k, true);
    for (int i = n - 1; i > 0; i--)
        if (left(i)) sa[--b[s[i]]] = i;
    induce(s, sa, n, b, k, small);

    // Now they are in order of the stretch up to the next one. Gather them.
    int m = 0;
    for (int i = 0; i < n; i++)
        if (left(sa[i])) sa[m++] = sa[i];

    // Name each stretch, equal ones alike. No two of these places are
    // neighbours, so the name of the one at p can wait at m + p / 2.
    std::fill(sa + m, sa + n, -1);
    int names = 0;
    for (int i = 0, last = -1; i < m; i++) {
        const int p = sa[i];
        bool same = last >= 0;
        for (int d = 0; same; d++) {
            // Running into the end of the string makes a stretch like no other.
            if (p + d == n || last + d == n || s[p + d] != s[last + d]) same = false;
            else if (d && (left(p + d) || left(last + d))) {
                same = left(p + d) && left(last + d);
                break;
            }
        }
        if (!same) names++;
        sa[m + p / 2] = names - 1;
        last = p;
    }

    // The names in the order of the text are a shorter string: sort that.
    int* s1 = sa + n - m;
    for (int i = n - 1, j = n - 1; i >= m; i--)
        if (sa[i] >= 0) sa[j--] = sa[i];
    if (names < m) sort(s1, sa, m, names, sa + m, n - 2 * m);
    else
        for (int i = 0; i < m; i++) sa[s1[i]] = i;

    // Its order is the order of the places. Put them there and do the rest.
    for (int i = 1, j = 0; i < n; i++)
        if (left(i)) s1[j++] = i;
    for (int i = 0; i < m; i++) sa[i] = s1[sa[i]];
    std::fill(sa + m, sa + n, -1);
    buckets(s, n, b, k, true);
    for (int i = m - 1; i >= 0; i--) {
        const int p = sa[i];
        sa[i] = -1;
        sa[--b[s[p]]] = p;
    }
    induce(s, sa, n, b, k, small);
}

}  // namespace sais

// T is the type of one symbol, from 0 to upper.
template <class T>
std::vector<int> sa_is(const T* s, int n, int upper) {
    std::vector<int> sa(static_cast<size_t>(n));
    if (n) sais::sort(s, sa.data(), n, upper + 1, static_cast<int*>(nullptr), 0);
    return sa;
}

}  // namespace pith
