class Node:
    def __init__(self, key, parent=None):
        self.key, self.parent, self.left, self.right = key, parent, None, None
        self.height = 1  # a leaf


def height(x):
    return x.height if x else 0


def balance(x):
    return height(x.left) - height(x.right)


class AVLTree:
    """A search tree whose subtrees' heights differ by at most one at every node"""

    def __init__(self):
        self.root = None

    def insert(self, key):  # @1
        p, x = None, self.root  # @2
        while x is not None:  # @2
            if key == x.key:  # @2
                return  # already there  # @2
            p, x = x, (x.left if key < x.key else x.right)  # @2
        z = Node(key, p)  # @3
        if p is None:  # @3
            self.root = z  # @3
        elif key < p.key:  # @3
            p.left = z  # @3
        else:  # @3
            p.right = z  # @3
        self.rebalance_up(p)  # @4

    def delete(self, key):  # @5
        z = self.find(key)  # @6
        if z is None:  # @6
            return  # @6
        if z.left is None or z.right is None:  # @7
            start = z.parent  # @7
            self.transplant(z, z.left or z.right)  # @7
        else:  # the successor y takes z's place  # @7
            y = z.right  # @7
            while y.left is not None:  # @7
                y = y.left  # @7
            start = y if y.parent is z else y.parent  # @7
            if y.parent is not z:  # @7
                self.transplant(y, y.right)  # @7
                y.right = z.right  # @7
                y.right.parent = y  # @7
            self.transplant(z, y)  # @7
            y.left = z.left  # @7
            y.left.parent = y  # @7
        self.rebalance_up(start)  # @8

    def rebalance_up(self, x):  # @9
        while x is not None:  # @10
            x.height = 1 + max(height(x.left), height(x.right))  # @11
            b = balance(x)  # @12
            if b > 1:  # @13
                if balance(x.left) < 0:  # left-right  # @14
                    self.rotate_left(x.left)  # @14
                x = self.rotate_right(x)  # left-left  # @15
            elif b < -1:  # @16
                if balance(x.right) > 0:  # right-left  # @17
                    self.rotate_right(x.right)  # @17
                x = self.rotate_left(x)  # right-right  # @18
            x = x.parent  # @19

    def rotate_left(self, x):  # @20
        y = x.right  # @21
        x.right = y.left  # @21
        if y.left is not None:  # @22
            y.left.parent = x  # @22
        self.transplant(x, y)  # y takes x's place  # @23
        y.left, x.parent = x, y  # @24
        for node in (x, y):  # @25
            node.height = 1 + max(height(node.left), height(node.right))  # @25
        return y

    def rotate_right(self, x):  # the mirror image  # @26
        y = x.left  # @21
        x.left = y.right  # @21
        if y.right is not None:  # @22
            y.right.parent = x  # @22
        self.transplant(x, y)  # @23
        y.right, x.parent = x, y  # @24
        for node in (x, y):  # @25
            node.height = 1 + max(height(node.left), height(node.right))  # @25
        return y

    def transplant(self, u, v):  # put v where u is  # @7
        if u.parent is None:  # @7
            self.root = v  # @7
        elif u is u.parent.left:  # @7
            u.parent.left = v  # @7
        else:  # @7
            u.parent.right = v  # @7
        if v is not None:  # @7
            v.parent = u.parent  # @7

    def find(self, key):  # @27
        x = self.root  # @28
        while x is not None and key != x.key:  # @28
            x = x.left if key < x.key else x.right  # @28
        return x  # @28
