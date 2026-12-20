"""Puppet of Pablo: the mask and the hammer come from the picture, the rest is drawn.

Positions are in units with the origin between his feet and y pointing down. Angles are in
degrees: 0 points right, 90 points down. Pablo faces right.
"""

from __future__ import annotations

import math
from collections.abc import Sequence

import cv2
import numpy as np

from pablo_picture import INK, SCALE, Image, Part, cut_hammer, cut_head, over

ORIGIN = (110, 140)
CANVAS = (240, 170)
WIDTH, HEIGHT = CANVAS[0] * SCALE, CANVAS[1] * SCALE

FAR_LEG = (0.05, 0.053, 0.062)
SHAFT = (0.50, 0.41, 0.37)
SHAFT_LIGHT = (0.66, 0.56, 0.49)
WRAP = (0.30, 0.22, 0.20)
BLADE = (0.66, 0.69, 0.75)
BLADE_DARK = (0.45, 0.49, 0.57)
CLOAK = (0.345, 0.56, 0.315)
CLOAK_FRONT = (0.225, 0.40, 0.235)
HAMMER_LENGTH = 74

Point = tuple[float, float]
Pose = dict[str, float]

REST: Pose = dict(
    hip_x=0,
    hip_y=-21,
    neck_x=0,
    neck_y=-47,
    head_x=0,  # head relative to the neck
    head_y=-17.5,
    head_angle=0,
    head_squash=1,  # height factor of the head; the width gets the inverse
    back_foot_x=-8,
    back_foot_y=0,
    front_foot_x=5,
    front_foot_y=0,
    back_toe_angle=0,
    front_toe_angle=0,
    grip_x=34,
    grip_y=-41,
    hammer_angle=91,  # direction from the grip to the head of the hammer
    hammer_reach=29,  # distance from the grip to the head of the hammer
    hammer_in_front=1,  # 1: in front of the body, 0: behind it
    two_hands=0,
    cloak_top_angle=104,  # direction of the cloak at the neck
    cloak_hem_angle=101,  # and at the hem
    cloak_length=35,
    cloak_width=17.5,
    flutter=0.03,
    flutter_phase=0,
    flap_length=1,  # length factor of the front flap of the cloak, 0 hides it
    flap_angle=84,
    hurt=0,
)

HEAD = cut_head(2, 0, (50, 35, 120, 73))
HURT_HEAD = cut_head(5, 1, (25, 30, 90, 68), keep=(25, 25, 95, 68))
HAMMER = cut_hammer()


def empty() -> Image:
    return np.zeros((HEIGHT, WIDTH, 4), np.float32)


def empty_mask() -> Image:
    return np.zeros((HEIGHT, WIDTH), np.uint8)


def to_pixels(point: Point) -> Point:
    return (point[0] + ORIGIN[0]) * SCALE, (point[1] + ORIGIN[1]) * SCALE


def direction(degrees: float) -> Point:
    return math.cos(math.radians(degrees)), math.sin(math.radians(degrees))


def paint(mask: Image, color: Sequence[float], alpha: float = 1) -> Image:
    m = mask.astype(np.float32) / 255 * alpha
    return np.dstack([m * color[0], m * color[1], m * color[2], m])


def _fixed_point(points: Sequence[Point]) -> Image:
    """OpenCV draws smoothly from integers with 4 fractional bits."""
    return np.round(np.array([to_pixels(p) for p in points]) * 16).astype(np.int32)


def polygon(points: Sequence[Point]) -> Image:
    mask = empty_mask()
    cv2.fillPoly(mask, [_fixed_point(points)], 255, cv2.LINE_AA, 4)
    return mask


def line(points: Sequence[Point], width: float, closed: bool = False) -> Image:
    mask = empty_mask()
    thickness = max(1, round(width * SCALE))
    cv2.polylines(mask, [_fixed_point(points)], closed, 255, thickness, cv2.LINE_AA, 4)
    return mask


def stroke(points: Sequence[Point], widths: Sequence[float]) -> Image:
    """Draws a pen line that gets thicker or thinner evenly from its start to its end."""
    p = np.array(points, float)
    along = np.gradient(p, axis=0)
    normals = np.stack([-along[:, 1], along[:, 0]], 1) / np.linalg.norm(along, axis=1)[:, None]
    half = np.linspace(widths[0], widths[1], len(p))[:, None] / 2
    return polygon([*(p + normals * half), *(p - normals * half)[::-1]])


def limb(points: Sequence[Point], widths: Sequence[float]) -> Image:
    """Draws a tapered limb through two points, or through three with a soft bend."""
    mask = empty_mask()
    p = np.array(points, float)
    steps = np.linspace(0, 1, 40)
    if len(p) == 3:
        control = p[1] * 1.75 - (p[0] + p[2]) * 0.375
        path = [(1 - t) ** 2 * p[0] + 2 * t * (1 - t) * control + t * t * p[2] for t in steps]
    else:
        path = [p[0] + (p[1] - p[0]) * t for t in steps]
    for point, width in zip(path, np.interp(steps, np.linspace(0, 1, len(p)), widths)):
        x, y = to_pixels(point)
        radius = max(8, round(width * SCALE / 2 * 16))
        cv2.circle(mask, (round(x * 16), round(y * 16)), radius, 255, -1, cv2.LINE_AA, 4)
    return mask


def joint(a: Point, b: Point, bone: float, bend: int) -> Point:
    """Finds the knee or elbow between a and b for two bones of equal length."""
    distance = math.hypot(b[0] - a[0], b[1] - a[1])
    if distance >= 2 * bone:
        return (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
    angle = math.atan2(b[1] - a[1], b[0] - a[0]) + math.acos(distance / (2 * bone)) * bend
    return a[0] + bone * math.cos(angle), a[1] + bone * math.sin(angle)


def place(part: Part, at: Point, degrees: float = 0, scale: Point = (1, 1)) -> Image:
    image, pivot = part
    c, s = direction(degrees)
    matrix = np.array([[c * scale[0], -s * scale[1]], [s * scale[0], c * scale[1]]])
    offset = np.array(to_pixels(at)) - matrix @ np.array(pivot)
    return cv2.warpAffine(image, np.float32(np.hstack([matrix, offset[:, None]])), (WIDTH, HEIGHT))


def cloak(
    neck: Point,
    angles: tuple[float, float],
    length: float,
    widths: tuple[float, float],
    phase: float,
    flutter: float,
    teeth: int,
    color: Sequence[float],
) -> Image:
    """Draws a cloak that hangs from the neck along a curved spine and ends in leaf teeth.

    A fold runs from the neck to every notch between two teeth, and a vein to every tip.

    `angles` and `widths` are the values at the neck and at the hem. A wave of strength
    `flutter` runs down the spine once while `phase` grows by 1.
    """
    count = 24
    spine = [np.array(neck, float)]
    headings = []
    for i in range(count):
        s = (i + 0.5) / count
        wave = flutter * s * math.sin(2 * math.pi * (phase - s * 0.8))
        heading = math.radians(angles[0] + (angles[1] - angles[0]) * s) + wave
        headings.append(heading)
        step = np.array([math.cos(heading), math.sin(heading)])
        spine.append(spine[-1] + length / count * step)
    headings.append(headings[-1])

    def at(along: float, across: float) -> Image:
        """Point of the cloth; along: 0 neck, 1 hem; across: -1 and 1 are the sides."""
        f = min(max(along, 0), 1) * count
        i = min(int(f), count - 1)
        heading = headings[min(int(f), count)]
        point = spine[i] + (spine[i + 1] - spine[i]) * (f - i)
        if along > 1:
            point = point + (along - 1) * length * np.array([math.cos(heading), math.sin(heading)])
        width = widths[0] + (widths[1] - widths[0]) * min(along, 1.15) ** 0.8
        width -= 1.6 * math.sin(math.pi * min(along, 1))
        return point + across * width * np.array([-math.sin(heading), math.cos(heading)])

    hem = []
    tips = []
    for i in range(teeth):
        start, end = 1 - 2 * i / teeth, 1 - 2 * (i + 1) / teeth
        tip = start * 0.72 + end * 0.28
        sway = 0.05 * math.sin(i * 2.3 + 2 * math.pi * phase)
        reach = 1.1 + sway + (0.05 if i % 2 else 0)
        tips.append((reach, tip * 1.1))
        hem.append(at(reach, tip * 1.1))
        if i < teeth - 1:
            hem.append(at(0.90, end))
    sides = np.linspace(0, 0.93, 14)
    outline = [at(s, 1) for s in sides] + hem + [at(s, -1) for s in sides][::-1]
    mask = polygon(outline)

    # Darker under the head
    ys, xs = np.mgrid[0:HEIGHT, 0:WIDTH].astype(np.float32)
    x, y = to_pixels(neck)
    distance = np.hypot(xs - x, ys - y) / SCALE
    light = np.clip((distance - 6) / 16, 0, 1)[..., None]
    alpha = (mask.astype(np.float32) / 255)[..., None]
    shaded = np.float32(color) * (0.72 + 0.28 * light)
    image = np.dstack([shaded * alpha, alpha]).astype(np.float32)

    def along_cloth(start: Point, end: Point) -> list[Image]:
        """Line over the cloth between two points given as (along, across), gently bent."""
        steps = np.linspace(0, 1, 14)
        bend = 0.07 * np.sin(math.pi * steps)
        return [
            at(start[0] + (end[0] - start[0]) * t, start[1] + (end[1] - start[1]) * t + b)
            for t, b in zip(steps, bend)
        ]

    def inside(drawing: Image) -> Image:
        return np.minimum(drawing, mask)

    dark = [c * 0.66 for c in color]
    bright = [min(1, c * 1.28) for c in color]
    for along, across in tips:
        vein = along_cloth((0.45, across * 0.62), (along - 0.09, across * 0.97))
        image = over(image, paint(inside(stroke(vein, [0.5, 1.0])), bright, 0.75))
        for s in (0.70, 0.84):
            for side in (-1, 1):
                start = (s, across * (0.35 + 0.6 * s))
                branch = along_cloth(start, (s + 0.10, start[1] + side * 0.13))
                image = over(image, paint(inside(stroke(branch, [0.7, 0.3])), bright, 0.6))
    lit_edge = along_cloth((0.10, 0.74), (0.90, 0.86))
    image = over(image, paint(inside(stroke(lit_edge, [0.8, 1.6])), bright, 0.8))
    for i in range(1, teeth):
        across = 1 - 2 * i / teeth
        fold = along_cloth((0.10 + 0.07 * (i % 2), across * 0.45), (0.91, across))
        far_side = along_cloth((0.10, across * 0.45 - 0.05), (0.95, across - 0.24))
        image = over(image, paint(inside(polygon([*fold, *far_side[::-1]])), dark, 0.8))
        image = over(image, paint(inside(stroke(fold, [0.4, 1.5])), INK))
    return over(image, paint(line(outline, 1.15, closed=True), INK))


def _hammer(grip: Point, angle: float, reach: float) -> list[Image]:
    ux, uy = direction(angle)
    head = (grip[0] + ux * reach, grip[1] + uy * reach)
    rest = HAMMER_LENGTH - reach
    end = (grip[0] - ux * rest, grip[1] - uy * rest)
    shaft = [end, (head[0] - ux * 6, head[1] - uy * 6)]
    blade = [
        (end[0] - ux * 5, end[1] - uy * 5),
        (end[0] - uy * 3.6, end[1] + ux * 3.6),
        (end[0] + ux * 5, end[1] + uy * 5),
        (end[0] + uy * 3.6, end[1] - ux * 3.6),
    ]

    def on_shaft(distance: float, side: float) -> Point:
        """Point at a distance from the end of the shaft, to one side of its middle."""
        return end[0] + ux * distance - uy * side, end[1] + uy * distance + ux * side

    wrap = []
    for distance in (8, 11, 14, 52, 55, 58):
        band = line([on_shaft(distance, -1.5), on_shaft(distance + 1.6, 1.5)], 1.7)
        wrap.append(paint(band, WRAP))
    return [
        paint(line(shaft, 4.3), INK),
        paint(line(shaft, 2.4), SHAFT),
        paint(line([on_shaft(9, -0.7), on_shaft(HAMMER_LENGTH - 7, -0.7)], 0.7), SHAFT_LIGHT),
        *wrap,
        paint(polygon(blade), BLADE),
        paint(polygon([blade[0], blade[1], blade[2]]), BLADE_DARK),
        paint(line(blade, 1.2, closed=True), INK),
        place(HAMMER, head, angle - 180, (0.9, 0.9)),
    ]


def _leg(hip: Point, foot: Point, toe_angle: float, color: Sequence[float]) -> list[Image]:
    ankle = (foot[0], foot[1] - 1.6)
    ux, uy = direction(toe_angle)
    toe = (ankle[0] + 2.6 * ux, ankle[1] + 0.6 + 2.6 * uy)
    return [
        paint(limb([hip, joint(hip, ankle, 12.4, -1), ankle], [8.4, 6.2, 3.2]), color),
        paint(limb([ankle, toe], [3.0, 1.5]), color),
    ]


def _arm(shoulder: Point, hand: Point) -> list[Image]:
    distance = math.hypot(hand[0] - shoulder[0], hand[1] - shoulder[1])
    elbow = joint(shoulder, hand, max(11.5, 0.52 * distance), 1)
    return [
        paint(limb([shoulder, elbow, hand], [4.8, 4.2, 3.6]), INK),
        paint(limb([hand, (hand[0] + 0.1, hand[1])], [5.4, 5.4]), INK),
    ]


def draw(pose: Pose) -> Image:
    p = pose
    hip = (p["hip_x"], p["hip_y"])
    neck = (p["neck_x"], p["neck_y"])
    shoulder = (neck[0] + 5, neck[1] + 4)
    grip = (p["grip_x"], p["grip_y"])
    hammer = _hammer(grip, p["hammer_angle"], p["hammer_reach"])
    arm = _arm(shoulder, grip)
    in_front = p["hammer_in_front"] >= 0.5
    chest = ((neck[0] + hip[0]) / 2 + 2, (neck[1] + hip[1]) / 2)
    body = [(neck[0] + 1, neck[1] + 2), chest, (hip[0], hip[1] + 1)]

    layers = [] if in_front else hammer
    layers = layers + _leg(
        (hip[0] - 2, hip[1]), (p["back_foot_x"], p["back_foot_y"]), p["back_toe_angle"], FAR_LEG
    )
    layers.append(paint(limb(body, [9, 13, 11]), INK))
    layers += _leg(
        (hip[0] + 2, hip[1]), (p["front_foot_x"], p["front_foot_y"]), p["front_toe_angle"], INK
    )
    if p["flap_length"] > 0:
        layers.append(
            cloak(
                (neck[0] + 7, neck[1] + 1),
                (p["flap_angle"] - 8, p["flap_angle"] + 8),
                27 * p["flap_length"],
                (4, 5.5),
                p["flutter_phase"] + 0.3,
                p["flutter"],
                teeth=2,
                color=CLOAK_FRONT,
            )
        )
    layers.append(
        cloak(
            (neck[0] - 1.5, neck[1] - 1),
            (p["cloak_top_angle"], p["cloak_hem_angle"]),
            p["cloak_length"],
            (8.5, p["cloak_width"]),
            p["flutter_phase"],
            p["flutter"],
            teeth=4,
            color=CLOAK,
        )
    )
    if not in_front:
        layers += arm
    is_hurt = p["hurt"] > 0.5
    layers.append(
        place(
            HURT_HEAD if is_hurt else HEAD,
            (neck[0] + p["head_x"], neck[1] + p["head_y"]),
            p["head_angle"] + (13 if is_hurt else 0),  # this mask is tilted in the picture
            (1 / math.sqrt(p["head_squash"]), p["head_squash"]),
        )
    )
    if in_front:
        layers += hammer + arm
    if p["two_hands"] > 0.5:
        ux, uy = direction(p["hammer_angle"])
        layers += _arm((shoulder[0] + 2, shoulder[1] + 1), (grip[0] + ux * 11, grip[1] + uy * 11))

    image = empty()
    for layer in layers:
        image = over(image, layer)
    return image
