"""Dust, speed lines, the trail of the hammer and its impact."""

from __future__ import annotations

import math

import cv2
import numpy as np

from pablo_picture import INK, SCALE, Image, disk, over
from pablo_puppet import (
    ORIGIN,
    Point,
    Pose,
    direction,
    empty,
    empty_mask,
    limb,
    line,
    paint,
    polygon,
    to_pixels,
)

DUST = (0.89, 0.85, 0.79)
DUST_EDGE = (0.50, 0.46, 0.42)
SPEED_LINE = (0.85, 0.92, 0.88)
TRAIL = (0.86, 0.94, 0.89)
FLASH = (0.97, 0.99, 0.95)
SPARK = (0.95, 0.98, 0.94)
PEBBLE = (0.45, 0.50, 0.47)


def _puff(x: float, y: float, radius: float, alpha: float) -> Image:
    mask = empty_mask()
    for dx, dy, size in ((0, 0, 1), (-0.9, 0.25, 0.7), (0.9, 0.3, 0.65), (0.2, -0.6, 0.6)):
        px, py = to_pixels((x + dx * radius, y + dy * radius))
        pixels = max(1, round(radius * size * SCALE))
        cv2.circle(mask, (round(px), round(py)), pixels, 255, -1, cv2.LINE_AA)
    mask[(ORIGIN[1] + 1) * SCALE :] = 0
    inside = cv2.erode(mask, disk(3))
    return over(paint(mask, DUST_EDGE, alpha), paint(inside, DUST, alpha))


def dust(
    image: Image, t: float, x: float, spread: float, size: float, right_only: bool = False
) -> Image:
    """Adds puffs at the ground that grow, drift apart and shrink away while t goes 0 to 1."""
    if not 0 <= t < 1:
        return image
    radius = size * (1.6 + 3.2 * math.sqrt(t)) * (1 - t) ** 0.6
    for side, scale, rise in ((-1, 1, 0), (1, 1, 0), (-1, 0.55, 5), (1, 0.6, 4)):
        if right_only and side < 0:
            continue
        at = x + side * spread * (9 + 13 * scale * math.sqrt(t))
        puff = _puff(at, -radius * 0.45 - rise * t, max(0.5, radius * scale), 1 - 0.5 * t)
        image = over(image, puff)
    return image


def speed_lines(image: Image, frame: int, alpha: float) -> Image:
    """Adds lines behind Pablo, under the image; their places change from frame to frame."""
    for j in range(6):
        y = -66 + j * 10
        length = 13 + 7 * ((j * 5 + frame * 3) % 4)
        x = -34 - ((j * 17 + frame * 11) % 23)
        mask = line([(x, y), (x - length, y)], 0.7)
        image = over(paint(mask, SPEED_LINE, alpha * (0.45 + 0.1 * (j % 3))), image)
    return image


def hammer_trail(image: Image, start: Pose, end: Pose) -> Image:
    """Adds the arc that the hammer sweeps between two poses, under the image."""

    def edge(t: float) -> tuple[Point, Point]:
        x, y, angle, reach = (
            start[k] * (1 - t) + end[k] * t
            for k in ("grip_x", "grip_y", "hammer_angle", "hammer_reach")
        )
        ux, uy = direction(angle)
        x, y = x + ux * reach, y + uy * reach
        width = 15 * (0.25 + 0.75 * t)
        outer = (x + ux * width * 0.7, y + uy * width * 0.7)
        inner = (x - ux * width * 0.5, y - uy * width * 0.5)
        return outer, inner

    trail = empty()
    count = 14
    for i in range(count):
        (outer0, inner0), (outer1, inner1) = edge(i / count), edge((i + 1) / count)
        piece = polygon([outer0, outer1, inner1, inner0])
        trail = np.maximum(trail, paint(piece, TRAIL, 0.5 * (i + 1) / count))
    return over(trail, image)


def impact(t: float) -> Image:
    """Draws the hammer hitting a surface at y = 0, with sparks flying up from the origin."""
    image = empty()
    left = 1 - t
    if t < 0.22:
        fade = 1 - t / 0.22
        mask = empty_mask()
        x, y = to_pixels((0, 0))
        axes = (round((17 + 12 * t) * SCALE), round(5 * fade * SCALE) + 1)
        cv2.ellipse(mask, (round(x), round(y)), axes, 0, 180, 360, 255, -1, cv2.LINE_AA)
        image = over(image, paint(mask, FLASH, 0.8 * fade))

    sparks = (
        (-168, 17, 15),
        (-147, 14, 14),
        (-120, 10, 15),
        (-62, 10, 15),
        (-35, 15, 14),
        (-12, 18, 15),
    )
    if t < 0.75:
        for angle, length, distance in sparks:
            ux, uy = direction(angle)
            near = distance + 20 * (1 - (1 - t) ** 2)
            far = near + length * left
            width = 2.3 * left
            spark = [
                (ux * near - uy * width, uy * near + ux * width),
                (ux * far, uy * far),
                (ux * near + uy * width, uy * near - ux * width),
            ]
            image = over(image, paint(polygon(spark), SPARK, min(1, 2.2 * (0.75 - t))))

    pebbles = (
        (-24, -52, 1.7),
        (-13, -70, 1.3),
        (15, -64, 1.5),
        (27, -46, 1.8),
        (34, -30, 1.2),
        (-35, -28, 1.3),
    )
    for vx, vy, radius in pebbles:
        x = vx * t * 1.25 + np.sign(vx) * 11
        y = min(-radius, vy * t * 1.5 + 95 * t * t - 2)
        alpha = min(1, 3 * left)
        for width, color in ((2 * radius + 1.2, INK), (2 * radius - 0.4, PEBBLE)):
            image = over(image, paint(limb([(x, y), (x + 0.1, y)], [width, width]), color, alpha))
    return dust(image, t, 0, 1.25, 1.25)
