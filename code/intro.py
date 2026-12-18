import heapq


def intro_sort(a):
    depth = 2 * len(a).bit_length()  # @3
    intro(a, 0, len(a) - 1, depth)
    for i in range(1, len(a)):  # @10
        key, j = a[i], i - 1  # @10
        while j >= 0 and a[j] > key:  # @10
            a[j + 1] = a[j]  # @10
            j -= 1  # @10
        a[j + 1] = key  # @10


def intro(a, lo, hi, depth):  # @1
    if hi - lo + 1 <= 16:  # @2
        return  # @2
    if depth == 0:  # @4
        heap = a[lo:hi + 1]  # @5
        heapq.heapify(heap)  # @5,6
        a[lo:hi + 1] = [heapq.heappop(heap) for _ in range(hi - lo + 1)]  # @5,6
        return  # @5
    m = sorted((lo, (lo + hi) // 2, hi), key=lambda i: a[i])[1]  # @7
    a[m], a[hi] = a[hi], a[m]  # @7
    pivot, p = a[hi], lo  # @8
    for j in range(lo, hi):  # @8
        if a[j] < pivot:  # @8
            a[p], a[j] = a[j], a[p]  # @8
            p += 1  # @8
    a[p], a[hi] = a[hi], a[p]  # @8
    intro(a, lo, p - 1, depth - 1)  # @9
    intro(a, p + 1, hi, depth - 1)  # @9
