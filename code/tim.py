def tim_sort(a):
    n, min_run, rest = len(a), len(a), 0  # @1
    while min_run >= 16:  # minrun = 8..16  # @1
        rest |= min_run & 1  # @1
        min_run >>= 1  # @1
    min_run += rest  # @1
    runs, lo = [], 0  # the stack of runs: (start, length)
    while lo < n:
        hi = lo + 1  # @2
        if hi < n and a[hi] < a[lo]:  # descending: reverse it  # @2
            while hi < n and a[hi] < a[hi - 1]:  # @2
                hi += 1  # @2
            a[lo:hi] = reversed(a[lo:hi])  # @2
        else:
            while hi < n and a[hi] >= a[hi - 1]:  # @2
                hi += 1  # @2
        end = min(n, lo + min_run)  # @3
        for i in range(hi, end):  # insertion sort a[i] into the run  # @3
            j = i  # @3
            while j > lo and a[j] < a[j - 1]:  # @3
                a[j], a[j - 1] = a[j - 1], a[j]  # @3
                j -= 1  # @3
        runs.append((lo, max(hi, end) - lo))  # @4
        lo = max(hi, end)
        while len(runs) > 1:  # @4
            x = len(runs) - 2  # merge the top two ...  # @4
            if len(runs) > 2 and runs[-3][1] <= runs[-2][1] + runs[-1][1]:  # @4
                x = len(runs) - 3 if runs[-3][1] < runs[-1][1] else x  # @4
            elif runs[-2][1] > runs[-1][1]:  # ... unless the rules hold  # @4
                break  # @4
            merge_runs(a, runs, x)  # @5
    while len(runs) > 1:  # @6
        merge_runs(a, runs, len(runs) - 2)  # @6


def merge_runs(a, runs, x):  # @5
    (lo, n1), (_, n2) = runs[x], runs[x + 1]  # @5
    aux, i, j = a[lo:lo + n1], 0, lo + n1  # @5
    for k in range(lo, lo + n1 + n2):  # @5
        if i < n1 and (j == lo + n1 + n2 or a[j] >= aux[i]):  # @5
            a[k], i = aux[i], i + 1  # @5
        else:
            a[k], j = a[j], j + 1  # @5
    runs[x:x + 2] = [(lo, n1 + n2)]  # @5
