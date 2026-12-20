#!/usr/bin/env python3
"""Draws placeholder animation frames of Pablo with a small vector rig.

Writes art/pablo/<animation>/<frame>.png, the same files an artist would draw by hand, so
the packer and the game cannot tell the difference. Replace any folder with hand-drawn
frames and stop generating it (see --only).

Every frame is one Pose: offsets and angles of the body parts. Pablo faces right; the game
mirrors him for the left. The frame is FRAME_SIZE pixels square with his feet at PIVOT,
the pivot that art/pablo/sprite.json declares.

Needs pycairo:  pip install pycairo
Usage:          python3 tools/art/generate_pablo.py [--only run,jump] [--sheet preview.png]
"""

from __future__ import annotations

import argparse
import math
from dataclasses import dataclass, replace
from pathlib import Path

import cairo

FRAME_SIZE = 192
PIVOT = (96, 180)
OUTPUT = Path(__file__).resolve().parents[2] / "art" / "pablo"

# Colors, sampled from the reference picture and evened out
OUTLINE = (0.07, 0.07, 0.08)
BODY = (0.08, 0.08, 0.09)
MASK = (0.95, 0.95, 0.93)
MASK_SHADE = (0.80, 0.83, 0.80)
EYE = (0.05, 0.05, 0.06)
LEAF = (0.56, 0.71, 0.29)
LEAF_LIGHT = (0.70, 0.82, 0.40)
LEAF_DARK = (0.33, 0.48, 0.17)
VEIN = (0.25, 0.37, 0.13)
STONE = (0.55, 0.58, 0.56)
STONE_LIGHT = (0.71, 0.74, 0.71)
STONE_DARK = (0.38, 0.41, 0.40)
SHAFT = (0.16, 0.16, 0.17)

LINE = 2.4  # outline width in pixels


@dataclass(frozen=True)
class Pose:
    """Where the parts are in one frame. Lengths in pixels, angles in degrees, y down."""

    body_y: float = 0.0          # whole body up (-) or down (+), the legs stretch to match
    squash: float = 1.0          # height factor around the feet; width gets the inverse
    lean: float = 0.0            # forward (+) tilt of the upper body around the hips
    head_y: float = 0.0          # head lag on top of the body
    back_foot: tuple[float, float] = (-6.0, 0.0)   # foot position relative to the hip column
    front_foot: tuple[float, float] = (6.0, 0.0)
    cape_sway: float = 0.0       # hem moves back (-) or forward (+)
    cape_lift: float = 0.0       # hem flares up (+), for falling
    sword_angle: float = 0.0     # extra tilt of the sword, + leans it further back
    sword_y: float = 0.0         # sword bob relative to the body


# --- small drawing helpers -------------------------------------------------------------


def fill_and_outline(ctx: cairo.Context, color, width: float = LINE) -> None:
    ctx.set_source_rgb(*color)
    ctx.fill_preserve()
    ctx.set_source_rgb(*OUTLINE)
    ctx.set_line_width(width)
    ctx.stroke()


def polygon(ctx: cairo.Context, points) -> None:
    ctx.move_to(*points[0])
    for point in points[1:]:
        ctx.line_to(*point)
    ctx.close_path()


def smooth_closed(ctx: cairo.Context, points, tension: float = 0.5) -> None:
    """Closed Catmull-Rom curve through the points."""
    count = len(points)
    ctx.move_to(*points[0])
    for i in range(count):
        p0, p1 = points[i - 1], points[i]
        p2, p3 = points[(i + 1) % count], points[(i + 2) % count]
        c1 = (p1[0] + (p2[0] - p0[0]) * tension / 3, p1[1] + (p2[1] - p0[1]) * tension / 3)
        c2 = (p2[0] - (p3[0] - p1[0]) * tension / 3, p2[1] - (p3[1] - p1[1]) * tension / 3)
        ctx.curve_to(*c1, *c2, *p2)
    ctx.close_path()


# --- body parts, all drawn around the feet at (0, 0) ----------------------------------

HIP_Y = -18.0      # hips above the feet
NECK_Y = -56.0     # where the cape hangs from
HEAD_Y = -82.0     # center of the mask


def draw_leg(ctx: cairo.Context, hip_x: float, hip_y: float, foot, shade) -> None:
    fx, fy = foot
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    # The leg: a thin black stroke with an outline, then the pointed foot
    ctx.move_to(hip_x, hip_y)
    ctx.curve_to(hip_x, hip_y + 6, fx, fy - 8, fx, fy - 2)
    ctx.set_source_rgb(*OUTLINE)
    ctx.set_line_width(7.0)
    ctx.stroke_preserve()
    ctx.set_source_rgb(*shade)
    ctx.set_line_width(4.0)
    ctx.stroke()
    polygon(ctx, [(fx - 3, fy - 4), (fx + 6, fy - 1), (fx + 7, fy), (fx - 3, fy)])
    fill_and_outline(ctx, shade, 1.6)


def draw_sword_blade(ctx: cairo.Context) -> None:
    """The stone slab, in sword space: the guard at (0, 0), the blade toward -y."""
    # A broken stone tablet: straight back edge, notched front edge, chipped tip
    outline = [
        (-17, 0), (-20, -46), (-18, -88), (-12, -98), (0, -95), (8, -100), (19, -94),
        (21, -79), (14, -72), (22, -63), (21, -41), (15, -35), (22, -27), (19, 0),
    ]
    polygon(ctx, outline)
    fill_and_outline(ctx, STONE, LINE + 0.4)
    # Lit face and shadowed edge
    polygon(ctx, [(-13, -4), (-16, -46), (-14, -84), (-6, -91), (-3, -46), (-5, -4)])
    ctx.set_source_rgba(*STONE_LIGHT, 0.85)
    ctx.fill()
    polygon(ctx, [(12, -4), (14, -34), (17, -41), (17, -62), (13, -70), (9, -46), (8, -4)])
    ctx.set_source_rgba(*STONE_DARK, 0.75)
    ctx.fill()
    # Guard: a short crossbar where slab and shaft meet, behind the body with the slab
    polygon(ctx, [(-21, -3), (13, -3), (12, 4), (-20, 4)])
    fill_and_outline(ctx, STONE_DARK, 1.8)
    # Cracks
    ctx.set_source_rgb(*OUTLINE)
    ctx.set_line_width(1.4)
    ctx.move_to(4, -95)
    ctx.line_to(1, -79)
    ctx.line_to(6, -67)
    ctx.stroke()
    ctx.move_to(-19, -52)
    ctx.line_to(-9, -47)
    ctx.stroke()


def draw_sword_shaft(ctx: cairo.Context) -> None:
    """The long grip below the guard, with a spear point as pommel, in sword space."""
    ctx.set_line_cap(cairo.LINE_CAP_BUTT)
    ctx.move_to(0, 5)
    ctx.line_to(0, 46)
    ctx.set_source_rgb(*OUTLINE)
    ctx.set_line_width(7.0)
    ctx.stroke_preserve()
    ctx.set_source_rgb(*SHAFT)
    ctx.set_line_width(4.0)
    ctx.stroke()
    # Wrapping bands
    ctx.set_source_rgb(*STONE_DARK)
    ctx.set_line_width(1.2)
    for y in (8, 14, 20):
        ctx.move_to(-2, y)
        ctx.line_to(2, y + 2)
        ctx.stroke()
    # Spear point
    polygon(ctx, [(-4, 44), (4, 44), (0, 58)])
    fill_and_outline(ctx, STONE, 1.6)


def cape_points(pose: Pose):
    """Outline of the leaf cape behind the body: from the neck back and down to a torn hem."""
    sway, lift = pose.cape_sway, pose.cape_lift
    hem_y = HIP_Y + 4 - lift
    return [
        (6, NECK_Y - 2),
        (-8, NECK_Y + 2),
        (-18 + sway * 0.4, NECK_Y + 16 - lift * 0.3),
        (-26 + sway * 0.8, hem_y - 6),
        (-31 + sway, hem_y + 4 + lift * 0.4),        # back point
        (-20 + sway * 0.8, hem_y - 1),
        (-16 + sway * 0.7, hem_y + 9 + lift * 0.1),  # point
        (-7 + sway * 0.5, hem_y + 1),
        (-1 + sway * 0.3, hem_y + 8),                # point
        (6 + sway * 0.2, hem_y),
        (11, NECK_Y + 22),
    ]


def draw_cape(ctx: cairo.Context, pose: Pose) -> None:
    points = cape_points(pose)
    smooth_closed(ctx, points, tension=0.35)
    fill_and_outline(ctx, LEAF)
    # Darker underside along the back edge
    ctx.save()
    smooth_closed(ctx, points, tension=0.35)
    ctx.clip()
    ctx.set_source_rgba(*LEAF_DARK, 0.9)
    smooth_closed(ctx, [(p[0] - 9, p[1] + 3) for p in points[1:6]] + [(-12, NECK_Y + 6)], 0.3)
    ctx.fill()
    ctx.restore()
    # Veins: a midrib and side veins
    ctx.set_source_rgb(*VEIN)
    ctx.set_line_width(1.3)
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    sway, lift = pose.cape_sway, pose.cape_lift
    ctx.move_to(0, NECK_Y + 2)
    ctx.curve_to(-6, NECK_Y + 16, -10 + sway * 0.4, HIP_Y - 8 - lift * 0.6,
                 -14 + sway * 0.7, HIP_Y + 6 - lift)
    ctx.stroke()
    for t, length in ((0.3, 9), (0.55, 10), (0.78, 8)):
        x = -6 * t - 8 * t * t + sway * 0.5 * t
        y = NECK_Y + 2 + (HIP_Y - NECK_Y) * t - lift * t * 0.8
        ctx.move_to(x, y)
        ctx.line_to(x - length, y + length * 0.35 - lift * 0.15)
        ctx.stroke()


def draw_torso(ctx: cairo.Context) -> None:
    smooth_closed(ctx, [(-8, NECK_Y + 4), (9, NECK_Y + 4), (11, HIP_Y - 2), (0, HIP_Y + 3),
                        (-10, HIP_Y - 2)], tension=0.4)
    fill_and_outline(ctx, BODY)


def draw_collar(ctx: cairo.Context, pose: Pose) -> None:
    """The leaf drape in front of the chest, under the mask, with a torn lower edge."""
    sway = pose.cape_sway * 0.3
    lift = pose.cape_lift * 0.4
    bottom = HIP_Y - 4 - lift
    points = [
        (-12, NECK_Y - 3), (14, NECK_Y - 4), (19, NECK_Y + 10),
        (16 + sway, bottom - 4), (19 + sway, bottom + 6),        # front point
        (9 + sway, bottom), (5 + sway, bottom + 8),             # point
        (-1 + sway, bottom - 2), (-6 + sway, bottom + 3),
        (-9, NECK_Y + 14),
    ]
    smooth_closed(ctx, points, tension=0.3)
    fill_and_outline(ctx, LEAF_LIGHT)
    ctx.save()
    smooth_closed(ctx, points, tension=0.3)
    ctx.clip()
    ctx.set_source_rgba(*LEAF, 0.9)
    ctx.rectangle(-20, NECK_Y + 12, 50, 40)
    ctx.fill()
    ctx.restore()
    smooth_closed(ctx, points, tension=0.3)
    ctx.set_source_rgb(*OUTLINE)
    ctx.set_line_width(LINE)
    ctx.stroke()
    ctx.set_source_rgb(*VEIN)
    ctx.set_line_width(1.2)
    ctx.move_to(3, NECK_Y)
    ctx.curve_to(6, NECK_Y + 12, 8 + sway, bottom - 10, 10 + sway, bottom + 3)
    ctx.stroke()
    for y, length in ((NECK_Y + 10, 7), (NECK_Y + 20, 8)):
        ctx.move_to(6, y)
        ctx.line_to(6 + length, y + 4)
        ctx.stroke()


def mask_path(ctx: cairo.Context, w: float, h: float) -> None:
    """Rounded mask, widest above the eyes and narrowing to a soft chin."""
    ctx.move_to(0, -h / 2)
    ctx.curve_to(w * 0.56, -h / 2, w * 0.58, h * 0.12, w * 0.2, h * 0.44)
    ctx.curve_to(w * 0.1, h * 0.52, -w * 0.1, h * 0.52, -w * 0.2, h * 0.44)
    ctx.curve_to(-w * 0.58, h * 0.12, -w * 0.56, -h / 2, 0, -h / 2)
    ctx.close_path()


def eye_path(ctx: cairo.Context, cx: float, cy: float, length: float, height: float,
             angle: float) -> None:
    ctx.save()
    ctx.translate(cx, cy)
    ctx.rotate(math.radians(angle))
    a, b = length / 2, height
    # A nearly flat lid on top and a full curve below make the look stern
    ctx.move_to(-a, 0)
    ctx.curve_to(-a * 0.4, -b * 0.3, a * 0.5, -b * 0.3, a, 0)
    ctx.curve_to(a * 0.6, b * 1.1, -a * 0.5, b * 1.1, -a, 0)
    ctx.close_path()
    ctx.restore()


def draw_head(ctx: cairo.Context) -> None:
    w, h = 54.0, 47.0
    ctx.save()
    ctx.translate(3, HEAD_Y)
    mask_path(ctx, w, h)
    ctx.set_source_rgb(*MASK)
    ctx.fill_preserve()
    ctx.save()
    ctx.clip()
    # Shade on the side away from the light, which comes from the upper right
    ctx.set_source_rgba(*MASK_SHADE, 1.0)
    ctx.arc(-24, 10, 26, 0, 2 * math.pi)
    ctx.fill()
    ctx.set_source_rgb(*MASK)
    ctx.arc(-14, 2, 25, 0, 2 * math.pi)
    ctx.fill()
    ctx.restore()
    mask_path(ctx, w, h)
    ctx.set_source_rgb(*OUTLINE)
    ctx.set_line_width(LINE + 0.6)
    ctx.stroke()
    # Stern slanted eyes, inner ends lower; turned a little toward the facing side
    ctx.set_source_rgb(*EYE)
    eye_path(ctx, -7.5, 1.0, 15.5, 7.4, 22)
    ctx.fill()
    eye_path(ctx, 14.5, 1.0, 17.0, 8.0, -22)
    ctx.fill()
    ctx.restore()


def draw_hand(ctx: cairo.Context) -> None:
    ctx.arc(0, 0, 4.2, 0, 2 * math.pi)
    fill_and_outline(ctx, BODY, 1.6)


# --- the whole character ------------------------------------------------------------------

SWORD_BASE_ANGLE = -28.0      # degrees from vertical, leaning back over the shoulder
GRIP = (12.0, -36.0)          # where the hand holds the sword, relative to the feet


def draw_pablo(ctx: cairo.Context, pose: Pose) -> None:
    hip_y = HIP_Y + pose.body_y

    ctx.save()
    # Squash and stretch around the feet
    ctx.scale(1.0 / math.sqrt(pose.squash), pose.squash)

    # The back leg is in the shade behind everything
    draw_leg(ctx, -4, hip_y, pose.back_foot, (0.17, 0.17, 0.19))

    # The upper body leans around the hips and moves with body_y
    ctx.save()
    ctx.translate(0, hip_y)
    ctx.rotate(math.radians(pose.lean))
    ctx.translate(0, -HIP_Y)

    # Sword space: the guard sits just above and behind the grip
    sword_angle = SWORD_BASE_ANGLE - pose.sword_angle
    def to_sword_space():
        ctx.translate(GRIP[0], GRIP[1] + pose.sword_y)
        ctx.rotate(math.radians(sword_angle))
        ctx.translate(0, -14)

    ctx.save()
    to_sword_space()
    draw_sword_blade(ctx)
    ctx.restore()

    draw_cape(ctx, pose)
    draw_torso(ctx)
    ctx.restore()

    draw_leg(ctx, 4, hip_y, pose.front_foot, BODY)

    ctx.save()
    ctx.translate(0, hip_y)
    ctx.rotate(math.radians(pose.lean))
    ctx.translate(0, -HIP_Y)
    draw_collar(ctx, pose)
    ctx.save()
    to_sword_space()
    draw_sword_shaft(ctx)
    ctx.restore()
    ctx.save()
    ctx.translate(GRIP[0], GRIP[1] + pose.sword_y)
    draw_hand(ctx)
    ctx.restore()
    ctx.translate(0, pose.head_y)
    draw_head(ctx)
    ctx.restore()

    ctx.restore()


# --- animations ---------------------------------------------------------------------------


def idle_frames() -> list[Pose]:
    """Slow breathing: the body sinks and rises, the cape and the sword follow late."""
    frames = []
    for i in range(6):
        phase = 2 * math.pi * i / 6
        breath = (1 - math.cos(phase)) / 2         # 0 .. 1 .. 0
        late = (1 - math.cos(phase - 0.9)) / 2
        frames.append(Pose(body_y=1.6 * breath, head_y=0.6 * late, squash=1.0 - 0.012 * breath,
                           cape_sway=-1.2 * late, sword_angle=1.2 * late, sword_y=0.6 * late))
    return frames


def run_frames() -> list[Pose]:
    """Eight-frame run cycle: frame 0 is the front foot striking the ground."""
    frames = []
    stride, lift = 11.0, 7.0
    for i in range(8):
        phase = 2 * math.pi * i / 8

        def foot(p: float) -> tuple[float, float]:
            # Forward on the ground half of the cycle, raised on the way back
            x = stride * math.cos(p)
            y = -lift * max(0.0, math.sin(p)) ** 1.2
            return (x + 2, y)

        spread = abs(math.cos(phase))              # 1 at contact, 0 when the legs pass
        frames.append(Pose(
            body_y=1.8 * spread - 1.0,             # low at contact, high in between
            squash=1.0 + 0.025 * (0.5 - spread),
            lean=7.0,
            head_y=0.8 * spread,
            back_foot=foot(phase + math.pi),
            front_foot=foot(phase),
            cape_sway=-6.0 + 1.6 * math.sin(2 * phase),
            cape_lift=1.5 + 1.0 * math.cos(2 * phase),
            sword_angle=4.0 + 1.4 * math.sin(2 * phase + 0.6),
            sword_y=0.9 * spread,
        ))
    return frames


def jump_frames() -> list[Pose]:
    """Rising: stretched take-off, then the legs tuck while the cape trails below."""
    return [
        Pose(squash=1.07, body_y=-1, back_foot=(-3, 1), front_foot=(3, 1), cape_sway=-2,
             cape_lift=-3, sword_angle=-3, sword_y=2),
        Pose(squash=1.04, body_y=-3, lean=-3, back_foot=(-6, -6), front_foot=(5, -4),
             cape_sway=-3, cape_lift=-4, sword_angle=-2, sword_y=1.5),
        Pose(squash=1.0, body_y=-4, lean=-2, back_foot=(-7, -9), front_foot=(6, -8),
             cape_sway=-3, cape_lift=-2, sword_angle=0, sword_y=0.5),
    ]


def fall_frames() -> list[Pose]:
    """Falling: legs hang apart and the cape flares up, fluttering."""
    frames = []
    for i in range(3):
        flutter = math.sin(2 * math.pi * i / 3)
        frames.append(Pose(body_y=-2, lean=2, head_y=1.0, back_foot=(-8, -2), front_foot=(7, -4),
                           cape_sway=-4 + 1.5 * flutter, cape_lift=7 + 2.0 * flutter,
                           sword_angle=-2 + flutter, sword_y=-1.5))
    return frames


def land_frames() -> list[Pose]:
    """Landing: a deep squash that springs back."""
    return [
        Pose(squash=0.86, body_y=4, lean=4, back_foot=(-9, 0), front_foot=(9, 0), head_y=2,
             cape_sway=-1, cape_lift=4, sword_angle=-5, sword_y=4),
        Pose(squash=0.94, body_y=2, lean=2, back_foot=(-8, 0), front_foot=(8, 0), head_y=1,
             cape_sway=-1, cape_lift=1, sword_angle=-2, sword_y=2),
        Pose(squash=0.99, body_y=0.5, back_foot=(-7, 0), front_foot=(7, 0), sword_y=0.5),
    ]


ANIMATIONS = {
    "idle": idle_frames,
    "run": run_frames,
    "jump": jump_frames,
    "fall": fall_frames,
    "land": land_frames,
}


def render(pose: Pose) -> cairo.ImageSurface:
    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, FRAME_SIZE, FRAME_SIZE)
    ctx = cairo.Context(surface)
    ctx.set_antialias(cairo.ANTIALIAS_BEST)
    ctx.set_line_join(cairo.LINE_JOIN_ROUND)
    ctx.translate(*PIVOT)
    draw_pablo(ctx, pose)
    surface.flush()
    return surface


def write_sheet(path: Path, animations: dict[str, list[Pose]], scale: int = 2) -> None:
    """A preview of every frame on a backdrop like the game's, for checking poses."""
    columns = max(len(frames) for frames in animations.values())
    sheet = cairo.ImageSurface(cairo.FORMAT_ARGB32, columns * FRAME_SIZE * scale,
                               len(animations) * FRAME_SIZE * scale)
    ctx = cairo.Context(sheet)
    ctx.set_source_rgb(0.13, 0.20, 0.17)
    ctx.paint()
    for row, frames in enumerate(animations.values()):
        for column, pose in enumerate(frames):
            ctx.save()
            ctx.scale(scale, scale)
            ctx.translate(column * FRAME_SIZE, row * FRAME_SIZE)
            ctx.set_source_rgba(1, 1, 1, 0.08)
            ctx.rectangle(0, PIVOT[1], FRAME_SIZE, 1)
            ctx.fill()
            ctx.set_source_surface(render(pose), 0, 0)
            ctx.paint()
            ctx.restore()
    sheet.write_to_png(str(path))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--only", help="comma-separated animations to generate")
    parser.add_argument("--sheet", type=Path, help="also write a preview of all frames here")
    args = parser.parse_args()

    names = args.only.split(",") if args.only else list(ANIMATIONS)
    animations = {name: ANIMATIONS[name]() for name in names}
    for name, frames in animations.items():
        folder = OUTPUT / name
        folder.mkdir(parents=True, exist_ok=True)
        for old in folder.glob("*.png"):
            old.unlink()
        for index, pose in enumerate(frames, start=1):
            render(pose).write_to_png(str(folder / f"{index:02}.png"))
        print(f"{name}: {len(frames)} frames -> {folder}")
    if args.sheet:
        write_sheet(args.sheet, animations)
        print(f"preview -> {args.sheet}")


if __name__ == "__main__":
    main()
