"""Cuts parts of Pablo out of pablo_sheet.jpg.

The sheet is a grid of drawings on white. Images returned from here are float RGBA arrays with
premultiplied alpha, SCALE times larger than a cell of CELL_SIZE units.
"""

from __future__ import annotations

from pathlib import Path

import cv2
import numpy as np

SHEET = Path(__file__).with_name("pablo_sheet.jpg")
SCALE = 4
CELL_SIZE = (160, 120)
CELL_PIXELS = (336, 252)
CELL_BORDER = (5, 5, 4, 4)  # left, top, right and bottom pixels with the lines of the grid
INK = (0.035, 0.035, 0.042)

Image = np.ndarray
Part = tuple[Image, tuple[float, float]]  # image and the point it is placed and turned by

_sheet: Image | None = None


def disk(radius: int) -> Image:
    return cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * radius + 1, 2 * radius + 1))


def over(below: Image, above: Image) -> Image:
    return above + below * (1 - above[..., 3:4])


def _cell(row: int, column: int) -> Image:
    global _sheet
    if _sheet is None:
        _sheet = cv2.cvtColor(cv2.imread(str(SHEET)), cv2.COLOR_BGR2RGB)
    width, height = CELL_PIXELS
    left, top, right, bottom = CELL_BORDER
    y, x = row * height, column * width
    cell = _sheet[y + top : y + height - bottom, x + left : x + width - right]
    cell = cv2.copyMakeBorder(
        cell, top, bottom, left, right, cv2.BORDER_CONSTANT, value=(255, 255, 255)
    )
    size = (CELL_SIZE[0] * SCALE, CELL_SIZE[1] * SCALE)
    return np.clip(cv2.resize(cell.astype(np.float32), size, interpolation=cv2.INTER_CUBIC), 0, 255)


def _regions(mask: Image, connectivity: int):
    """Yields the mask and the bounds (x, y, width, height, area) of every connected region."""
    count, labels, stats, _ = cv2.connectedComponentsWithStats(mask, connectivity=connectivity)
    for i in range(1, count):
        yield labels == i, stats[i]


def _background(image: Image, darkness: Image, keep: tuple[int, int, int, int] | None) -> Image:
    """Finds the white around the drawing and the white areas enclosed by its dark outline."""
    white = ((darkness >= 234) & (image[..., 1] - image[..., 0] < 5)).astype(np.uint8)
    background = np.zeros_like(white)
    for region, (x, y, width, height, _) in _regions(white, 4):
        if x == 0 or y == 0:
            background[region] = 1
            continue
        if keep:
            left, top, right, bottom = (v * SCALE for v in keep)
            if left <= x and top <= y and x + width <= right and y + height <= bottom:
                continue
        rows = slice(max(y - 12, 0), y + height + 12)
        columns = slice(max(x - 12, 0), x + width + 12)
        near = region[rows, columns].astype(np.uint8)
        ring = (cv2.dilate(near, disk(6)) > 0) & (cv2.dilate(near, disk(3)) == 0)
        if (darkness[rows, columns][ring] > 135).mean() < 0.3:
            background[region] = 1
    return background


def _darkest_nearby(image: Image, darkness: Image, radius: int = 6) -> tuple[Image, Image]:
    """Returns the lowest brightness within the radius of every pixel, and the color there."""
    height, width = darkness.shape
    lowest, color = darkness.copy(), image.copy()
    for dy in range(-radius, radius + 1):
        for dx in range(-radius, radius + 1):
            if dx * dx + dy * dy > radius * radius:
                continue
            shift = np.float32([[1, 0, dx], [0, 1, dy]])
            moved = cv2.warpAffine(darkness, shift, (width, height), borderValue=255)
            darker = moved < lowest
            if darker.any():
                source = cv2.warpAffine(image, shift, (width, height), borderValue=(255, 255, 255))
                lowest[darker] = moved[darker]
                color[darker] = source[darker]
    return lowest, color


def cut_out(
    row: int,
    column: int,
    keep: tuple[int, int, int, int] | None = None,
    has_smoke: bool = False,
) -> Image:
    """Removes the white background of a cell.

    White areas inside the box `keep` (left, top, right, bottom in cell units) belong to the
    drawing. With `has_smoke`, grey areas become half-transparent black.
    """
    image = _cell(row, column)
    darkness = image.min(2)
    background = _background(image, darkness, keep)

    # The edge is a blend of the outline and white. Walk from the background towards the darkest
    # line of the outline, then take its color and work out how much of it every pixel has.
    reached = background.copy()
    for _ in range(9):
        front = np.where(reached > 0, darkness, -1).astype(np.float32)
        brightest = cv2.dilate(front, np.ones((3, 3), np.uint8))
        reached[(reached == 0) & (brightest >= 0) & (darkness <= brightest + 0.5)] = 1
    edge = (reached > 0) & (background == 0)
    lowest, outline = _darkest_nearby(image, darkness)
    alpha = np.ones_like(darkness)
    alpha[background > 0] = 0
    alpha[edge] = np.clip((247 - darkness) / np.maximum(247 - lowest, 12), 0, 1)[edge]
    color = image.copy()
    color[edge] = outline[edge]

    if has_smoke:
        grey = (image.max(2) - image.min(2) < 14) & (background == 0)
        grey = cv2.morphologyEx(grey.astype(np.uint8), cv2.MORPH_OPEN, disk(2)) > 0
        alpha[grey] = np.clip((247 - darkness[grey]) / 247, 0, 1)
        color[grey] = 0
    alpha = np.where(alpha < 0.04, 0, alpha)

    # JPEG noise: small pale islands, and pale crumbs on the edge
    for region, (*_, area) in _regions((alpha > 0).astype(np.uint8), 8):
        if area < 900 and (darkness[region].min() > 170 or (area < 70 and not has_smoke)):
            alpha[region] = 0
    if not has_smoke:
        pale = (alpha > 0) & (color.min(2) > 205) & (color[..., 1] - color[..., 0] < 6)
        outside = cv2.dilate((alpha == 0).astype(np.uint8), disk(3))
        for region, (*_, area) in _regions(pale.astype(np.uint8), 8):
            if area < 260 and (outside[region] > 0).any():
                alpha[cv2.dilate(region.astype(np.uint8), np.ones((3, 3), np.uint8)) > 0] = 0
    return np.dstack([color / 255 * alpha[..., None], alpha]).astype(np.float32)


def cut_smoke(row: int, column: int) -> Image:
    """Turns a cell that shows only smoke into black with the transparency of the smoke."""
    image = _cell(row, column)
    alpha = np.clip((246 - image.min(2)) / 246, 0, 1)
    return np.dstack([np.zeros_like(image), alpha]).astype(np.float32)


def cut_head(
    row: int,
    column: int,
    box: tuple[int, int, int, int],
    keep: tuple[int, int, int, int] | None = None,
) -> Part:
    """Cuts out the pale mask found inside the box, with its centre of mass as the pivot."""
    cell = cut_out(row, column, keep)
    left, top, right, bottom = (v * SCALE for v in box)
    red, green, blue, alpha = np.moveaxis(cell, 2, 0)
    pale = (
        (alpha > 0.9)
        & (cell[..., :3].min(2) > 0.60)
        & (green >= red - 0.02)
        & (green >= blue - 0.01)
    )
    mask = np.zeros(alpha.shape, np.uint8)
    mask[top:bottom, left:right] = pale[top:bottom, left:right]
    mask = cv2.morphologyEx(mask, cv2.MORPH_OPEN, disk(2))
    largest = max(_regions(mask, 8), key=lambda region: region[1][4])[0]
    hull = cv2.convexHull(np.argwhere(largest)[:, ::-1].astype(np.int32))
    shape = np.zeros_like(mask)
    cv2.fillConvexPoly(shape, hull, 255)
    shape = cv2.dilate(shape, disk(6))
    moments = cv2.moments(shape)
    centre = (moments["m10"] / moments["m00"], moments["m01"] / moments["m00"])

    # The outline is drawn again: in the picture it runs into the cloak and the hammer
    inside = (cv2.GaussianBlur(cv2.erode(shape, disk(5)), (0, 0), 1) / 255)[..., None]
    shape_alpha = (cv2.GaussianBlur(shape, (0, 0), 1) / 255)[..., None]
    color = cell[..., :3] + (1 - cell[..., 3:]) * 0.04
    color = color * inside + np.float32(INK) * (1 - inside) * shape_alpha
    return np.dstack([color, shape_alpha]).astype(np.float32), centre


def cut_hammer() -> Part:
    """Cuts out the head of the hammer, which points left, with its middle as the pivot."""
    cell = cut_out(4, 2)
    cell[:, int(50.5 * SCALE) :] = 0
    cell[62 * SCALE :] = 0
    return cell, (32 * SCALE, 32 * SCALE)
