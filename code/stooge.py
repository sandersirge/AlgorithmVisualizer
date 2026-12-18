def stooge_sort(a, lo=0, hi=None):  # @1
    if hi is None:
        hi = len(a) - 1
    if lo >= hi:
        return
    if a[lo] > a[hi]:  # @2
        a[lo], a[hi] = a[hi], a[lo]  # @2
    if hi - lo + 1 > 2:  # @3
        t = (hi - lo + 1) // 3  # @4
        stooge_sort(a, lo, hi - t)  # @5
        stooge_sort(a, lo + t, hi)  # @6
        stooge_sort(a, lo, hi - t)  # @7
