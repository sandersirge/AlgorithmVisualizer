def sleep_sort(a):
    """Simulates one sleeping thread per value, a clock tick at a time"""
    aux, sleeping = [], list(range(len(a)))  # @1
    tick = 0  # @2
    while sleeping:  # @2
        for i in list(sleeping):  # @3
            if a[i] == tick:  # @3
                aux.append(a[i])  # @4
                sleeping.remove(i)  # @4
        tick += 1  # @2
    a[:] = aux  # @5
