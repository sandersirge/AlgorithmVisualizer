EMPTY = None
DELETED = object()  # a tombstone: probes go on past it


class ProbingHashTable:
    """Open addressing with linear probing: the keys live in the slots themselves"""

    def __init__(self, m=7):  # @19
        self.slots = [EMPTY] * m  # @20

    def insert(self, key):  # @1
        m = len(self.slots)
        i, t = key % m, None  # @2
        while self.slots[i] is not EMPTY:  # never full: the table grows at 70%  # @3
            if self.slots[i] == key:  # @4
                return  # already there  # @4
            if self.slots[i] is DELETED and t is None:  # @5
                t = i  # @5
            i = (i + 1) % m  # @6
        if t is not None:  # @7
            i = t  # reuse the tombstone  # @7
        self.slots[i] = key  # @8
        used = sum(s is not EMPTY for s in self.slots)  # keys and tombstones  # @9
        if used * 10 > 7 * m:  # @9
            self.rehash(2 * m + 1)  # @9

    def find(self, key):  # @10
        m = len(self.slots)
        i = key % m  # @11
        while self.slots[i] is not EMPTY:  # @12
            if self.slots[i] == key:  # @13
                return i  # @13
            i = (i + 1) % m  # past keys and tombstones  # @14
        return None  # @15

    def delete(self, key):  # @16
        i = self.find(key)  # @17
        if i is not None:  # @17
            self.slots[i] = DELETED  # @18

    def rehash(self, m):  # @19
        keys = [s for s in self.slots if s is not EMPTY and s is not DELETED]  # @20
        self.slots = [EMPTY] * m  # @20
        for key in keys:  # @21
            i = key % m  # @21
            while self.slots[i] is not EMPTY:  # @21
                i = (i + 1) % m  # @21
            self.slots[i] = key  # @21
