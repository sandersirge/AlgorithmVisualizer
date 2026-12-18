def bitonic_sort(a, lo=0, n=None, up=True):  # @1
    if n is None:
        n = len(a)
    if n <= 1:  # @2
        return  # @2
    m = n // 2  # @3
    bitonic_sort(a, lo, m, not up)  # @4
    bitonic_sort(a, lo + m, n - m, up)  # @4
    bitonic_merge(a, lo, n, up)  # @5


def bitonic_merge(a, lo, n, up):  # @6
    if n <= 1:  # @7
        return  # @7
    m = 1 << ((n - 1).bit_length() - 1)  # @8
    for i in range(lo, lo + n - m):  # @9
        if (a[i] > a[i + m]) == up:  # @9
            a[i], a[i + m] = a[i + m], a[i]  # @9
    bitonic_merge(a, lo, m, up)  # @9
    bitonic_merge(a, lo + m, n - m, up)  # @9
