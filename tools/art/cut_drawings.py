#!/usr/bin/env python3
"""Cuts animations of Pablo out of sheets of drawings on grey.

Every sheet in tools/art/ listed in SHEETS shows the frames of one or more animations as
drawings on flat grey, row by row, left to right. They become frames of art/pablo/:

pablo_spin_sheet.jpg, the spin in the air, twelve drawings: Pablo winds up the hammer (1-4),
spins in a ball (5-8) and unrolls with the hammer on his shoulder (9-12).

    spin_start   frames 1-4
    spin         frames 5-8, looped
    spin_end     frames 9-12

pablo_whirl_sheet.jpg, the charged attack on the ground, ten drawings: Pablo stands and
swings the hammer once around himself.

    whirl        frames 1-10, looped

pablo_gun_draw_sheet.jpg, six drawings: Pablo takes the gun off his back and aims it.

    gun_draw     frames 1-6
    gun_away     frames 6-1, putting it back

pablo_gun_fire_sheet.jpg, eight drawings: Pablo aims (1), fires (2-4) and settles while the
barrel smokes (5-8).

    gun_idle     frame 1
    gun_fire     frames 2-8

The grey is taken out by unmixing: every pixel is the drawing laid over the grey with some
opacity, so motion blur, swooshes, flames and smoke keep their soft, half-transparent edges.
The drawings are scaled to the size of the other frames of Pablo, by the size of his mask,
and placed on a canvas with his feet at the pivot that sprite.json gives the animation.

Needs NumPy, SciPy and Pillow:  pip install numpy scipy pillow

Usage:
    python3 tools/art/cut_drawings.py                write the frames of every sheet
    python3 tools/art/cut_drawings.py --only whirl   only the sheet with this animation
    python3 tools/pack_sprites.py                    then pack them for the game
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

HERE = Path(__file__).parent
ART = Path(__file__).resolve().parents[2] / "art" / "pablo"

# The canvas and pivot of Pablo's frames in sprite.json
CANVAS = (360, 255)
PIVOT = (165, 210)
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


@dataclass
class Sheet:
    file: str
    count: int
    # Animation name and the drawings it shows, counted from 0, in the order they play
    animations: dict[str, list[int]]
    # Area of the mask in the drawings, in pixels of the sheet
    mask_area: float
    # How the drawings are told apart: "blobs" when there is grey all around each one,
    # "masks" when they come close to each other, by the mask that each one has
    split: str = "blobs"
    # How a drawing is placed: "ball" for the spin, "mask" for the whirl (the mask where it is
    # when he stands), "shadow" for drawings that stand on a dark shadow (its middle on the
    # pivot, so a body that leans back is seen to lean back)
    place: str = "mask"
    # For "ball": how much of each drawing is placed like the ball rather than by the mask
    ball_weights: tuple[float, ...] = ()
    canvas: tuple[int, int] = CANVAS
    pivot: tuple[int, int] = PIVOT
    # Flames that belong to a drawing although another one is nearer to them: drawing index,
    # counted from 0, and a box (left, top, right, bottom) of the sheet in which every pixel
    # tinted with the colour of fire is that drawing's, whatever the growth gave it to
    flames: list[tuple[int, tuple[int, int, int, int]]] = field(default_factory=list)
    # Boxes, given the same way, in which every drawn pixel is that drawing's
    owned: list[tuple[int, tuple[int, int, int, int]]] = field(default_factory=list)

    @property
    def path(self) -> Path:
        return HERE / self.file

    @property
    def scale(self) -> float:
        """Pixels of the game per pixel of the sheet."""
        return (MASK_AREA / self.mask_area) ** 0.5


# Canvas of the gun's frames: the flame of a shot and the smoke after it reach far ahead and
# above him. sprite.json gives these animations this pivot.
GUN_CANVAS = (480, 290)
GUN_PIVOT = (200, 250)

SHEETS = [
    # The two drawings on each side of the ball move between the place of the jump and the
    # place of the ball
    Sheet("pablo_spin_sheet.jpg", 12,
          {"spin_start": [0, 1, 2, 3], "spin": [4, 5, 6, 7], "spin_end": [8, 9, 10, 11]},
          mask_area=21500, place="ball",
          ball_weights=(0, 0, 1 / 3, 2 / 3, 1, 1, 1, 1, 2 / 3, 1 / 3, 0, 0)),
    Sheet("pablo_whirl_sheet.jpg", 10, {"whirl": list(range(10))}, mask_area=12700),
    Sheet("pablo_gun_draw_sheet.jpg", 6,
          {"gun_draw": [0, 1, 2, 3, 4, 5], "gun_away": [5, 4, 3, 2, 1, 0]},
          mask_area=16500, split="masks", place="shadow", canvas=GUN_CANVAS, pivot=GUN_PIVOT),
    Sheet("pablo_gun_fire_sheet.jpg", 8,
          {"gun_idle": [0], "gun_fire": [1, 2, 3, 4, 5, 6, 7]},
          mask_area=18400, split="masks", place="shadow", canvas=GUN_CANVAS, pivot=GUN_PIVOT,
          # The flame of the third drawing reaches almost to the fourth: under its tip are the
          # cloak and the stock of the fourth
          flames=[(2, (1450, 80, 2040, 660)), (2, (2040, 80, 2220, 420))],
          # Its white heart is pale and greenish like a mask, so is not told by its colour
          owned=[(2, (1450, 80, 1990, 660))]),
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
# A drawing found by its mask takes the grey this far around its parts, for their soft edges
MARGIN = 16


def _background(image: np.ndarray) -> np.ndarray:
    """The grey behind the drawings: the median of the sheet's border, as one colour."""
    border = np.concatenate([image[:8].reshape(-1, 3), image[-8:].reshape(-1, 3),
                             image[:, :8].reshape(-1, 3), image[:, -8:].reshape(-1, 3)])
    return np.median(border, axis=0)


def _in_reading_order(centres: list[tuple[float, float]], row_gap: float) -> list[int]:
    """Indices of points sorted row by row, left to right. A point more than row_gap below the
    first of a row starts the next row."""
    by_height = sorted(range(len(centres)), key=lambda i: centres[i][1])
    rows: list[list[int]] = []
    for i in by_height:
        if rows and centres[i][1] - centres[rows[-1][0]][1] <= row_gap:
            rows[-1].append(i)
        else:
            rows.append([i])
    return [i for row in rows for i in sorted(row, key=lambda i: centres[i][0])]


def _find_by_blobs(image: np.ndarray, grey: np.ndarray, sheet: Sheet) -> list[np.ndarray]:
    """Where each drawing is, as a mask of the sheet, in reading order: a blob of everything
    that is not grey, with some grey around it, and never a neighbouring drawing that comes
    close."""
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
        raise SystemExit(f"{sheet.file}: found {len(drawings)} drawings instead of "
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


def _grow(owner: np.ndarray, allowed: np.ndarray) -> None:
    """Grows the labelled areas of owner (0 is unlabelled) into the allowed pixels, all at the
    same pace, one pixel a step, so that each pixel goes to the area it is nearest to by way
    of allowed pixels."""
    while True:
        grown = ndimage.grey_dilation(owner, size=3)
        new = (owner == 0) & allowed & (grown > 0)
        if not new.any():
            return
        owner[new] = grown[new]


def _find_by_masks(image: np.ndarray, grey: np.ndarray, sheet: Sheet) -> list[np.ndarray]:
    """Where each drawing is, as a mask of the sheet, in reading order, for drawings that come
    too close to each other to be told apart by the grey between them. Each drawing has one
    pale mask, from which it grows: through its solid parts first, then through faint ones
    such as smoke; loose pieces, such as a cartridge, go to the nearest drawing. So a part
    belongs to the drawing it is drawn with, also where it touches another drawing. Pieces at
    the edge of the sheet are noise."""
    red, green, blue = image[..., 0], image[..., 1], image[..., 2]
    pale = (image.min(2) > 185) & (green >= red - 3) & (green >= blue - 3)
    pale = ndimage.binary_opening(pale, iterations=2)
    labels, count = ndimage.label(pale)
    sizes = ndimage.sum(pale, labels, range(1, count + 1))
    # The largest pale areas are the masks; smaller ones are the white heart of a flame
    largest = np.argsort(-sizes)[: sheet.count] + 1
    centres = [ndimage.center_of_mass(labels == index)[::-1] for index in largest]
    seeds = [labels == largest[i] for i in _in_reading_order(centres, row_gap=300)]

    distance = np.abs(image - grey).max(2)
    found = ndimage.binary_closing(distance > FIND_THRESHOLD, iterations=2)
    pieces, count = ndimage.label(found)
    edge = np.unique(np.concatenate([pieces[0], pieces[-1], pieces[:, 0], pieces[:, -1]]))
    found &= ~np.isin(pieces, edge[edge != 0])

    # Grown on a grid of half the size, which is fine enough for where one drawing ends and the
    # next begins, and four times faster
    step = 2
    owner = np.zeros(found[::step, ::step].shape, np.int16)
    for i, seed in enumerate(seeds):
        owner[seed[::step, ::step]] = i + 1
    # First through what is clearly drawn: outlines, colours, flames. Pale grey smoke comes
    # second, so that the smoke of one drawing cannot carry it into the flame of the next.
    difference = image - grey
    chroma = np.abs(difference - difference.mean(2, keepdims=True)).max(2)
    is_smoke = (difference.mean(2) > 0) & (chroma < FULL_GAIN_CHROMA)
    solid = ndimage.binary_closing((distance > SOLID_DISTANCE) & ~is_smoke, iterations=2)
    for allowed in (solid[::step, ::step], found[::step, ::step]):
        _grow(owner, allowed)
    owner = np.kron(owner, np.ones((step, step), np.int16))[: found.shape[0], : found.shape[1]]
    owner[~found] = 0
    is_fire = found & (red > 140) & (red - blue > 40)
    for boxes, claimed in ((sheet.flames, is_fire), (sheet.owned, found)):
        for i, (left, top, right, bottom) in boxes:
            box = np.s_[top:bottom, left:right]
            owner[box][claimed[box]] = i + 1

    # Pieces that no growth reached, such as a cartridge or a puff of smoke in the air, go
    # whole to the drawing whose mask is nearest
    coarse = 4
    to_seed = np.stack([ndimage.distance_transform_edt(~seed[::coarse, ::coarse])
                        for seed in seeds])
    loose, count = ndimage.label(found & (owner == 0))
    for index, box in enumerate(ndimage.find_objects(loose), start=1):
        piece = loose[box] == index
        rows, columns = np.nonzero(piece)
        near = to_seed[:, (rows + box[0].start) // coarse, (columns + box[1].start) // coarse]
        owner[box][piece] = int(np.argmin(near.min(1))) + 1

    # Each drawing also takes the grey around its pieces, up to the margin or to the grey that
    # is nearer to another drawing
    near, (near_rows, near_columns) = ndimage.distance_transform_edt(
        owner == 0, return_indices=True)
    nearest_owner = owner[near_rows, near_columns]
    return [(nearest_owner == i + 1) & (near <= MARGIN) for i in range(len(seeds))]


def _cut_out(crop: np.ndarray, grey: np.ndarray, has_shadow: bool) -> np.ndarray:
    """Turns a crop of the sheet into premultiplied RGBA in 0..1 without the grey. has_shadow:
    the drawing stands on a dark shadow."""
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
    darkening = -difference.mean(2)
    for index, box in enumerate(ndimage.find_objects(holes), start=1):
        hole = holes[box] == index
        # Or the grey darkened by the shadow that he stands on, between his legs at the bottom
        # of the drawing; higher up, dark grey is the metal of the gun
        is_shadow = (has_shadow and box[0].stop > 0.85 * crop.shape[0]
                     and 0 < np.median(darkening[box][hole]) < 2 * SHADOW
                     and np.median(chroma[box][hole]) < FULL_GAIN_CHROMA / 2)
        if np.median(distance[box][hole]) < HOLE_DISTANCE or is_shadow:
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


def _shadow_centre(rgba: np.ndarray) -> tuple[float, float]:
    """Middle of the dark shadow he stands on: the widest row of dark pixels near the bottom
    of the drawing, which is the middle line of the flat ellipse, and the middle of that row.
    His feet are inside the ellipse, so they do not make it wider."""
    alpha = rgba[..., 3]
    color = rgba[..., :3] / np.maximum(alpha, 1e-3)[..., None]
    dark = (alpha > 0.8) & (color.max(2) < 0.2)
    widths = dark.sum(1)
    wide = np.flatnonzero(widths > 0.5 * widths.max())
    bottom = wide.max()
    band = slice(max(bottom - 40, 0), bottom + 1)
    row = band.start + int(np.argmax(widths[band]))
    columns = np.flatnonzero(dark[row])
    return float(columns.min() + columns.max()) / 2, float(row)


def _place(rgba: np.ndarray, sheet: Sheet, index: int) -> Image.Image:
    """Scales a cut-out drawing and places it on the canvas of its sheet, as its sheet says."""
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
    if sheet.place == "shadow":
        ground = _shadow_centre(rgba)
        corner = [sheet.pivot[i] - ground[i] * scale for i in range(2)]
    elif sheet.place == "mask":
        mask = _mask_centre(rgba)
        corner = [STANDING_MASK[i] - mask[i] * scale for i in range(2)]
    else:
        mask, mass = _mask_centre(rgba), _mass_centre(rgba)
        weight = sheet.ball_weights[index]
        corner = [(1 - weight) * (JUMP_MASK[i] - mask[i] * scale)
                  + weight * (BALL_CENTRE[i] - mass[i] * scale) for i in range(2)]
    left, top = round(corner[0]), round(corner[1])

    canvas = np.zeros((sheet.canvas[1], sheet.canvas[0], 4), np.float32)
    x0, y0 = max(left, 0), max(top, 0)
    x1, y1 = min(left + size[0], sheet.canvas[0]), min(top + size[1], sheet.canvas[1])
    if x1 - x0 < size[0] or y1 - y0 < size[1]:
        raise SystemExit(f"{sheet.file}: drawing {index + 1} does not fit on the canvas")
    canvas[y0:y1, x0:x1] = small[y0 - top : y1 - top, x0 - left : x1 - left]
    alpha = canvas[..., 3:4]
    color = np.where(alpha > 0, canvas[..., :3] / np.maximum(alpha, 1e-6), 0)
    rgba8 = np.clip(np.dstack([color, alpha]) * 255, 0, 255)
    return Image.fromarray(np.round(rgba8).astype(np.uint8), "RGBA")


def _cut_sheet(sheet: Sheet) -> None:
    image = np.asarray(Image.open(sheet.path).convert("RGB")).astype(np.float32)
    grey = _background(image)
    find = _find_by_masks if sheet.split == "masks" else _find_by_blobs
    drawings = []
    for area in find(image, grey, sheet):
        rows, columns = np.nonzero(area)
        box = np.s_[rows.min() : rows.max() + 1, columns.min() : columns.max() + 1]
        rgba = _cut_out(image[box], grey, has_shadow=sheet.place == "shadow")
        rgba[~area[box]] = 0
        drawings.append(rgba)

    frames = {index: _place(drawings[index], sheet, index)
              for indices in sheet.animations.values() for index in indices}
    for name, indices in sheet.animations.items():
        folder = ART / name
        folder.mkdir(parents=True, exist_ok=True)
        for old in folder.glob("*.png"):
            old.unlink()
        for number, index in enumerate(indices, start=1):
            frames[index].save(folder / f"{number:02}.png")
        print(f"{name}: {len(indices)} frames")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--only", help="comma-separated animations, such as whirl: only the "
                                       "sheets that have them are cut")
    arguments = parser.parse_args()
    only = set(arguments.only.split(",")) if arguments.only else None
    for sheet in SHEETS:
        if only is None or only & sheet.animations.keys():
            _cut_sheet(sheet)


if __name__ == "__main__":
    main()
