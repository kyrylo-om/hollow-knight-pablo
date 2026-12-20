#!/usr/bin/env python3
"""Makes the art of Pablo's health in the corner of the screen.

Writes the frames into art/hud/<part>/NN.png. The game puts the parts together; see
game/src/hud.cpp.

    vessel      a round vessel in a frame of ink, with a curling stroke that reaches over the
                masks and two leaves of Pablo's cloak
    soul        the pale soul that fills the vessel; the game draws only its lower part, as
                high as the vessel is full
    mask        one health: Pablo's mask, pale, with his slanted eyes
    mask_empty  a lost health: the dark shell of the mask
    mask_break  the mask flashes, cracks and falls apart in two halves

Everything is drawn twice as large as the menu page it is shown on, so it stays sharp on a
large monitor. The canvas, the ink and the way of drawing are those of generate_title.py.

Needs OpenCV and NumPy:  pip install opencv-python-headless numpy

Usage:
    python3 tools/art/generate_hud.py
    python3 tools/pack_sprites.py
"""

from __future__ import annotations

import math
from collections.abc import Sequence

import cv2
import numpy as np

from generate_title import ART, INK, SUPERSAMPLE, Canvas, Image, Point, fractal_noise, save

FOLDER = ART / "hud"
PALE = (0.90, 0.95, 0.90)
SHADE = (0.66, 0.77, 0.72)
RIM = (0.80, 0.85, 0.80)
LEAF = (0.33, 0.56, 0.27)
LEAF_DARK = (0.20, 0.38, 0.18)

# The mask canvas leaves room for the halves of a broken mask to fall
MASK_SIZE = (160, 120)
MASK_CENTER = (80.0, 52.0)
MASK_WIDTH, MASK_TOP, MASK_BOTTOM = 88.0, 31.0, 25.0

VESSEL_SIZE = (600, 250)
VESSEL_CENTER = (110.0, 130.0)
VESSEL_INNER, VESSEL_OUTER = 60.0, 75.0


def stroke(canvas: Canvas, points: Sequence[Point], start: float, end: float,
           color: Sequence[float] = INK) -> None:
    """A stroke of a brush that thins from `start` to `end` along the points."""
    for i in range(len(points) - 1):
        width = start + (end - start) * i / max(len(points) - 2, 1)
        canvas.paint(canvas.line_mask(points[i : i + 2], width), color)


def spiral(center: Point, radius: float, turns: float, angle: float, steps: int = 40) -> list[Point]:
    """Points of a spiral that winds inwards from `radius` at `angle`."""
    points = []
    for i in range(steps + 1):
        part = i / steps
        a = angle + part * turns * 2 * math.pi
        r = radius * (1 - 0.8 * part)
        points.append((center[0] + r * math.cos(a), center[1] + r * math.sin(a)))
    return points


def curve(points: Sequence[Point], steps: int = 60) -> list[Point]:
    """A smooth Catmull-Rom curve through the points."""
    p = [points[0], *points, points[-1]]
    result = []
    for i in range(1, len(p) - 2):
        for s in range(steps // (len(p) - 3)):
            t = s / (steps // (len(p) - 3))
            result.append(tuple(
                0.5 * (2 * p[i][k] + (-p[i - 1][k] + p[i + 1][k]) * t
                       + (2 * p[i - 1][k] - 5 * p[i][k] + 4 * p[i + 1][k] - p[i + 2][k]) * t * t
                       + (-p[i - 1][k] + 3 * p[i][k] - 3 * p[i + 1][k] + p[i + 2][k]) * t**3)
                for k in range(2)))
    result.append(points[-1])
    return result


def mask_outline(center: Point) -> list[Point]:
    """Pablo's mask: pointed at the sides, a high dome above and a flatter curve below."""
    cx, cy = center
    half = MASK_WIDTH / 2
    top = [(cx + half * x, cy - MASK_TOP * (1 - x * x) ** 0.62) for x in np.linspace(-1, 1, 60)]
    bottom = [(cx + half * x, cy + MASK_BOTTOM * (1 - x * x) ** 0.85) for x in np.linspace(1, -1, 60)]
    return top + bottom


def eyes(canvas: Canvas, center: Point, color: Sequence[float], alpha: float = 1) -> None:
    cx, cy = center
    for side in (-1, 1):
        eye = canvas.ellipse_mask((cx + side * 17, cy + 3), (11.5, 7), -side * 22)
        canvas.paint(eye, color, alpha)


def draw_mask(canvas: Canvas, center: Point) -> Image:
    """Draws a full mask and returns its shape."""
    shape = canvas.polygon_mask(mask_outline(center))
    canvas.outline(shape, 3.4)
    canvas.paint(shape, PALE)
    raised = np.roll(shape, -round(7 * SUPERSAMPLE), axis=0)
    canvas.paint(cv2.subtract(shape, raised), SHADE)
    cx, cy = center
    shine = [(cx - 30 + 26 * t, cy - 14 - 12 * math.sin(t * math.pi / 2)) for t in np.linspace(0, 1, 12)]
    canvas.paint(canvas.line_mask(shine, 3), (1, 1, 1), 0.75)
    eyes(canvas, center, INK)
    return shape


def mask() -> Image:
    canvas = Canvas(*MASK_SIZE)
    draw_mask(canvas, MASK_CENTER)
    canvas.shadow(4, 0.35)
    return canvas.result()


def mask_empty() -> Image:
    canvas = Canvas(*MASK_SIZE)
    shape = canvas.polygon_mask(mask_outline(MASK_CENTER))
    canvas.outline(shape, 3.4, (0.02, 0.03, 0.03))
    canvas.paint(shape, (0.07, 0.10, 0.10), 0.85)
    inner = cv2.erode(shape, np.ones((SUPERSAMPLE * 3, SUPERSAMPLE * 3), np.uint8))
    canvas.paint(cv2.subtract(shape, inner), (0.42, 0.48, 0.46), 0.55)
    eyes(canvas, MASK_CENTER, (0.02, 0.03, 0.03), 0.8)
    return canvas.result()


def crack(center: Point) -> list[Point]:
    """A jagged line through the mask from top to bottom."""
    cx, cy = center
    return [(cx + 2, cy - 40), (cx - 3, cy - 20), (cx + 4, cy - 6), (cx - 2, cy + 8),
            (cx + 3, cy + 20), (cx - 1, cy + 34)]


def moved(pixels: Image, pivot: Point, angle: float, offset: Point) -> Image:
    """Turns a picture around a point by `angle` degrees and moves it by `offset`."""
    s = SUPERSAMPLE
    matrix = cv2.getRotationMatrix2D((pivot[0] * s, pivot[1] * s), angle, 1)
    matrix[:, 2] += (offset[0] * s, offset[1] * s)
    height, width = pixels.shape[:2]
    return cv2.warpAffine(pixels, matrix, (width, height), flags=cv2.INTER_LINEAR)


def mask_break() -> list[Image]:
    whole = Canvas(*MASK_SIZE)
    draw_mask(whole, MASK_CENTER)
    line = crack(MASK_CENTER)

    first = Canvas(*MASK_SIZE)
    first.pixels = whole.pixels.copy()
    first.paint(first.polygon_mask(mask_outline(MASK_CENTER)), (1, 1, 1), 0.7)
    first.paint(first.line_mask(line, 3), INK)
    frames = [first.result()]

    left_side = whole.polygon_mask([(0, 0), *line, (0, MASK_SIZE[1])]).astype(np.float32)[..., None] / 255
    halves = [(whole.pixels * left_side, -1), (whole.pixels * (1 - left_side), 1)]
    cx, cy = MASK_CENTER
    for step, (spread, fall, turn, alpha) in enumerate(
        [(4, 1, 7, 1.0), (9, 5, 16, 0.85), (15, 12, 27, 0.55), (21, 22, 38, 0.25)]
    ):
        canvas = Canvas(*MASK_SIZE)
        for pixels, side in halves:
            pivot = (cx + side * 20, cy + 10)
            canvas.pixels += moved(pixels, pivot, -side * turn, (side * spread, fall)) * alpha
        for k, (dx, dy) in enumerate([(-30, -18), (26, -22), (-8, -30), (36, -6)]):
            part = (step + 1) / 4
            sx, sy = cx + dx * (0.6 + part), cy + dy * part + 30 * part * part
            size = 4.5 - k * 0.6
            shard = [(sx, sy - size), (sx + size * 0.8, sy + size * 0.6), (sx - size * 0.7, sy + size * 0.5)]
            canvas.paint(canvas.polygon_mask(shard), PALE, alpha)
        frames.append(canvas.result())
    return frames


def leaf(canvas: Canvas, base: Point, angle: float, length: float, width: float) -> None:
    direction = (math.cos(math.radians(angle)), math.sin(math.radians(angle)))
    normal = (-direction[1], direction[0])
    points = []
    for t in np.linspace(0, 1, 16):
        w = width * math.sin(math.pi * t) ** 0.8
        points.append((base[0] + direction[0] * length * t + normal[0] * w,
                       base[1] + direction[1] * length * t + normal[1] * w))
    for t in np.linspace(1, 0, 16):
        w = width * 0.55 * math.sin(math.pi * t) ** 0.8
        points.append((base[0] + direction[0] * length * t - normal[0] * w,
                       base[1] + direction[1] * length * t - normal[1] * w))
    shape = canvas.polygon_mask(points)
    canvas.outline(shape, 2.6)
    canvas.paint(shape, LEAF)
    vein = [(base[0] + direction[0] * length * t, base[1] + direction[1] * length * t)
            for t in np.linspace(0.1, 0.8, 6)]
    canvas.paint(canvas.line_mask(vein, 1.6), LEAF_DARK)


def vessel() -> Image:
    canvas = Canvas(*VESSEL_SIZE)
    cx, cy = VESSEL_CENTER

    def on_ring(angle: float, radius: float = VESSEL_OUTER) -> Point:
        return (cx + radius * math.cos(math.radians(angle)), cy + radius * math.sin(math.radians(angle)))

    # The stroke over the masks, with a pale edge above it, and the hook below the vessel
    reach = curve([on_ring(-38), (215, 62), (320, 58), (420, 66), (505, 58), (548, 68)])
    end = spiral((548, 80), 12, 0.85, -math.pi / 2)
    stroke(canvas, [(x, y - 2.5) for x, y in reach], 7, 3, RIM)
    stroke(canvas, reach, 11, 4)
    stroke(canvas, end, 4, 1.5)
    hook = curve([on_ring(140), (32, 182), (22, 210), (34, 228)]) + spiral((46, 222), 11, 0.8, math.pi)
    stroke(canvas, hook, 9, 1.5)
    leaf(canvas, (372, 62), -58, 34, 9)
    leaf(canvas, (470, 63), -118, 26, 7)
    leaf(canvas, on_ring(-75, VESSEL_OUTER - 4), -70, 54, 13)
    leaf(canvas, on_ring(-95, VESSEL_OUTER - 4), -122, 44, 11)

    ring = canvas.ellipse_mask(VESSEL_CENTER, (VESSEL_OUTER, VESSEL_OUTER))
    canvas.outline(ring, 4, RIM)
    canvas.paint(ring, INK)

    inside = canvas.ellipse_mask(VESSEL_CENTER, (VESSEL_INNER, VESSEL_INNER))
    h, w = inside.shape
    y, x = np.mgrid[0:h, 0:w].astype(np.float32) / SUPERSAMPLE
    depth = np.clip(1 - np.hypot(x - cx + 14, y - cy + 18) / (VESSEL_INNER * 1.5), 0, 1)
    swirl = cv2.resize(fractal_noise((VESSEL_SIZE[1], VESSEL_SIZE[0]), seed=7, octaves=4), (w, h))
    tone = (0.35 + 0.65 * depth) * (0.85 + 0.3 * swirl)
    glass = np.dstack([0.05 + 0.08 * tone, 0.09 + 0.12 * tone, 0.09 + 0.11 * tone])
    m = (inside.astype(np.float32) / 255)[..., None]
    canvas.pixels = np.concatenate([glass * m, m], axis=2) + canvas.pixels * (1 - m)

    shine = [on_ring(a, VESSEL_INNER - 9) for a in np.linspace(195, 255, 16)]
    canvas.paint(canvas.line_mask(shine, 5), (1, 1, 1), 0.3)
    canvas.paint(canvas.ellipse_mask(on_ring(262, VESSEL_INNER - 10), (3.5, 3.5)), (1, 1, 1), 0.45)
    inner_rim = [on_ring(a, VESSEL_INNER + 1) for a in np.linspace(20, 160, 30)]
    canvas.paint(canvas.line_mask(inner_rim, 2), RIM, 0.35)

    canvas.shadow(5, 0.4)
    return canvas.result()


def soul() -> Image:
    size = round(VESSEL_INNER * 2 + 8)
    canvas = Canvas(size, size)
    center = (size / 2, size / 2)
    disc = canvas.ellipse_mask(center, (VESSEL_INNER - 1, VESSEL_INNER - 1))
    h, w = disc.shape
    y, x = np.mgrid[0:h, 0:w].astype(np.float32) / SUPERSAMPLE
    swirl = cv2.resize(fractal_noise((size, size), seed=11, octaves=4), (w, h))
    # Brighter in the middle and where the swirls gather, a little blue at the rim
    edge = np.clip(np.hypot(x - center[0], y - center[1]) / VESSEL_INNER, 0, 1)
    light = 0.78 + 0.22 * swirl - 0.18 * edge**3
    color = np.dstack([0.86 * light, 0.93 * light, 0.92 * light + 0.04 * edge])
    m = (disc.astype(np.float32) / 255 * 0.96)[..., None]
    canvas.pixels = np.concatenate([color * m, m], axis=2)
    return canvas.result()


def main() -> None:
    parts = {"vessel": lambda: [vessel()], "soul": lambda: [soul()], "mask": lambda: [mask()],
             "mask_empty": lambda: [mask_empty()], "mask_break": mask_break}
    for name, make in parts.items():
        save(FOLDER / name, make())
        print(name, flush=True)


if __name__ == "__main__":
    main()
