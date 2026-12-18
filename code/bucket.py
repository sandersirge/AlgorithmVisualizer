import math


def bucket_sort(a):
    """a: whole numbers >= 0"""
    k = max(1, math.isqrt(len(a)))  # @1
    top = max(a, default=0) + 1  # bucket(v) = v * k // top  # @1
    ends = [0] * k
    for v in a:  # @2
        ends[v * k // top] += 1  # @2
    for b in range(1, k):  # @3
        ends[b] += ends[b - 1]  # @3
    aux = [0] * len(a)
    for v in reversed(a):  # @4
        ends[v * k // top] -= 1  # @4
        aux[ends[v * k // top]] = v  # @4
    a[:] = aux  # @5
    for b in range(k):  # bucket b is now a[ends[b]:ends[b + 1]]  # @6
        lo = ends[b]  # @6
        for i in range(lo + 1, ends[b + 1] if b + 1 < k else len(a)):  # @6
            key, j = a[i], i - 1  # @6
            while j >= lo and a[j] > key:  # @6
                a[j + 1] = a[j]  # @6
                j -= 1  # @6
            a[j + 1] = key  # @6
