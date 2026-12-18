def gnome_sort(a):
    i = 0  # @1
    while i < len(a):  # @2
        if i == 0 or a[i - 1] <= a[i]:  # @3
            i += 1  # @3
        else:
            a[i], a[i - 1] = a[i - 1], a[i]  # @4
            i -= 1  # @4
