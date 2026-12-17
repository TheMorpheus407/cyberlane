// The sort behind `Array::sort`: the algorithm of V8's `Array.prototype.sort` (TimSort after CPython's listsort),
// step for step, so that the comparator is called with the same pairs in the same order as in Node. For a
// consistent comparator any stable sort gives the same result; for an inconsistent one (`a < b ? -1 : 1`, which never
// answers "equal") the result depends on the algorithm, and the TypeScript game has such comparators. The test
// feeds a pseudo-random comparator and compares the result with Node's.
#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace cl::base::detail {

template <class T, class Compare>
class TimSort {
 public:
  TimSort(std::vector<T>& items, Compare& compare) : a_(items), compare_(compare) {}

  void run() {
    const std::size_t length = a_.size();
    if (length < 2) return;
    std::size_t low = 0;
    std::size_t remaining = length;
    const std::size_t minRunLength = computeMinRunLength(remaining);
    while (remaining != 0) {
      std::size_t currentRunLength = countAndMakeRun(low, low + remaining);
      if (currentRunLength < minRunLength) {
        const std::size_t forcedRunLength = std::min(minRunLength, remaining);
        binaryInsertionSort(low, low + currentRunLength, low + forcedRunLength);
        currentRunLength = forcedRunLength;
      }
      runs_.push_back({low, currentRunLength});
      mergeCollapse();
      low += currentRunLength;
      remaining -= currentRunLength;
    }
    mergeForceCollapse();
  }

 private:
  struct Run {
    std::size_t base;
    std::size_t length;
  };
  static constexpr std::size_t kMinGallopWins = 7;

  double order(const T& x, const T& y) { return static_cast<double>(compare_(x, y)); }

  static std::size_t computeMinRunLength(std::size_t n) {
    std::size_t r = 0;
    while (n >= 64) {
      r |= n & 1U;
      n >>= 1U;
    }
    return n + r;
  }

  std::size_t countAndMakeRun(std::size_t lowArg, std::size_t high) {
    const std::size_t low = lowArg + 1;
    if (low == high) return 1;
    std::size_t runLength = 2;
    const bool isDescending = order(a_[low], a_[low - 1]) < 0;
    std::size_t previous = low;
    for (std::size_t idx = low + 1; idx < high; ++idx) {
      const double o = order(a_[idx], a_[previous]);
      if (isDescending) {
        if (o >= 0) break;
      } else {
        if (o < 0) break;
      }
      previous = idx;
      ++runLength;
    }
    if (isDescending) std::reverse(a_.begin() + diff(lowArg), a_.begin() + diff(lowArg + runLength));
    return runLength;
  }

  void binaryInsertionSort(std::size_t low, std::size_t startArg, std::size_t high) {
    std::size_t start = low == startArg ? startArg + 1 : startArg;
    for (; start < high; ++start) {
      std::size_t left = low;
      std::size_t right = start;
      T pivot = a_[right];
      while (left < right) {
        const std::size_t mid = left + ((right - left) >> 1U);
        if (order(pivot, a_[mid]) < 0) {
          right = mid;
        } else {
          left = mid + 1;
        }
      }
      for (std::size_t p = start; p > left; --p) a_[p] = a_[p - 1];
      a_[left] = pivot;
    }
  }

  bool runInvariantEstablished(std::size_t n) const {
    if (n < 2) return true;
    return runs_[n - 2].length > runs_[n - 1].length + runs_[n].length;
  }

  void mergeCollapse() {
    while (runs_.size() > 1) {
      std::size_t n = runs_.size() - 2;
      if (!runInvariantEstablished(n + 1) || !runInvariantEstablished(n)) {
        if (n > 0 && runs_[n - 1].length < runs_[n + 1].length) --n;
        mergeAt(n);
      } else if (runs_[n].length <= runs_[n + 1].length) {
        mergeAt(n);
      } else {
        break;
      }
    }
  }

  void mergeForceCollapse() {
    while (runs_.size() > 1) {
      std::size_t n = runs_.size() - 2;
      if (n > 0 && runs_[n - 1].length < runs_[n + 1].length) --n;
      mergeAt(n);
    }
  }

  void mergeAt(std::size_t i) {
    std::size_t baseA = runs_[i].base;
    std::size_t lengthA = runs_[i].length;
    const std::size_t baseB = runs_[i + 1].base;
    std::size_t lengthB = runs_[i + 1].length;
    runs_[i].length = lengthA + lengthB;
    runs_.erase(runs_.begin() + diff(i + 1));

    // Where does B start in A? Elements of A before that are already in place.
    const T keyRight = a_[baseB];
    const std::size_t k = gallopRight(a_, keyRight, baseA, lengthA, 0);
    baseA += k;
    lengthA -= k;
    if (lengthA == 0) return;
    // Where does A end in B? Elements of B after that are already in place.
    const T keyLeft = a_[baseA + lengthA - 1];
    lengthB = gallopLeft(a_, keyLeft, baseB, lengthB, lengthB - 1);
    if (lengthB == 0) return;
    if (lengthA <= lengthB) {
      mergeLow(baseA, lengthA, baseB, lengthB);
    } else {
      mergeHigh(baseA, lengthA, baseB, lengthB);
    }
  }

  /** Position in the sorted range before which `key` belongs, left of equal elements. */
  std::size_t gallopLeft(const std::vector<T>& array, const T& key, std::size_t base, std::size_t length, std::size_t hint) {
    std::size_t lastOfs = 0;
    std::size_t offset = 1;
    if (order(array[base + hint], key) < 0) {
      const std::size_t maxOfs = length - hint;
      while (offset < maxOfs) {
        if (order(array[base + hint + offset], key) >= 0) break;
        lastOfs = offset;
        offset = (offset << 1U) + 1;
      }
      if (offset > maxOfs) offset = maxOfs;
      lastOfs += hint;
      offset += hint;
      ++lastOfs;
    } else {
      const std::size_t maxOfs = hint + 1;
      while (offset < maxOfs) {
        if (order(array[base + hint - offset], key) < 0) break;
        lastOfs = offset;
        offset = (offset << 1U) + 1;
      }
      if (offset > maxOfs) offset = maxOfs;
      // The search range becomes hint - offset + 1 .. hint - lastOfs (the +1 is the `++lastOfs` of the original,
      // done here so that the positions stay unsigned).
      const std::size_t tmp = lastOfs;
      lastOfs = hint + 1 - offset;
      offset = hint - tmp;
    }
    while (lastOfs < offset) {
      const std::size_t m = lastOfs + ((offset - lastOfs) >> 1U);
      if (order(array[base + m], key) < 0) {
        lastOfs = m + 1;
      } else {
        offset = m;
      }
    }
    return offset;
  }

  /** Position in the sorted range before which `key` belongs, right of equal elements. */
  std::size_t gallopRight(const std::vector<T>& array, const T& key, std::size_t base, std::size_t length, std::size_t hint) {
    std::size_t lastOfs = 0;
    std::size_t offset = 1;
    if (order(key, array[base + hint]) < 0) {
      const std::size_t maxOfs = hint + 1;
      while (offset < maxOfs) {
        if (order(key, array[base + hint - offset]) >= 0) break;
        lastOfs = offset;
        offset = (offset << 1U) + 1;
      }
      if (offset > maxOfs) offset = maxOfs;
      const std::size_t tmp = lastOfs;
      lastOfs = hint + 1 - offset;
      offset = hint - tmp;
    } else {
      const std::size_t maxOfs = length - hint;
      while (offset < maxOfs) {
        if (order(key, array[base + hint + offset]) < 0) break;
        lastOfs = offset;
        offset = (offset << 1U) + 1;
      }
      if (offset > maxOfs) offset = maxOfs;
      lastOfs += hint;
      offset += hint;
      ++lastOfs;
    }
    while (lastOfs < offset) {
      const std::size_t m = lastOfs + ((offset - lastOfs) >> 1U);
      if (order(key, array[base + m]) < 0) {
        offset = m;
      } else {
        lastOfs = m + 1;
      }
    }
    return offset;
  }

  /** Merges the adjacent runs A and B, A being the shorter: A is copied out and the result built from the left. */
  void mergeLow(std::size_t baseA, std::size_t lengthA, std::size_t baseB, std::size_t lengthB) {
    std::vector<T> temp(a_.begin() + diff(baseA), a_.begin() + diff(baseA + lengthA));
    std::size_t dest = baseA;
    std::size_t cursorTemp = 0;
    std::size_t cursorB = baseB;

    const auto succeed = [&] {
      for (std::size_t i = 0; i < lengthA; ++i) a_[dest + i] = temp[cursorTemp + i];
    };
    const auto copyB = [&] {
      // The last element of A belongs at the end of the merge.
      for (std::size_t i = 0; i < lengthB; ++i) a_[dest + i] = a_[cursorB + i];
      a_[dest + lengthB] = temp[cursorTemp];
    };

    a_[dest++] = a_[cursorB++];
    if (--lengthB == 0) return succeed();
    if (lengthA == 1) return copyB();

    std::size_t minGallop = minGallop_;
    while (true) {
      std::size_t nofWinsA = 0;
      std::size_t nofWinsB = 0;
      // Straight merge until one run seems to win consistently.
      while (true) {
        if (order(a_[cursorB], temp[cursorTemp]) < 0) {
          a_[dest++] = a_[cursorB++];
          ++nofWinsB;
          --lengthB;
          nofWinsA = 0;
          if (lengthB == 0) return succeed();
          if (nofWinsB >= minGallop) break;
        } else {
          a_[dest++] = temp[cursorTemp++];
          ++nofWinsA;
          --lengthA;
          nofWinsB = 0;
          if (lengthA == 1) return copyB();
          if (nofWinsA >= minGallop) break;
        }
      }
      // One run is winning so consistently that galloping may pay, until neither run does any more.
      ++minGallop;
      bool firstIteration = true;
      while (nofWinsA >= kMinGallopWins || nofWinsB >= kMinGallopWins || firstIteration) {
        firstIteration = false;
        minGallop = std::max<std::size_t>(1, minGallop - 1);
        minGallop_ = minGallop;

        nofWinsA = gallopRight(temp, a_[cursorB], cursorTemp, lengthA, 0);
        if (nofWinsA > 0) {
          for (std::size_t i = 0; i < nofWinsA; ++i) a_[dest + i] = temp[cursorTemp + i];
          dest += nofWinsA;
          cursorTemp += nofWinsA;
          lengthA -= nofWinsA;
          if (lengthA == 1) return copyB();
          // lengthA == 0 is impossible for a consistent comparator, but can happen with an inconsistent one.
          if (lengthA == 0) return succeed();
        }
        a_[dest++] = a_[cursorB++];
        if (--lengthB == 0) return succeed();

        nofWinsB = gallopLeft(a_, temp[cursorTemp], cursorB, lengthB, 0);
        if (nofWinsB > 0) {
          for (std::size_t i = 0; i < nofWinsB; ++i) a_[dest + i] = a_[cursorB + i];
          dest += nofWinsB;
          cursorB += nofWinsB;
          lengthB -= nofWinsB;
          if (lengthB == 0) return succeed();
        }
        a_[dest++] = temp[cursorTemp++];
        if (--lengthA == 1) return copyB();
      }
      ++minGallop;  // Penalise leaving galloping mode.
      minGallop_ = minGallop;
    }
  }

  /** Merges the adjacent runs A and B, B being the shorter: B is copied out and the result built from the right. */
  void mergeHigh(std::size_t baseA, std::size_t lengthA, std::size_t baseB, std::size_t lengthB) {
    std::vector<T> temp(a_.begin() + diff(baseB), a_.begin() + diff(baseB + lengthB));
    // Positions here run downwards and may step one below zero, so they are signed.
    auto dest = diff(baseB + lengthB - 1);
    auto cursorTemp = diff(lengthB - 1);
    auto cursorA = diff(baseA + lengthA - 1);
    const auto at = [&](std::ptrdiff_t i) -> T& {
      return a_[static_cast<std::size_t>(i)];
    };
    const auto tempAt = [&](std::ptrdiff_t i) -> T& {
      return temp[static_cast<std::size_t>(i)];
    };

    const auto succeed = [&] {
      // What is left of B goes to the front of the free range.
      for (std::size_t i = 0; i < lengthB; ++i) at(dest - diff(lengthB - 1) + diff(i)) = temp[i];
    };
    const auto copyA = [&] {
      // The first element of B belongs at the front of the merge.
      dest -= diff(lengthA);
      cursorA -= diff(lengthA);
      for (std::size_t i = lengthA; i > 0; --i) at(dest + diff(i)) = at(cursorA + diff(i));
      at(dest) = tempAt(cursorTemp);
    };

    at(dest--) = at(cursorA--);
    if (--lengthA == 0) return succeed();
    if (lengthB == 1) return copyA();

    std::size_t minGallop = minGallop_;
    while (true) {
      std::size_t nofWinsA = 0;
      std::size_t nofWinsB = 0;
      while (true) {
        if (order(tempAt(cursorTemp), at(cursorA)) < 0) {
          at(dest--) = at(cursorA--);
          ++nofWinsA;
          --lengthA;
          nofWinsB = 0;
          if (lengthA == 0) return succeed();
          if (nofWinsA >= minGallop) break;
        } else {
          at(dest--) = tempAt(cursorTemp--);
          ++nofWinsB;
          --lengthB;
          nofWinsA = 0;
          if (lengthB == 1) return copyA();
          if (nofWinsB >= minGallop) break;
        }
      }
      ++minGallop;
      bool firstIteration = true;
      while (nofWinsA >= kMinGallopWins || nofWinsB >= kMinGallopWins || firstIteration) {
        firstIteration = false;
        minGallop = std::max<std::size_t>(1, minGallop - 1);
        minGallop_ = minGallop;

        std::size_t k = gallopRight(a_, tempAt(cursorTemp), baseA, lengthA, lengthA - 1);
        nofWinsA = lengthA - k;
        if (nofWinsA > 0) {
          dest -= diff(nofWinsA);
          cursorA -= diff(nofWinsA);
          for (std::size_t i = nofWinsA; i > 0; --i) at(dest + diff(i)) = at(cursorA + diff(i));
          lengthA -= nofWinsA;
          if (lengthA == 0) return succeed();
        }
        at(dest--) = tempAt(cursorTemp--);
        if (--lengthB == 1) return copyA();

        k = gallopLeft(temp, at(cursorA), 0, lengthB, lengthB - 1);
        nofWinsB = lengthB - k;
        if (nofWinsB > 0) {
          dest -= diff(nofWinsB);
          cursorTemp -= diff(nofWinsB);
          for (std::size_t i = 1; i <= nofWinsB; ++i) at(dest + diff(i)) = tempAt(cursorTemp + diff(i));
          lengthB -= nofWinsB;
          if (lengthB == 1) return copyA();
          // lengthB == 0 is impossible for a consistent comparator, but can happen with an inconsistent one.
          if (lengthB == 0) return succeed();
        }
        at(dest--) = at(cursorA--);
        if (--lengthA == 0) return succeed();
      }
      ++minGallop;
      minGallop_ = minGallop;
    }
  }

  static std::ptrdiff_t diff(std::size_t value) { return static_cast<std::ptrdiff_t>(value); }

  std::vector<T>& a_;
  Compare& compare_;
  std::vector<Run> runs_;
  std::size_t minGallop_ = kMinGallopWins;
};

/** Sorts `items` in place; `compare(x, y)` answers negative, zero or positive as a JavaScript comparator does. */
template <class T, class Compare>
void timSort(std::vector<T>& items, Compare&& compare) {
  TimSort<T, Compare>(items, compare).run();
}

}  // namespace cl::base::detail
