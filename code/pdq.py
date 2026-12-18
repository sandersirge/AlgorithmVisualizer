import heapq


def pdq_sort(a):
    pdq(a, 0, len(a) - 1, len(a).bit_length(), True)


def pdq(a, lo, hi, bad, leftmost):  # @1
    if hi - lo + 1 < 16:  # @2
        insertion_sort(a, lo, hi)  # @2
        return  # @2
    s, mid = (hi - lo + 1) // 8, (lo + hi) // 2  # @3
    m = median(a, lo, mid, hi)  # @3
    if hi - lo + 1 > 128:  # @3
        m = median(a, median(a, lo, lo + s, lo + 2 * s), m, median(a, hi - 2 * s, hi - s, hi))  # @3
    a[lo], a[m] = a[m], a[lo]  # @3
    pivot = a[lo]
    if not leftmost and a[lo - 1] == pivot:  # @4
        i = lo  # @5
        for j in range(lo, hi + 1):  # @5
            if a[j] == pivot:  # @5
                a[i], a[j] = a[j], a[i]  # @5
                i += 1  # @5
        return pdq(a, i, hi, bad, False)  # @5
    p, already = lo, True  # @6
    for j in range(lo + 1, hi + 1):  # @6
        if a[j] < pivot:  # @6
            p += 1  # @6
            if p != j:  # @6
                a[p], a[j], already = a[j], a[p], False  # @6
    a[lo], a[p] = a[p], a[lo]  # @6
    left, right = p - lo, hi - p
    if min(left, right) < (hi - lo + 1) // 8:  # @7
        bad -= 1  # @8
        if bad == 0:  # @8
            heap = a[lo:hi + 1]  # @8
            heapq.heapify(heap)  # @8
            a[lo:hi + 1] = [heapq.heappop(heap) for _ in range(hi - lo + 1)]  # @8
            return  # @8
        a[lo], a[lo + left // 2] = a[lo + left // 2], a[lo]  # @9
        a[hi], a[hi - right // 2] = a[hi - right // 2], a[hi]  # @9
    elif already:  # @10
        if insertion_sort(a, lo, p - 1, 8) and insertion_sort(a, p + 1, hi, 8):  # @10
            return  # @10
    pdq(a, lo, p - 1, bad, leftmost)  # @11
    pdq(a, p + 1, hi, bad, False)  # @11


def median(a, i, j, k):
    return sorted((i, j, k), key=lambda x: a[x])[1]


def insertion_sort(a, lo, hi, limit=None):
    """Sorts a[lo..hi]; with a limit, gives up (returns False) after that many moves"""
    moves = 0
    for i in range(lo + 1, hi + 1):
        key, j = a[i], i - 1
        while j >= lo and a[j] > key:
            a[j + 1] = a[j]
            j -= 1
        a[j + 1] = key
        moves += i - 1 - j
        if limit is not None and moves > limit:
            return False
    return True
