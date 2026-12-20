#!/usr/bin/env python3
"""Cuts the spins of Pablo's hammer out of drawings on grey.

pablo_spin_sheet.jpg shows the spin in the air in twelve drawings, in two rows: Pablo winds
up the hammer (1-4), spins in a ball (5-8) and unrolls with the hammer on his shoulder (9-12).
They become three animations of art/pablo/, which the game plays one after the other:

    spin_start   frames 1-4
    spin         frames 5-8, looped
    spin_end     frames 9-12

pablo_whirl_sheet.jpg shows the charged attack on the ground in ten drawings, in two rows:
Pablo stands and swings the hammer once around himself. They become one looped animation:

    whirl        frames 1-10

The grey is taken out by unmixing: every pixel is the drawing laid over the grey with some
opacity, so the motion blur and the faint swoosh lines keep their soft, half-transparent
edges. The drawings are scaled to the size of the other frames of Pablo and placed on the
same 360x255 canvas with his feet at the pivot of sprite.json.

Needs NumPy, SciPy and Pillow:  pip install numpy scipy pillow

Usage:
    python3 tools/art/cut_spin.py                write the frames of both sheets
    python3 tools/art/cut_spin.py --only whirl   only the sheet with this animation
    python3 tools/pack_sprites.py      then pack them for the game
"""

from __future__ import annotations

import argparse
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

HERE = Path(__file__).parent
ART = Path(__file__).resolve().parents[2] / "art" / "pablo"

CANVAS = (360, 255)
# The area of the mask in the frames of the jump and of standing, to which the drawings are
# scaled
MASK_AREA = 2150
# Where the middle of the mask is in the frames of the jump at its top, which the first two
# and last two drawings of the spin show, so it starts and ends without a jump in the picture
JUMP_MASK = (176.0, 108.0)
# Where the middle of the ball goes: the middle of his collider, a little higher, so the ball
# touches the ground where his feet would. The game's hitbox of the spin is measured from this.
BALL_CENTRE = (167.0, 158.0)
# Where the middle of the mask is when he stands, as in "idle"; the feet in the drawings of
# the whirl are as far below it as in the frames of standing
STANDING_MASK = (165.0, 110.0)


class Sheet:
    def __init__(self, file: str, count: int, animations: dict[str, range],
                 mask_area: float, ball_weights: tuple[float, ...] | None = None):
        self.path = HERE / file
        self.count = count
        self.animations = animations
        # Pixels of the game per pixel of the sheet, from the area of the mask in both
        self.scale = (MASK_AREA / mask_area) ** 0.5
        # How much of each drawing is placed like the ball rather than by the mask; None:
        # every drawing by the mask, standing
        self.ball_weights = ball_weights


SHEETS = [
    # The two drawings on each side of the ball move between the place of the jump and the
    # place of the ball
    Sheet("pablo_spin_sheet.jpg", 12,
          {"spin_start": range(0, 4), "spin": range(4, 8), "spin_end": range(8, 12)},
          mask_area=21500, ball_weights=(0, 0, 1 / 3, 2 / 3, 1, 1, 1, 1, 2 / 3, 1 / 3, 0, 0)),
    Sheet("pablo_whirl_sheet.jpg", 10, {"whirl": range(0, 10)}, mask_area=12700),
]

# How much a pixel must differ from the grey to count as part of a drawing when finding them
FIND_THRESHOLD = 25
# The sheet has a soft shadow around every drawing, darker than the grey by up to about this
# much, and a little noise; differences up to these are the grey
SHADOW = 24
NOISE = 10
# Opacity found by unmixing is a lower bound (a dark green half over grey looks like a quarter
# of black); this factor brings the soft edges of coloured parts back to their real opacity.
# Grey pixels are the black outline or the white swooshes over the grey, for which the lower
# bound is right, so the factor grows from 1 with the colourfulness of the difference.
ALPHA_GAIN = 1.8
FULL_GAIN_CHROMA = 20
# Pixels this far from the grey are fully opaque
SOLID_DISTANCE = 45
# An area enclosed by opaque parts is opaque too if it differs from the grey this much; less is
# grey seen through a gap, or a faint swoosh
HOLE_DISTANCE = 25
# Opacity below which a pixel is grey noise
MIN_ALPHA = 0.06


def _background(image: np.ndarray) -> np.ndarray:
    """The grey behind the drawings: the median of the sheet's border, as one colour."""
    border = np.concatenate([image[:8].reshape(-1, 3), image[-8:].reshape(-1, 3),
                             image[:, :8].reshape(-1, 3), image[:, -8:].reshape(-1, 3)])
    return np.median(border, axis=0)


def _find_drawings(image: np.ndarray, grey: np.ndarray,
                   sheet: Sheet) -> list[np.ndarray]:
    """Where each drawing is, as a mask of the sheet, row by row, left to right. A mask covers
    the drawing with some grey around it, and never a neighbouring drawing that comes close."""
    step = 8
    small = image[::step, ::step]
    found = np.abs(small - grey).max(2) > FIND_THRESHOLD
    labels, count = ndimage.label(ndimage.binary_closing(found, iterations=3))
    drawings = []
    for index, box in enumerate(ndimage.find_objects(labels), start=1):
        if (labels[box] == index).sum() >= 200:
            rows, columns = box
            drawings.append((index, (rows.start + rows.stop) / 2, columns.start))
    if len(drawings) != sheet.count:
        raise SystemExit(f"{sheet.path.name}: found {len(drawings)} drawings instead of "
                         f"{sheet.count}")
    middle = small.shape[0] / 2
    drawings.sort(key=lambda d: (d[1] > middle, d[2]))
    masks = []
    for index, *_ in drawings:
        others = (labels != 0) & (labels != index)
        near = ndimage.binary_dilation(labels == index, iterations=3) & ~others
        full = np.kron(near, np.ones((step, step), bool))
        masks.append(np.pad(full, ((0, image.shape[0] - full.shape[0]),
                                   (0, image.shape[1] - full.shape[1])))[: image.shape[0],
                                                                       : image.shape[1]])
    return masks


def _cut_out(crop: np.ndarray, grey: np.ndarray) -> np.ndarray:
    """Turns a crop of the sheet into premultiplied RGBA in 0..1 without the grey."""
    difference = crop - grey
    # The least opacity that explains the pixel with a colour between black and white
    darker = np.clip((-difference - SHADOW) / (grey - SHADOW), 0, 1)
    lighter = np.clip((difference - NOISE) / (255 - grey - NOISE), 0, 1)
    alpha = np.maximum(darker, lighter).max(2)
    chroma = np.abs(difference - difference.mean(2, keepdims=True)).max(2)
    gain = 1 + (ALPHA_GAIN - 1) * np.clip(chroma / FULL_GAIN_CHROMA, 0, 1)
    alpha = np.clip(alpha * gain, 0, 1)

    # Areas surrounded by solid parts are solid too, unless they are the grey itself (the
    # gaps between an arm and the hammer)
    distance = np.abs(difference).max(2)
    solid = distance > SOLID_DISTANCE
    filled = ndimage.binary_fill_holes(solid)
    holes, count = ndimage.label(filled & ~solid)
    for index, box in enumerate(ndimage.find_objects(holes), start=1):
        hole = holes[box] == index
        if np.median(distance[box][hole]) < HOLE_DISTANCE:
            filled[box][hole] = False
    # Not the outer pixels: the outline fades from black through dark grey into the grey, and
    # those are unmixed to black, or they would make a pale rim
    solid = ndimage.binary_erosion(filled, iterations=4)
    alpha[solid] = 1
    alpha[alpha < MIN_ALPHA] = 0

    # Specks of noise away from the drawing
    labels, count = ndimage.label(alpha > 0)
    if count:
        sizes = ndimage.sum(alpha > 0, labels, range(1, count + 1))
        alpha[np.isin(labels, np.flatnonzero(sizes < 150) + 1)] = 0

    # The colour that, laid over the grey with this opacity, gives the pixel
    safe = np.maximum(alpha, 1e-3)[..., None]
    color = np.clip(grey + difference / safe, 0, 255) / 255
    return np.dstack([color * alpha[..., None], alpha])


def _mask_centre(rgba: np.ndarray) -> tuple[float, float]:
    """Middle of the pale mask: the largest opaque, pale, slightly green area."""
    alpha = rgba[..., 3]
    color = rgba[..., :3] / np.maximum(alpha, 1e-3)[..., None]
    pale = ((alpha > 0.9) & (color.min(2) > 0.72) & (color[..., 1] >= color[..., 0] - 0.01)
            & (color[..., 1] >= color[..., 2] - 0.01))
    labels, count = ndimage.label(pale)
    sizes = ndimage.sum(pale, labels, range(1, count + 1))
    mask = ndimage.binary_fill_holes(labels == np.argmax(sizes) + 1)
    rows, columns = np.nonzero(mask)
    return float(columns.mean()), float(rows.mean())


def _mass_centre(rgba: np.ndarray) -> tuple[float, float]:
    """Middle of the opaque parts of a drawing, which a spinning body turns around."""
    weight = rgba[..., 3] ** 2
    rows, columns = np.indices(weight.shape)
    total = weight.sum()
    return float((columns * weight).sum() / total), float((rows * weight).sum() / total)


def _place(rgba: np.ndarray, sheet: Sheet, index: int) -> Image.Image:
    """Scales a cut-out drawing and places it on the canvas. A drawing of the whirl has its
    mask where it is when he stands. One of the spin has its mask on the mask of the jump, its
    middle on the middle of the ball, or is between the two by its ball weight."""
    scale = sheet.scale
    height, width = rgba.shape[:2]
    size = (round(width * scale), round(height * scale))
    channels = [Image.fromarray(rgba[..., i].astype(np.float32), "F").resize(
        size, Image.Resampling.LANCZOS) for i in range(4)]
    small = np.dstack([np.asarray(c) for c in channels])
    # Resampling overshoots near sharp edges; a colour may not be brighter than its opacity
    small[..., 3] = np.clip(small[..., 3], 0, 1)
    small[small[..., 3] < 1 / 255] = 0
    small[..., :3] = np.clip(small[..., :3], 0, small[..., 3:4])
    mask, mass = _mask_centre(rgba), _mass_centre(rgba)
    if sheet.ball_weights is None:
        corner = [STANDING_MASK[i] - mask[i] * scale for i in range(2)]
    else:
        weight = sheet.ball_weights[index]
        corner = [(1 - weight) * (JUMP_MASK[i] - mask[i] * scale)
                  + weight * (BALL_CENTRE[i] - mass[i] * scale) for i in range(2)]
    left, top = round(corner[0]), round(corner[1])

    canvas = np.zeros((CANVAS[1], CANVAS[0], 4), np.float32)
    x0, y0 = max(left, 0), max(top, 0)
    x1, y1 = min(left + size[0], CANVAS[0]), min(top + size[1], CANVAS[1])
    if x1 - x0 < size[0] or y1 - y0 < size[1]:
        raise SystemExit(f"{sheet.path.name}: drawing {index + 1} does not fit on the canvas")
    canvas[y0:y1, x0:x1] = small[y0 - top : y1 - top, x0 - left : x1 - left]
    alpha = canvas[..., 3:4]
    color = np.where(alpha > 0, canvas[..., :3] / np.maximum(alpha, 1e-6), 0)
    rgba8 = np.clip(np.dstack([color, alpha]) * 255, 0, 255)
    return Image.fromarray(np.round(rgba8).astype(np.uint8), "RGBA")


def _cut_sheet(sheet: Sheet) -> None:
    image = np.asarray(Image.open(sheet.path).convert("RGB")).astype(np.float32)
    grey = _background(image)
    drawings = []
    for area in _find_drawings(image, grey, sheet):
        rows, columns = np.nonzero(area)
        box = np.s_[rows.min() : rows.max() + 1, columns.min() : columns.max() + 1]
        rgba = _cut_out(image[box], grey)
        rgba[~area[box]] = 0
        drawings.append(rgba)

    for name, indices in sheet.animations.items():
        folder = ART / name
        folder.mkdir(parents=True, exist_ok=True)
        for old in folder.glob("*.png"):
            old.unlink()
        for number, index in enumerate(indices, start=1):
            _place(drawings[index], sheet, index).save(folder / f"{number:02}.png")
        print(f"{name}: {len(indices)} frames")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--only", help="comma-separated animations to write, such as whirl")
    only = set(parser.parse_args().only.split(",")) if parser.parse_args().only else None
    for sheet in SHEETS:
        if only is None or only & sheet.animations.keys():
            _cut_sheet(sheet)


if __name__ == "__main__":
    main()
