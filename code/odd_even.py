def odd_even_sort(a):
    done = False  # @1
    while not done:  # @2
        done = True  # @3
        for i in range(1, len(a) - 1, 2):  # @4
            if a[i] > a[i + 1]:  # @4
                a[i], a[i + 1] = a[i + 1], a[i]  # @4
                done = False  # @4
        for i in range(0, len(a) - 1, 2):  # @5
            if a[i] > a[i + 1]:  # @5
                a[i], a[i + 1] = a[i + 1], a[i]  # @5
                done = False  # @5
