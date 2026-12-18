def insertion_sort(a):
    for i in range(1, len(a)):  # @1
        key = a[i]  # @2
        j = i - 1  # @3
        while j >= 0 and a[j] > key:  # @4
            a[j + 1] = a[j]  # @5
            j -= 1  # @6
        a[j + 1] = key  # @7
