def dual_pivot_sort(a, lo=0, hi=None):  # @1
    if hi is None:
        hi = len(a) - 1
    if lo >= hi:  # @2
        return  # @2
    if a[lo] > a[hi]:  # @3
        a[lo], a[hi] = a[hi], a[lo]  # @3
    p, q = a[lo], a[hi]  # @3
    lt, gt, k = lo + 1, hi - 1, lo + 1  # @4
    while k <= gt:  # @4
        if a[k] < p:  # @5
            a[k], a[lt] = a[lt], a[k]  # @5
            lt += 1  # @5
        elif a[k] > q:  # @6
            while a[gt] > q and k < gt:  # @7
                gt -= 1  # @7
            a[k], a[gt] = a[gt], a[k]  # @7
            gt -= 1  # @7
            if a[k] < p:  # @7
                a[k], a[lt] = a[lt], a[k]  # @7
                lt += 1  # @7
        k += 1  # @8
    lt, gt = lt - 1, gt + 1  # @9
    a[lo], a[lt] = a[lt], a[lo]  # @9
    a[hi], a[gt] = a[gt], a[hi]  # @9
    dual_pivot_sort(a, lo, lt - 1)  # @10
    dual_pivot_sort(a, lt + 1, gt - 1)  # @10
    dual_pivot_sort(a, gt + 1, hi)  # @10,11
