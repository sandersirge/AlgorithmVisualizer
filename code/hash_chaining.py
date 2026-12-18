class ChainNode:
    def __init__(self, key, next_node=None):
        self.key, self.next = key, next_node


class ChainedHashTable:
    """Separate chaining: bucket b holds a linked list of the keys with key % m == b, newest first"""

    def __init__(self, m=5):  # @20
        self.buckets = [None] * m  # @21
        self.n = 0

    def insert(self, key):  # @1
        b = key % len(self.buckets)  # @2
        x = self.buckets[b]  # @3
        while x is not None:  # @3
            if x.key == key:  # @4
                return  # already there  # @4
            x = x.next  # @3
        self.buckets[b] = ChainNode(key, self.buckets[b])  # @5
        self.n += 1  # @6
        if self.n > len(self.buckets):  # the load factor is above 1  # @6
            self.rehash(2 * len(self.buckets) + 1)  # @6

    def find(self, key):  # @7
        x = self.buckets[key % len(self.buckets)]  # @8
        while x is not None:  # @9
            if x.key == key:  # @10
                return x  # @10
            x = x.next  # @9
        return None  # @11

    def delete(self, key):  # @12
        b = key % len(self.buckets)  # @13
        prev, x = None, self.buckets[b]  # @13
        while x is not None:  # @14
            if x.key == key:  # @15
                if prev is None:  # @16
                    self.buckets[b] = x.next  # @16
                else:  # @16
                    prev.next = x.next  # @16
                self.n -= 1  # @17
                return True  # @17
            prev, x = x, x.next  # @18
        return False  # @19

    def rehash(self, m):  # @20
        old, self.buckets = self.buckets, [None] * m  # @21
        for x in old:  # bucket by bucket, front to back  # @22
            while x is not None:  # @22
                after = x.next  # @22
                b = x.key % m  # @22
                x.next, self.buckets[b] = self.buckets[b], x  # first in its new bucket  # @22
                x = after  # @22
