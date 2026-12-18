class MinHeap:
    """A binary min-heap in a list: the children of a[i] are a[2i + 1] and a[2i + 2]"""

    def __init__(self):
        self.a = []

    def insert(self, key):  # @1
        a = self.a
        a.append(key)  # @2
        i = len(a) - 1  # @3
        while i > 0 and a[i] < a[(i - 1) // 2]:  # @4
            p = (i - 1) // 2  # @5
            a[i], a[p] = a[p], a[i]  # @5
            i = p  # @5

    def extract_min(self):  # @6
        a = self.a
        if not a:  # @7
            return None  # the heap is empty  # @7
        smallest = a[0]  # @7
        last = a.pop()  # @8
        if a:  # @8
            a[0] = last  # @8
            self.sift_down(0)  # @9
        return smallest  # @9

    def sift_down(self, i):  # @10
        a, n = self.a, len(self.a)
        while 2 * i + 1 < n:  # @11
            c = 2 * i + 1  # @12
            if c + 1 < n and a[c + 1] < a[c]:  # @12
                c += 1  # @12
            if a[c] >= a[i]:  # @13
                return  # @13
            a[i], a[c] = a[c], a[i]  # @14
            i = c  # @14

    def build(self, keys):  # @15
        self.a.extend(keys)  # @16
        for i in range(len(self.a) // 2 - 1, -1, -1):  # @17
            self.sift_down(i)  # @18
