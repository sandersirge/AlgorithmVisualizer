def cocktail_sort(a):
    lo, hi = 0, len(a) - 1  # @1
    while lo < hi:  # @2
        swapped = False
        for j in range(lo, hi):  # @3
            if a[j] > a[j + 1]:  # @4
                a[j], a[j + 1] = a[j + 1], a[j]  # @4
                swapped = True  # @4
        hi -= 1  # @5
        for j in range(hi - 1, lo - 1, -1):  # @6
            if a[j] > a[j + 1]:  # @7
                a[j], a[j + 1] = a[j + 1], a[j]  # @7
                swapped = True  # @7
        lo += 1  # @8
        if not swapped:  # @9
            break  # @9
