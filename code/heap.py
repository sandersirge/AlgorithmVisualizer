def heap_sort(a):
    n = len(a)
    for i in range(n // 2 - 1, -1, -1):  # @1
        sift_down(a, i, n)  # @1
    for end in range(n - 1, 0, -1):  # @2
        a[0], a[end] = a[end], a[0]  # @3
        # a[end] is in place  # @4
        sift_down(a, 0, end)  # @5


def sift_down(a, i, size):  # @6
    while 2 * i + 1 < size:
        child = 2 * i + 1  # @7
        if child + 1 < size and a[child + 1] > a[child]:  # @7
            child += 1  # @7
        if a[child] <= a[i]:  # @8
            return  # @8
        a[i], a[child] = a[child], a[i]  # @8
        i = child  # @8
