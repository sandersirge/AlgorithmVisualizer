import bisect


def inplace_merge_sort(a):
    n = len(a)
    for lo in range(0, n, 8):  # @1
        for i in range(lo + 1, min(lo + 8, n)):  # @1
            j = i  # @1
            while j > lo and a[j] < a[j - 1]:  # @1
                a[j], a[j - 1] = a[j - 1], a[j]  # @1
                j -= 1  # @1
    width = 8  # @2
    while width < n:  # @2
        for lo in range(0, n - width, 2 * width):  # @2
            sym_merge(a, lo, lo + width, min(lo + 2 * width, n))  # @2
        width *= 2  # @2


def sym_merge(a, lo, mid, hi):  # @3
    """Merges a[lo:mid] and a[mid:hi] in place"""
    if mid - lo == 1:  # @4
        i = bisect.bisect_left(a, a[lo], mid, hi)  # @4
        a[lo:i] = a[lo + 1:i] + [a[lo]]  # @4
        return  # @4
    if hi - mid == 1:  # @4
        i = bisect.bisect_right(a, a[mid], lo, mid)  # @4
        a[i:mid + 1] = [a[mid]] + a[i:mid]  # @4
        return  # @4
    middle = (lo + hi) // 2  # @5
    n = middle + mid  # @5
    start, r = (n - hi, middle) if mid > middle else (lo, mid)  # @5
    while start < r:  # @5
        c = (start + r) // 2  # @5
        if a[n - 1 - c] >= a[c]:  # @5
            start = c + 1  # @5
        else:
            r = c  # @5
    end = n - start  # @5
    if start < mid < end:  # @6
        a[start:mid] = reversed(a[start:mid])  # @6
        a[mid:end] = reversed(a[mid:end])  # @6
        a[start:end] = reversed(a[start:end])  # @6
    if lo < start < middle:  # @7
        sym_merge(a, lo, start, middle)  # @7
    if middle < end < hi:  # @7
        sym_merge(a, middle, end, hi)  # @7
