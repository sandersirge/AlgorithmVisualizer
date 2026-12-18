def pancake_sort(a):
    for size in range(len(a), 1, -1):  # @1
        m = max(range(size), key=lambda i: a[i])  # @2
        a[:m + 1] = reversed(a[:m + 1])  # @3
        a[:size] = reversed(a[:size])  # @4
        # a[size-1] is in place  # @5
