def bead_sort(a):
    """a: whole numbers >= 0"""
    rods = [0] * max(a, default=0)  # beads on each rod
    for v in a:  # @1
        for rod in range(v):  # @1
            rods[rod] += 1  # @1
    n = len(a)
    for row in range(n):  # @2
        beads = 0  # @2
        for rod in range(len(rods)):  # @2
            if rods[rod] > 0:  # @2
                rods[rod] -= 1  # @2
                beads += 1  # @2
        a[n - 1 - row] = beads  # @3
