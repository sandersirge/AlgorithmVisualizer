def msd_radix_sort(a):
    """a: whole numbers >= 0"""
    exp = 1
    while a and max(a) // exp >= 10:
        exp *= 10
    msd(a, 0, len(a) - 1, exp)


def msd(a, lo, hi, exp):  # @1
    if hi <= lo or exp == 0:  # @2
        return  # @2
    starts = [0] * 11  # starts[d + 1] counts digit d  # @3
    for i in range(lo, hi + 1):  # @3
        starts[a[i] // exp % 10 + 1] += 1  # @3
    for d in range(10):  # @4
        starts[d + 1] += starts[d]  # @4
    aux, nxt = [0] * (hi - lo + 1), starts[:]  # @5
    for i in range(lo, hi + 1):  # @5
        d = a[i] // exp % 10  # @5
        aux[nxt[d]] = a[i]  # @5
        nxt[d] += 1  # @5
    a[lo:hi + 1] = aux  # @5
    for d in range(10):  # @6
        msd(a, lo + starts[d], lo + starts[d + 1] - 1, exp // 10)  # @6
