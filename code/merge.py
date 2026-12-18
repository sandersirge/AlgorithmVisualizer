def merge_sort(a, lo=0, hi=None):  # @1
    if hi is None:
        hi = len(a) - 1
    if hi - lo < 1:  # @2
        return  # @2
    mid = (lo + hi) // 2  # @3
    merge_sort(a, lo, mid)  # @4
    merge_sort(a, mid + 1, hi)  # @4
    left, right = a[lo:mid + 1], a[mid + 1:hi + 1]  # @5
    i = j = 0  # @6
    for k in range(lo, hi + 1):  # @7
        if i == len(left):  # @8
            a[k] = right[j]  # @8
            j += 1  # @8
        elif j == len(right):  # @9
            a[k] = left[i]  # @9
            i += 1  # @9
        elif right[j] < left[i]:  # @10
            a[k] = right[j]  # @10
            j += 1  # @10
        else:  # @11
            a[k] = left[i]  # @11
            i += 1  # @11
