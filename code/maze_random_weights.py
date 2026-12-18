import math
import random


def random_weights(width, height):
    """The weight (1..9) of every cell of a grid of height rows of width cells: hills"""
    weight = [[1] * width for _ in range(height)]  # @1
    for _ in range(6 + width * height // 60):  # @2
        cr, cc = random.randrange(height), random.randrange(width)  # @3
        radius, peak = random.randint(2, 5), random.randint(3, 9)  # @3
        for r in range(max(0, cr - radius), min(height, cr + radius + 1)):  # @4
            for c in range(max(0, cc - radius), min(width, cc + radius + 1)):  # @4
                d = math.dist((r, c), (cr, cc))  # @4
                if d <= radius:  # @4
                    w = 1 + round((peak - 1) * (1 - d / (radius + 1)))  # lighter at the edge  # @5
                    weight[r][c] = max(weight[r][c], w)  # @5
    return weight
