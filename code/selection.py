def selection_sort(a):
    n = len(a)
    for i in range(n - 1):  # @1
        m = i  # @2
        for j in range(i + 1, n):  # @3
            if a[j] < a[m]:  # @4
                m = j  # @4
        a[i], a[m] = a[m], a[i]  # @5
        # a[i] is in place  # @6
