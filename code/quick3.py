def quick3_sort(a, lo=0, hi=None):  # @1
    if hi is None:
        hi = len(a) - 1
    if lo >= hi:  # @2
        return  # @2
    pivot, lt, gt, i = a[lo], lo, hi, lo + 1  # @3
    while i <= gt:  # @4
        if a[i] < pivot:  # @5
            a[lt], a[i] = a[i], a[lt]  # @5
            lt, i = lt + 1, i + 1  # @5
        elif a[i] > pivot:  # @6
            a[i], a[gt] = a[gt], a[i]  # @6
            gt -= 1  # @6
        else:  # @7
            i += 1  # @7
    # a[lt..gt] == pivot: in place  # @8
    quick3_sort(a, lo, lt - 1)  # @9
    quick3_sort(a, gt + 1, hi)  # @9
