def cycle_sort(a):
    n = len(a)
    for start in range(n - 1):  # @1
        item = a[start]  # @2
        pos = start + sum(1 for i in range(start + 1, n) if a[i] < item)  # @3
        if pos == start:  # @4
            continue  # @4
        while a[pos] == item:  # @5
            pos += 1  # @5
        a[pos], item = item, a[pos]  # @6
        while pos != start:  # @7
            pos = start + sum(1 for i in range(start + 1, n) if a[i] < item)  # @8
            while a[pos] == item:  # @9
                pos += 1  # @9
            a[pos], item = item, a[pos]  # @9
