def binary_insertion_sort(a):
    for i in range(1, len(a)):  # @1
        key = a[i]  # @2
        lo, hi = 0, i  # @3
        while lo < hi:  # @3
            mid = (lo + hi) // 2  # @4
            if a[mid] > key:  # @4
                hi = mid  # @4
            else:
                lo = mid + 1  # @4
        # lo is the first value larger than key  # @5
        a[lo + 1:i + 1] = a[lo:i]  # @6
        a[lo] = key  # @7
