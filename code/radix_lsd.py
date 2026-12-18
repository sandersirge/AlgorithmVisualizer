# also: radix_lsd_2 radix_lsd_16 radix_lsd_256
def radix_sort(a, base=10):
    """a: whole numbers >= 0; base 10, 2, 16 or 256"""
    exp = 1  # @1
    while a and max(a) // exp > 0:  # @1
        counts = [0] * base  # @2
        for v in a:  # @3
            counts[v // exp % base] += 1  # @3
        for d in range(1, base):  # @4
            counts[d] += counts[d - 1]  # @4
        aux = [0] * len(a)
        for i in range(len(a) - 1, -1, -1):  # @5
            d = a[i] // exp % base  # @5
            counts[d] -= 1  # @5
            aux[counts[d]] = a[i]  # @5
        a[:] = aux  # @6
        exp *= base  # @1
