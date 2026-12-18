def comb_sort(a):
    gap, swapped = len(a), True  # @1
    while gap > 1 or swapped:  # @2
        gap = max(1, int(gap / 1.3))  # @3
        swapped = False  # @4
        for i in range(len(a) - gap):  # @5
            if a[i] > a[i + gap]:  # @6
                a[i], a[i + gap] = a[i + gap], a[i]  # @6
                swapped = True  # @6
