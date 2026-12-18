import random


def bogo_sort(a):
    while any(a[i] > a[i + 1] for i in range(len(a) - 1)):  # @1
        random.shuffle(a)  # @2
