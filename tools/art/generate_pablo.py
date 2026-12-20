#!/usr/bin/env python3
"""Draws the animation frames of Pablo and of the hammer impact.

Writes art/pablo/<animation>/<frame>.png and art/impact/strike/<frame>.png. The frames of an
animation that is drawn are replaced, so leave out the ones that were edited by hand (--only).
Speeds and loops are in the sprite.json files, which this script does not change.

The mask, the head of the hammer and the end of the death animation are cut out of
pablo_sheet.jpg; everything else is drawn. Modules next to this one:

    pablo_picture.py    cuts parts out of the picture
    pablo_puppet.py     draws Pablo in a given pose
    pablo_poses.py      the poses of every animation
    pablo_effects.py    dust, speed lines, the trail of the hammer, the impact

Needs OpenCV, NumPy and SciPy:  pip install opencv-python-headless numpy scipy

Usage:
    python3 tools/art/generate_pablo.py                    draw everything
    python3 tools/art/generate_pablo.py --only run,strike  draw only these animations
    python3 tools/pack_sprites.py                          then pack the frames for the game
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path

import cv2
import numpy as np

from pablo_effects import dust, hammer_trail, impact, speed_lines
from pablo_picture import CELL_SIZE, SCALE, Image, cut_out, cut_smoke
from pablo_poses import ANIMATIONS, SWING_TIMES, poses_of
from pablo_puppet import CANVAS, HEIGHT, ORIGIN, WIDTH, draw

ART = Path(__file__).resolve().parents[2] / "art"
PIXELS_PER_UNIT = 1.5  # puts the feet at (165, 210), the pivot in the sprite.json files
IMPACT = "strike"


def _transform(image: Image, scale: tuple[float, float], offset: tuple[float, float]) -> Image:
    matrix = np.float32([[scale[0], 0, offset[0]], [0, scale[1], offset[1]]])
    return cv2.warpAffine(image, matrix, (WIDTH, HEIGHT))


def _death_from_picture(last_pose: Image) -> list[Image]:
    """Pablo lies on the ground, dissolves into smoke, and the smoke rises and fades."""

    def mirrored(cell: Image, x: int) -> Image:
        ground = ORIGIN[1] - (CELL_SIZE[1] - 10)
        return _transform(cell, (-1, 1), ((ORIGIN[0] + x) * SCALE, ground * SCALE))

    def squashed(image: Image, height: float) -> Image:
        width = 1 / math.sqrt(height)
        x, y = ORIGIN[0] * SCALE * (1 - width), ORIGIN[1] * SCALE * (1 - height)
        return _transform(image, (width, height), (x, y))

    def blend(a: Image, b: Image, t: float) -> Image:
        return a * (1 - t) + b * t

    lying = mirrored(cut_out(5, 4), 76)
    dissolving = mirrored(cut_out(5, 5, has_smoke=True), 78)
    smoke = mirrored(cut_smoke(5, 6), 78)
    wisps = mirrored(cut_smoke(5, 7), 78)

    frames = [blend(last_pose, squashed(lying, 0.9), t) for t in (0.35, 0.7)]
    frames += [squashed(lying, height) for height in (0.92, 1.04, 0.98, 1, 1, 1)]
    for before, after in ((lying, dissolving), (dissolving, smoke)):
        frames += [blend(before, after, t) for t in (0.17, 0.33, 0.5, 0.67, 0.83)] + [after]
    for t in (0.2, 0.4, 0.6, 0.8):
        risen = _transform(smoke, (1, 1), (0, -8 * t * SCALE))
        frames.append(blend(risen, wisps, t))
    return frames + [wisps * alpha for alpha in (1, 0.8, 0.6, 0.4, 0.2, 0.07)]


def frames_of(animation: str) -> list[Image]:
    if animation == IMPACT:
        return [impact(i / 16) for i in range(16)]

    poses = poses_of(animation)
    frames = [draw(pose) for pose in poses]
    if animation == "land":
        frames = [dust(frame, i / 11, 2, 1.2, 0.95) for i, frame in enumerate(frames)]
    elif animation == "jump_start":
        for i in range(1, len(frames)):
            frames[i] = dust(frames[i], 0.1 + (i - 1) * 0.12, -4, 0.8, 0.6)
    elif animation.startswith("dash"):
        for i in range(2, 14):
            frames[i] = speed_lines(frames[i], i, min(1, (i - 1) / 3, (14 - i) / 3))
        for i in range(12, len(frames)):
            frames[i] = dust(frames[i], (i - 12) / 9, -2, 1.1, 0.9, right_only=True)
    elif animation.startswith("attack"):
        for i, t in enumerate(SWING_TIMES):
            if 0.30 < t <= 0.43:
                frames[i] = hammer_trail(frames[i], poses[i - 3], poses[i])
    elif animation == "death":
        frames += _death_from_picture(frames[-1])
    return frames


def save(folder: Path, frames: list[Image]) -> None:
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("*.png"):
        old.unlink()
    size = (int(CANVAS[0] * PIXELS_PER_UNIT), int(CANVAS[1] * PIXELS_PER_UNIT))
    for number, frame in enumerate(frames, 1):
        small = cv2.resize(frame, size, interpolation=cv2.INTER_AREA)
        alpha = np.clip(small[..., 3], 0, 1)
        alpha[alpha < 0.02] = 0
        if alpha[0].any() or alpha[:, 0].any() or alpha[:, -1].any():
            raise SystemExit(f"{folder.name}: frame {number} does not fit the canvas")
        color = np.where(
            alpha[..., None] > 0, small[..., :3] / np.maximum(alpha[..., None], 1e-4), 0
        )
        pixels = np.dstack([np.clip(color, 0, 1)[..., ::-1], alpha])
        cv2.imwrite(str(folder / f"{number:02}.png"), np.round(pixels * 255).astype(np.uint8))


def main() -> None:
    names = [*ANIMATIONS, IMPACT]
    parser = argparse.ArgumentParser(description="Draws the animation frames of Pablo.")
    parser.add_argument("--only", help="comma-separated animations: " + ", ".join(names))
    selected = parser.parse_args().only
    selected = selected.split(",") if selected else names
    unknown = [name for name in selected if name not in names]
    if unknown:
        parser.error("unknown animations: " + ", ".join(unknown))

    for name in selected:
        frames = frames_of(name)
        save(ART / ("impact" if name == IMPACT else "pablo") / name, frames)
        print(f"{name}: {len(frames)} frames", flush=True)


if __name__ == "__main__":
    main()
