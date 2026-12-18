def quick_sort(a, lo=0, hi=None):  # @1
    if hi is None:
        hi = len(a) - 1
    if lo >= hi:  # @2
        return  # @2
    pivot = a[hi]  # @3
    i = lo  # @4
    for j in range(lo, hi):  # @5
        if a[j] < pivot:  # @6
            a[i], a[j] = a[j], a[i]  # @7
            i += 1  # @7
    a[i], a[hi] = a[hi], a[i]  # @8
    quick_sort(a, lo, i - 1)  # @9
    quick_sort(a, i + 1, hi)  # @9
