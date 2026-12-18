def shell_sort(a):
    n = len(a)
    for gap in (701, 301, 132, 57, 23, 10, 4, 1):  # @1
        if gap >= n:  # @1
            continue  # @1
        for i in range(gap, n):  # @2
            temp, j = a[i], i  # @3
            while j >= gap and a[j - gap] > temp:  # @4
                a[j] = a[j - gap]  # @5
                j -= gap  # @5
            a[j] = temp  # @6
