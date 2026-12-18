class Node:
    def __init__(self, key, parent=None):
        self.key, self.parent, self.left, self.right = key, parent, None, None


class SearchTree:
    """A binary search tree: smaller keys to the left, larger to the right"""

    def __init__(self):
        self.root = None

    def insert(self, key):  # @1
        p, x = None, self.root  # @2
        while x is not None:  # @3
            if key == x.key:  # @4
                return  # already there  # @4
            p, x = x, (x.left if key < x.key else x.right)  # @5
        z = Node(key, p)  # @6
        if p is None:  # @7
            self.root = z  # @7
        elif key < p.key:  # @8
            p.left = z  # @8
        else:  # @9
            p.right = z  # @9

    def find(self, key):  # @10
        x = self.root  # @11
        while x is not None and key != x.key:  # @12
            x = x.left if key < x.key else x.right  # @13
        return x  # None: not there  # @14

    def delete(self, key):  # @15
        z = self.find(key)  # @16
        if z is None:  # @16
            return  # @16
        if z.left is None:  # @17
            self.transplant(z, z.right)  # @17
        elif z.right is None:  # @18
            self.transplant(z, z.left)  # @18
        else:  # @19
            y = z.right  # @20
            while y.left is not None:  # @20
                y = y.left  # @20
            if y.parent is not z:  # @21
                self.transplant(y, y.right)  # @22
                y.right = z.right  # @22
                y.right.parent = y  # @22
            self.transplant(z, y)  # @23
            y.left = z.left  # @23
            y.left.parent = y  # @23
        # nothing points at z now: Python frees it  # @24

    def transplant(self, u, v):  # put v where u is  # @25
        if u.parent is None:  # @26
            self.root = v  # @26
        elif u is u.parent.left:  # @27
            u.parent.left = v  # @27
        else:  # @28
            u.parent.right = v  # @28
        if v is not None:  # @29
            v.parent = u.parent  # @29
