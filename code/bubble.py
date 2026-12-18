def bubble_sort(a):
    n = len(a)
    for i in range(n - 1):  # @1
        swapped = False  # @2
        for j in range(n - 1 - i):  # @3
            if a[j] > a[j + 1]:  # @4
                a[j], a[j + 1] = a[j + 1], a[j]  # @5
                swapped = True  # @5
        # a[n-1-i] is in place  # @6
        if not swapped:  # @7
            break  # @7
