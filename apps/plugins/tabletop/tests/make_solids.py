#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Writes dice_solid_data.c: the corners and faces of the dice.

    python3 make_solids.py > ../dice_solid_data.c

Opposite faces add up to one more than the number of faces, as on real dice.
A tetrahedron has no opposite faces."""
import itertools
import math

UNIT = 1000                     # the distance of the farthest corner
GOLDEN = (1 + math.sqrt(5)) / 2


def add(a, b): return tuple(p + q for p, q in zip(a, b))
def sub(a, b): return tuple(p - q for p, q in zip(a, b))
def scale(a, k): return tuple(p * k for p in a)
def dot(a, b): return sum(p * q for p, q in zip(a, b))
def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0])
def unit(a): return scale(a, 1 / math.sqrt(dot(a, a)))
def mean(points): return scale(tuple(map(sum, zip(*points))), 1 / len(points))


def hull_faces(corners):
    """The faces of a convex solid about 0: corners in one plane with all the
    others behind it, in order anticlockwise from outside."""
    faces = {}
    for a, b, c in itertools.combinations(range(len(corners)), 3):
        normal = cross(sub(corners[b], corners[a]), sub(corners[c], corners[a]))
        if dot(normal, normal) < 1e-9:
            continue
        normal = unit(normal)
        distance = dot(normal, corners[a])
        if distance < 0:
            normal, distance = scale(normal, -1), -distance
        if any(dot(normal, p) > distance + 1e-6 for p in corners):
            continue
        members = frozenset(i for i, p in enumerate(corners)
                            if dot(normal, p) > distance - 1e-6)
        faces[members] = normal
    return [(in_order(members, normal, corners), normal)
            for members, normal in faces.items()]


def in_order(members, normal, corners):
    middle = mean([corners[i] for i in members])
    across = unit(sub(corners[min(members)], middle))
    along = cross(normal, across)
    def turn(i):
        spoke = sub(corners[i], middle)
        return math.atan2(dot(spoke, along), dot(spoke, across)) % math.tau
    return sorted(members, key=lambda i: round(turn(i), 6))


def number_faces(faces):
    """1 and its opposite, 2 and its opposite..., each pair as far as can be
    from the one before"""
    left, numbered = list(faces), {}
    count, low, last = len(faces), 1, None
    while left:
        face = min(left, key=lambda f: abs(dot(f[1], last)) if last else 0)
        left.remove(face)
        numbered[low] = face
        last = face[1]
        opposite = [f for f in left if dot(f[1], face[1]) < -0.999]
        if opposite:
            left.remove(opposite[0])
            numbered[count + 1 - low] = opposite[0]
        low += 1
    return [numbered[n] for n in sorted(numbered)]


def cube():
    return list(itertools.product((-1, 1), repeat=3))

def tetrahedron():
    return [(1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1)]

def octahedron():
    return [scale(axis, s) for axis in ((1, 0, 0), (0, 1, 0), (0, 0, 1))
            for s in (1, -1)]

def trapezohedron():
    pole = 1.02
    zigzag = pole * (1 - math.cos(math.pi / 5)) / (1 + math.cos(math.pi / 5))
    ring = [(math.cos(k * math.pi / 5), math.sin(k * math.pi / 5),
             zigzag if k % 2 else -zigzag) for k in range(10)]
    return [(0, 0, pole), (0, 0, -pole)] + ring

def icosahedron():
    return [p for a in (-1, 1) for b in (-GOLDEN, GOLDEN)
            for p in ((0, a, b), (a, b, 0), (b, 0, a))]

def dodecahedron():
    return cube() + [p for a in (-1 / GOLDEN, 1 / GOLDEN)
                     for b in (-GOLDEN, GOLDEN)
                     for p in ((0, a, b), (a, b, 0), (b, 0, a))]


def number_place(name, order, normal, corners):
    """Where the number is and which way is up"""
    points = [corners[i] for i in order]
    middle = mean(points)
    top = points[0]
    if name == "cube":
        top = mean(points[:2])
    if name == "trapezohedron":         # between the two wide corners
        top = next(p for p in points if abs(p[2]) > 0.9)
        sides = [points[(points.index(top) + k) % 4] for k in (1, 3)]
        middle = add(scale(mean(sides), 0.8), scale(top, 0.2))
    return middle, unit(sub(top, middle))


def as_c(point): return "{ %d, %d, %d }" % tuple(round(p * UNIT) for p in point)


def write_solid(name, corners, number_height):
    size = max(math.sqrt(dot(p, p)) for p in corners)
    corners = [scale(p, 1 / size) for p in corners]
    faces = number_faces(hull_faces(corners))

    print(f"\nstatic const struct point {name}_corners[] = {{")
    for corner in corners:
        print(f"    {as_c(corner)},")
    print(f"}};\nstatic const struct solid_face {name}_faces[] = {{")
    for order, normal in faces:
        middle, up = number_place(name, order, normal, corners)
        indexes = ", ".join(map(str, order))
        print(f"    {{ {len(order)}, {{ {indexes} }}, {as_c(normal)},\n"
              f"      {as_c(up)}, {as_c(middle)} }},")
    print("};")
    return (f"    [SOLID_{name.upper()}] = {{ {name}_corners, {name}_faces, "
            f"{len(corners)}, {len(faces)},\n        {number_height} }},")


print("""/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Made by tests/make_solids.py: change that. */
#include "dice_solid.h"

/* Faces: how many corners, which, anticlockwise from outside; then the
 * normal, the way up of the number and its middle. */""")
entries = [
    write_solid("tetrahedron", tetrahedron(), 760),
    write_solid("cube", cube(), 760),
    write_solid("octahedron", octahedron(), 620),
    write_solid("trapezohedron", trapezohedron(), 560),
    write_solid("dodecahedron", dodecahedron(), 560),
    write_solid("icosahedron", icosahedron(), 420),
]
print("\nconst struct solid solids[SOLID_COUNT] = {")
print("\n".join(entries))
print("};")
