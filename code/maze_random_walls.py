import random


def random_walls(width, height, start, goal, density=0.3):
    """A grid of height rows of width cells, '#' = wall; start and goal stay open"""
    grid = [['.'] * width for _ in range(height)]  # @1
    for r in range(height):  # @2
        for c in range(width):  # @2
            if (r, c) not in (start, goal) and random.random() < density:  # @3
                grid[r][c] = '#'  # @3
    return [''.join(row) for row in grid]
