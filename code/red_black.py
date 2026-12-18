class Node:
    def __init__(self, key, parent=None):
        self.key, self.parent, self.left, self.right = key, parent, None, None
        self.red = True  # a new node is red


def is_red(x):
    return x is not None and x.red  # empty spots are black


class RedBlackTree:
    """A search tree with red and black nodes: the root is black, a red node has no red child, and
    every path down to an empty spot passes the same number of black nodes"""

    def __init__(self):
        self.root = None

    def insert(self, key):  # @1
        p, x = None, self.root  # @2
        while x is not None:  # @2
            if key == x.key:  # @2
                return  # already there  # @2
            p, x = x, (x.left if key < x.key else x.right)  # @2
        z = Node(key, p)  # @2
        if p is None:  # @2
            self.root = z  # @2
        elif key < p.key:  # @2
            p.left = z  # @2
        else:  # @2
            p.right = z  # @2
        while is_red(z.parent):  # @3
            p = z.parent  # @4
            g = p.parent  # p is red, so it is not the root  # @4
            left = p is g.left  # @4
            u = g.right if left else g.left  # the uncle  # @4
            if is_red(u):  # case 1  # @5
                p.red = u.red = False  # @6
                g.red = True  # @6
                z = g  # @7
            else:  # @8
                if z is (p.right if left else p.left):  # case 2: an inner grandchild  # @9
                    self.rotate(p, left)  # @10
                    z, p = p, z  # @10
                p.red, g.red = False, True  # case 3  # @11
                self.rotate(g, not left)  # @12
        self.root.red = False  # @13

    def delete(self, key):  # @14
        z = self.find(key)  # @15
        if z is None:  # @15
            return  # @15
        y, y_red = z, z.red  # @16
        if z.left is None or z.right is None:  # @16
            x, x_parent = z.left or z.right, z.parent  # @17
            self.transplant(z, x)  # @18
        else:  # the successor y takes z's place  # @16
            y = z.right  # @16
            while y.left is not None:  # @16
                y = y.left  # @16
            y_red, x = y.red, y.right  # @17
            x_parent = y if y.parent is z else y.parent  # @17
            if y.parent is not z:  # @18
                self.transplant(y, y.right)  # @18
                y.right = z.right  # @18
                y.right.parent = y  # @18
            self.transplant(z, y)  # @18
            y.left = z.left  # @18
            y.left.parent = y  # @18
            y.red = z.red  # @18
        if not y_red:  # @19
            self.fix_delete(x, x_parent)  # @19

    def fix_delete(self, x, parent):  # x (maybe None, below parent) misses a black  # @20
        while x is not self.root and not is_red(x):  # @21
            left = x is parent.left  # @22
            w = parent.right if left else parent.left  # the sibling  # @22
            if is_red(w):  # case 1  # @23
                w.red, parent.red = False, True  # @24
                self.rotate(parent, left)  # @24
                w = parent.right if left else parent.left  # @24
            near, far = (w.left, w.right) if left else (w.right, w.left)  # @25
            if not is_red(near) and not is_red(far):  # case 2  # @25
                w.red = True  # @26
                x, parent = parent, parent.parent  # @26
            else:  # @27
                if not is_red(far):  # case 3  # @28
                    near.red, w.red = False, True  # @29
                    self.rotate(w, not left)  # @29
                    w = parent.right if left else parent.left  # @29
                    far = w.right if left else w.left  # @29
                w.red, parent.red, far.red = parent.red, False, False  # case 4  # @30
                self.rotate(parent, left)  # @31
                x = self.root  # @31
        if x is not None:  # @32
            x.red = False  # @32

    def rotate(self, x, left):  # a left rotation at x, or (left = False) its mirror image  # @33,37
        y = x.right if left else x.left  # @34
        inner = y.left if left else y.right  # @34
        if left:  # @34
            x.right = inner  # @34
        else:  # @34
            x.left = inner  # @34
        if inner is not None:  # @34
            inner.parent = x  # @34
        self.transplant(x, y)  # y takes x's place  # @35
        if left:  # @36
            y.left = x  # @36
        else:  # @36
            y.right = x  # @36
        x.parent = y  # @36

    def transplant(self, u, v):  # put v where u is  # @18
        if u.parent is None:  # @18
            self.root = v  # @18
        elif u is u.parent.left:  # @18
            u.parent.left = v  # @18
        else:  # @18
            u.parent.right = v  # @18
        if v is not None:  # @18
            v.parent = u.parent  # @18

    def find(self, key):  # @38
        x = self.root  # @39
        while x is not None and key != x.key:  # @39
            x = x.left if key < x.key else x.right  # @39
        return x  # @39
