#!/usr/bin/env python3
"""Cuts the frames of Petrovych, the hare at the end of the game, and of his cabbage out of
three sheets drawn on white, 8 columns wide, with thin grey lines between the cells.

    petrovych_sheet.jpg (c)
        1  idle (1-4), lifting the club over his head (5-8)
        2  leaping and smashing it into the ground (1-4), back onto his shoulder (5-7),
           without the club (8)
        3  in a rage, eyes red, smoking (1-4); lifting the club with both hands (5-8)
        4  smashing it down in a rage (1-4), clawing the air (5-6), roaring (7-8)
    petrovych_rage_sheet.jpg (r)
        1  in a rage with the club on the ground (1-4), clawing (5-6), roaring (7-8)
        2  smashing twice (1-8)
        3  swinging the club around (1-8)
        4  throwing a cabbage (1-5, 7); the cabbage alone (6, 8)
        5  hit (1-2), falling and burning to ash (3-8)
    cabbage_sheet.jpg
        1  a cabbage turning in the air
        2  a cabbage thrown in a rage, with thorns
        3  a cabbage bursting into leaves

Writes art/petrovych/<animation>/<frame>.png and art/cabbage/<animation>/<frame>.png. Speeds,
holds, loops and pivots are in the sprite.json files next to them, which this script does not
change.

The cells of a sheet do not keep the hare in the same place, so every frame of Petrovych is
moved until the heel of his back foot, the left one, stands on the same point of the frame:
he faces right and steps forward with the right foot. Where the club, dust or splinters lie
next to his feet, the foot is searched for only in a part of the cell. When he is in the air
or lying on the ground, the point is given by hand.

Every cell is cut out WORK times larger, so the edges are found precisely, scaled to SCALE
times the size of the cell and sharpened, because the sheets are smaller than the frames.

Needs OpenCV and NumPy:  pip install opencv-python-headless numpy

Usage:
    python3 tools/art/cut_petrovych.py
    python3 tools/pack_sprites.py
"""

from __future__ import annotations

from pathlib import Path

import cv2
import numpy as np

HERE = Path(__file__).parent
ART = Path(__file__).resolve().parents[2] / "art"
WORK = 4
COLUMNS = 8
SCALE = {"petrovych": 2.0, "cabbage": 0.6}
SHARPEN = 0.7

# name: (file, rows)
SHEETS = {
    "c": ("petrovych_sheet.jpg", 4),
    "r": ("petrovych_rage_sheet.jpg", 5),
    "cabbage": ("cabbage_sheet.jpg", 3),
}

Cell = tuple[str, int, int]  # sheet, row, column; counting from 1


def cells(sheet: str, row: int, *columns: int) -> list[Cell]:
    return [(sheet, row, column) for column in columns]


ANIMATIONS: dict[str, dict[str, list[Cell]]] = {
    "petrovych": {
        "idle": cells("c", 1, 1, 2, 3, 4, 3, 2),
        "attack": cells("c", 1, 5, 6, 7, 8) + cells("c", 2, 1, 2, 3, 4, 5, 6, 7),
        "rage_idle": cells("c", 3, 1, 2, 3, 4, 3, 2),
        "rage_slam": cells("c", 3, 5, 6, 7, 8) + cells("c", 4, 1, 2, 3, 4),
        "rage_double": cells("r", 2, 1, 2, 3, 4, 5, 6, 7, 8),
        "rage_swing": cells("r", 3, 1, 2, 3, 4, 5, 6, 7),
        "rage_throw": cells("r", 4, 1, 2, 3, 4, 5, 7),
        "claw": cells("r", 1, 5, 6),
        "roar": cells("r", 1, 7, 8),
        "hurt": cells("r", 5, 1, 2),
        "death": cells("r", 5, 3, 4, 5, 6, 7, 8),
    },
    "cabbage": {
        "spin": cells("cabbage", 1, *range(1, 9)),
        "thorny": cells("cabbage", 2, *range(1, 9)),
        "burst": cells("cabbage", 3, *range(1, 9)),
    },
}

# Columns of a cell, in its pixels, where his back foot is searched for
FOOT_SEARCH: dict[Cell, tuple[int, int]] = {
    **{("c", 2, c): (0, 62) for c in (2, 3, 4)},
    **{("c", 4, c): (0, 35) for c in (1, 2, 3, 4)},
    ("c", 4, 5): (0, 50),
    **{("r", 1, c): (0, 60) for c in (1, 2, 3, 4, 5)},
    **{("r", 2, c): (0, 60) for c in (3, 6, 7)},
    ("r", 3, 6): (40, 100),
    ("r", 3, 7): (38, 100),
}
# Cells that show the hare smaller than the others, mostly those with the club held high, and
# how much larger they are cut, around the heel of his back foot so that he stays on the ground.
# Measured by the size of his head against the cells of him standing.
CELL_SCALE: dict[Cell, float] = {
    **{cell: 1.15 for cell in cells("c", 3, 5, 6, 7, 8)},
    **{cell: 1.15 for cell in cells("r", 2, 1, 2, 4, 5)},
    **{cell: 1.15 for cell in cells("r", 3, *range(1, 8))},
    **{cell: 1.12 for cell in cells("r", 4, 1, 2, 3, 4, 5, 7)},
}
# Cells where only the ground is given, in the pixels of the cell: he leaps over the ground
# where the club hits it
GROUND = {("c", 2, c): 167 for c in (1, 2, 3, 4)}
# Cells that take the point of another cell: he falls where he was hit
SAME_POINT_AS = {("r", 5, c): ("r", 5, 2) for c in range(3, 9)}

# Cells with smoke, which becomes half-transparent black instead of solid grey
SMOKY = {
    *cells("c", 3, 2, 3, 4),
    *cells("c", 4, 5, 6, 7, 8),
    *cells("r", 1, 3, 5, 6, 7, 8),
    *cells("r", 5, 3, 4, 5, 6, 7, 8),
}

# Where the heel of the back foot stands in a frame of Petrovych, in pixels of the sheets.
# The pivot in sprite.json is HEEL_TO_CENTER to the right of it, below the middle of his body.
HEEL = (150, 210)
HEEL_TO_CENTER = 40
CANVAS = (370, 270)

Image = np.ndarray


def disk(radius: int) -> Image:
    return cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * radius + 1, 2 * radius + 1))


def grid_lines(sheet: Image, axis: int, count: int) -> list[int]:
    """Positions of the cell borders along an axis: the edges of the sheet and the grey lines
    between the cells. Lines drawn along the edges of the sheet are skipped."""
    size = sheet.shape[1 - axis]
    darkness = sheet.min(2).astype(np.float32)
    saturation = (sheet.max(2) - sheet.min(2)).astype(np.float32)
    grey = ((darkness > 150) & (darkness < 238) & (saturation < 14)).mean(axis=axis)
    found = [i for i, share in enumerate(grey) if share > 0.6 and 3 <= i < size - 3]
    lines: list[list[int]] = []
    for i in found:
        if lines and i - lines[-1][-1] <= 2:
            lines[-1].append(i)
        else:
            lines.append([i])
    if len(lines) != count - 1:
        raise SystemExit(f"expected {count - 1} grid lines, found {len(lines)}")
    return [0] + [round(sum(line) / len(line)) for line in lines] + [size]


def regions(mask: Image):
    count, labels, stats, _ = cv2.connectedComponentsWithStats(mask.astype(np.uint8), connectivity=4)
    for i in range(1, count):
        yield labels == i, stats[i]


def back_heel(cell: Image, search: tuple[int, int] | None) -> tuple[int, int]:
    """The lowest row of the drawing and the leftmost column of it in the rows just above,
    which is the heel of his back foot. Only the outlined drawing counts, not the light dust
    and specks around it."""
    darkness = cell.min(2).astype(int)
    drawn = ((darkness < 200) | (cell.max(2) - darkness > 40)).astype(np.uint8)
    if search:
        drawn[:, : search[0]] = 0
        drawn[:, search[1] :] = 0
    count, labels, stats, _ = cv2.connectedComponentsWithStats(drawn, connectivity=8)
    large = np.isin(labels, [i for i in range(1, count) if stats[i, 4] >= 40])
    ground = np.flatnonzero(large.sum(1) >= 3)[-1]
    heel = np.flatnonzero(large[ground - 6 : ground + 1].any(0))[0]
    return int(heel), int(ground)


def cut(cell: Image, smoky: bool) -> Image:
    """Removes the white around a drawing. Returns premultiplied RGBA from 0 to 1.

    Only the paper is pure white; his chest and the light parts of the cabbage are darker. So
    the white that touches the border goes, and so does any white area enclosed by the drawing
    that is larger than an eye or a tooth, such as the gap between his arm and his body. The
    edge is a blend of the outline and white, so its pixels get the color of the darkest
    outline nearby and the transparency of the blend.
    """
    image = cv2.resize(cell.astype(np.float32), None, fx=WORK, fy=WORK,
                       interpolation=cv2.INTER_CUBIC).clip(0, 255)
    darkness = image.min(2)
    white = (darkness >= 238) & (image.max(2) - darkness < 14)
    background = np.zeros(darkness.shape, bool)
    for region, (x, y, width, height, area) in regions(white):
        touches_edge = x == 0 or y == 0 or x + width >= image.shape[1] or y + height >= image.shape[0]
        if touches_edge or area > 60 * WORK * WORK:
            background |= region

    lowest = cv2.erode(darkness, disk(5))
    near_background = cv2.dilate(background.astype(np.uint8), disk(6)) > 0
    alpha = np.ones_like(darkness)
    alpha[background] = 0
    edge = near_background & ~background
    alpha[edge] = np.clip((245 - darkness[edge]) / np.maximum(245 - lowest[edge], 12), 0, 1)
    color = image.copy()
    dark_color = cv2.erode(image, disk(5))
    color[edge] = np.where(alpha[edge][:, None] < 0.999, dark_color[edge], color[edge])

    if smoky:
        grey = (image.max(2) - image.min(2) < 16) & (darkness > 70) & ~background
        grey = cv2.morphologyEx(grey.astype(np.uint8), cv2.MORPH_OPEN, disk(2)) > 0
        alpha[grey] = np.clip((245 - darkness[grey]) / 245, 0, 1) * 0.9
        color[grey] = 20

    # Specks left from the compression of the picture
    for region, (*_, area) in regions((alpha > 0.05).astype(np.uint8)):
        if area < 10 * WORK * WORK and darkness[region].min() > 150:
            alpha[region] = 0
    alpha[alpha < 0.04] = 0
    return np.dstack([color / 255 * alpha[..., None], alpha]).astype(np.float32)


def place(frame: Image, heel: tuple[float, float]) -> Image:
    """Puts a cut cell on the canvas so that its heel lands on HEEL."""
    canvas = np.zeros((CANVAS[1] * WORK, CANVAS[0] * WORK, 4), np.float32)
    left = round((HEEL[0] - heel[0]) * WORK)
    top = round((HEEL[1] - heel[1]) * WORK)
    height, width = frame.shape[:2]
    x0, y0 = max(left, 0), max(top, 0)
    x1, y1 = min(left + width, canvas.shape[1]), min(top + height, canvas.shape[0])
    if x1 - x0 < width or y1 - y0 < height:
        raise SystemExit("a frame does not fit on the canvas; make CANVAS larger")
    canvas[y0:y1, x0:x1] = frame[y0 - top : y1 - top, x0 - left : x1 - left]
    return canvas


def save(folder: Path, frames: list[Image], scale: float) -> None:
    """Scales premultiplied frames down from WORK to the final size and sharpens them: the
    difference to a blurred copy is added, which brings back the lines the scaling softened."""
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("*.png"):
        old.unlink()
    for number, frame in enumerate(frames, 1):
        size = (round(frame.shape[1] / WORK * scale), round(frame.shape[0] / WORK * scale))
        small = cv2.resize(frame, size, interpolation=cv2.INTER_AREA)
        blurred = cv2.GaussianBlur(small, (0, 0), 1.0)
        small = small + SHARPEN * (small - blurred)
        alpha = np.clip(small[..., 3], 0, 1)
        alpha[alpha < 0.02] = 0
        color = np.where(alpha[..., None] > 0, small[..., :3] / np.maximum(alpha[..., None], 1e-4), 0)
        pixels = np.dstack([np.clip(color, 0, 1)[..., ::-1], alpha])
        cv2.imwrite(str(folder / f"{number:02}.png"), np.round(pixels * 255).astype(np.uint8))


def main() -> None:
    grids: dict[str, tuple[Image, list[int], list[int]]] = {}
    for name, (file, rows) in SHEETS.items():
        sheet = cv2.cvtColor(cv2.imread(str(HERE / file)), cv2.COLOR_BGR2RGB)
        grids[name] = (sheet, grid_lines(sheet, 0, COLUMNS), grid_lines(sheet, 1, rows))

    def piece(cell: Cell) -> Image:
        # The grey lines and a pixel next to them are left out
        sheet, xs, ys = grids[cell[0]]
        row, column = cell[1], cell[2]
        return sheet[ys[row - 1] + 2 : ys[row] - 1, xs[column - 1] + 2 : xs[column] - 1]

    def heel(cell: Cell) -> tuple[int, int]:
        cell = SAME_POINT_AS.get(cell, cell)
        x, ground = back_heel(piece(cell), FOOT_SEARCH.get(cell))
        return x, GROUND.get(cell, ground)

    border = 3
    for sprite, animations in ANIMATIONS.items():
        for animation, frames in animations.items():
            images = []
            for cell in frames:
                padded = cv2.copyMakeBorder(piece(cell), border, border, border, border,
                                            cv2.BORDER_CONSTANT, value=(255, 255, 255))
                image = cut(padded, cell in SMOKY)
                if sprite == "petrovych":
                    x, ground = heel(cell)
                    factor = CELL_SCALE.get(cell, 1.0)
                    if factor != 1.0:
                        image = cv2.resize(image, None, fx=factor, fy=factor,
                                           interpolation=cv2.INTER_CUBIC).clip(0, 1)
                    image = place(image, ((x + border) * factor, (ground + border) * factor))
                images.append(image)
            # Cells of a row differ by a pixel; the cabbage is cut to the smallest of them
            height = min(image.shape[0] for image in images)
            width = min(image.shape[1] for image in images)
            save(ART / sprite / animation, [image[:height, :width] for image in images], SCALE[sprite])
            print(f"{sprite} {animation}: {len(images)} frames", flush=True)


if __name__ == "__main__":
    main()
