def counting_sort(a):
    """a: whole numbers >= 0"""
    counts = [0] * (max(a, default=0) + 1)
    for v in a:  # @1
        counts[v] += 1  # @1
    for v in range(1, len(counts)):  # @2
        counts[v] += counts[v - 1]  # @2
    aux = [0] * len(a)
    for i in range(len(a) - 1, -1, -1):  # @3
        counts[a[i]] -= 1  # @3
        aux[counts[a[i]]] = a[i]  # @3
    a[:] = aux  # @4
