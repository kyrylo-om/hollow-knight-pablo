#!/usr/bin/env python3
"""Makes the art of the title screen.

Writes one frame per part into art/title/<part>/01.png. The game puts the parts together and
moves them; see game/src/title.cpp.

    backdrop    title_background.webp: the grove, Pablo on his cliff and the name of the
                game, scaled to 1280x720. The menu painted in it is removed, because the
                game draws its own on the same place.
    mask        Pablo's mask, small, that marks the chosen item of the menu
    mist        a soft cloud that drifts across the backdrop

The mask is drawn SUPERSAMPLE times larger and scaled down, so its edges are smooth. The
random numbers have fixed seeds: running the script again gives the same pictures.

Needs OpenCV and NumPy:  pip install opencv-python-headless numpy

Usage:
    python3 tools/art/generate_title.py
    python3 tools/pack_sprites.py
"""

from __future__ import annotations

from collections.abc import Sequence
from pathlib import Path

import cv2
import numpy as np

HERE = Path(__file__).parent
ART = Path(__file__).resolve().parents[2] / "art"
SUPERSAMPLE = 4
WIDTH, HEIGHT = 1280, 720
INK = (0.035, 0.035, 0.042)
# The menu painted in title_background.webp, in its pixels: left, top, right, bottom
PAINTED_MENU = (790, 490, 1045, 680)

Image = np.ndarray
Point = tuple[float, float]


def noise(shape: tuple[int, int], cells: int, seed: int) -> Image:
    """Smooth value noise from 0 to 1 with about `cells` features across the width."""
    random = np.random.default_rng(seed)
    height, width = shape
    small = random.random((max(2, cells * height // width + 2), cells + 2)).astype(np.float32)
    return cv2.resize(small, (width, height), interpolation=cv2.INTER_CUBIC).clip(0, 1)


def fractal_noise(shape: tuple[int, int], seed: int, octaves: int = 5) -> Image:
    total = np.zeros(shape, np.float32)
    weight_sum = 0.0
    for octave in range(octaves):
        weight = 0.5**octave
        total += noise(shape, 3 * 2**octave, seed + octave) * weight
        weight_sum += weight
    return total / weight_sum


def radial(center: Point, radius: Point, shape: tuple[int, int] = (HEIGHT, WIDTH)) -> Image:
    """1 at the center, falling smoothly to 0 at the edge of the ellipse and beyond."""
    y, x = np.mgrid[0 : shape[0], 0 : shape[1]].astype(np.float32)
    distance = ((x - center[0]) / radius[0]) ** 2 + ((y - center[1]) / radius[1]) ** 2
    return np.exp(-2.5 * distance)


class Canvas:
    """A transparent picture drawn SUPERSAMPLE times larger, in premultiplied RGBA."""

    def __init__(self, width: int, height: int):
        self.width, self.height = width, height
        self.pixels = np.zeros((height * SUPERSAMPLE, width * SUPERSAMPLE, 4), np.float32)

    def mask(self) -> Image:
        return np.zeros(self.pixels.shape[:2], np.uint8)

    @staticmethod
    def fixed(points: Sequence[Point]) -> Image:
        # OpenCV draws smoothly from integers with 4 fractional bits
        return np.round(np.array(points) * SUPERSAMPLE * 16).astype(np.int32)

    def polygon_mask(self, points: Sequence[Point]) -> Image:
        mask = self.mask()
        cv2.fillPoly(mask, [self.fixed(points)], 255, cv2.LINE_AA, 4)
        return mask

    def line_mask(self, points: Sequence[Point], width: float, closed: bool = False) -> Image:
        mask = self.mask()
        thickness = max(1, round(width * SUPERSAMPLE))
        cv2.polylines(mask, [self.fixed(points)], closed, 255, thickness, cv2.LINE_AA, 4)
        return mask

    def ellipse_mask(self, center: Point, axes: Point, angle: float = 0) -> Image:
        mask = self.mask()
        cv2.ellipse(mask, (self.fixed([center])[0]), tuple(self.fixed([axes])[0]), angle, 0, 360,
                    255, -1, cv2.LINE_AA, 4)
        return mask

    def paint(self, mask: Image, color: Sequence[float], alpha: float | Image = 1) -> None:
        """Paints over the picture where `mask` is set; `alpha` is a number or a mask too."""
        m = (mask.astype(np.float32) / 255 * alpha)[..., None]
        layer = np.concatenate([m * np.array(color, np.float32), m], axis=2)
        self.pixels = layer + self.pixels * (1 - m)

    def outline(self, mask: Image, width: float, color: Sequence[float] = INK) -> Image:
        """Paints a border of `width` around a shape and returns the grown shape."""
        radius = max(1, round(width * SUPERSAMPLE))
        kernel = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * radius + 1, 2 * radius + 1))
        grown = cv2.dilate(mask, kernel)
        self.paint(grown, color)
        return grown

    def shadow(self, blur: float, alpha: float) -> None:
        """Puts a soft dark halo under what is drawn, so it reads on bright backgrounds."""
        size = round(blur * SUPERSAMPLE) * 2 + 1
        halo = cv2.GaussianBlur(self.pixels[..., 3], (size, size), 0) * alpha
        self.pixels = self.pixels + np.dstack([np.zeros_like(halo)] * 3 + [halo]) * (
            1 - self.pixels[..., 3:4]
        )

    def result(self) -> Image:
        return cv2.resize(self.pixels, (self.width, self.height), interpolation=cv2.INTER_AREA)


def save(folder: Path, frames: Sequence[Image]) -> None:
    """Writes premultiplied RGBA frames as straight-alpha PNG files 01.png, 02.png, ..."""
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("*.png"):
        old.unlink()
    for number, frame in enumerate(frames, 1):
        alpha = np.clip(frame[..., 3], 0, 1)
        alpha[alpha < 0.01] = 0
        color = np.where(alpha[..., None] > 0, frame[..., :3] / np.maximum(alpha[..., None], 1e-4), 0)
        pixels = np.dstack([np.clip(color, 0, 1)[..., ::-1], alpha])
        cv2.imwrite(str(folder / f"{number:02}.png"), np.round(pixels * 255).astype(np.uint8))


def backdrop() -> Image:
    """The painting with its menu removed. The letters and their glow are brighter than the
    soft painting around them; they are filled in from it and blurred into it."""
    picture = cv2.imread(str(HERE / "title_background.webp"))
    left, top, right, bottom = PAINTED_MENU
    grey = cv2.cvtColor(picture, cv2.COLOR_BGR2GRAY).astype(int)
    around = cv2.cvtColor(cv2.medianBlur(picture, 61), cv2.COLOR_BGR2GRAY).astype(int)
    letters = np.zeros(grey.shape, np.uint8)
    letters[top:bottom, left:right] = (grey - around > 9)[top:bottom, left:right] * 255
    letters = cv2.dilate(letters, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (11, 11)))
    filled = cv2.inpaint(picture, letters, 12, cv2.INPAINT_TELEA).astype(np.float32)
    weight = cv2.GaussianBlur(letters.astype(np.float32) / 255, (0, 0), 4)[..., None]
    filled = filled * (1 - weight) + cv2.GaussianBlur(filled, (0, 0), 5) * weight
    rgb = cv2.resize(filled, (WIDTH, HEIGHT), interpolation=cv2.INTER_AREA)[..., ::-1] / 255
    return np.dstack([np.clip(rgb, 0, 1), np.ones((HEIGHT, WIDTH), np.float32)])


def mask_emblem(canvas: Canvas, center: Point, size: float) -> None:
    """Pablo's mask: a white oval, wider than high, with two slanted eyes."""
    cx, cy = center
    shape = canvas.ellipse_mask(center, (size, size * 0.78))
    canvas.outline(shape, max(1.0, size * 0.09))
    canvas.paint(shape, (0.96, 0.96, 0.93))
    for side in (-1, 1):
        eye = [(cx + side * size * 0.18, cy - size * 0.02), (cx + side * size * 0.62, cy - size * 0.2),
               (cx + side * size * 0.58, cy + size * 0.06), (cx + side * size * 0.22, cy + size * 0.12)]
        canvas.paint(canvas.polygon_mask(eye), INK)


def mask_icon() -> Image:
    canvas = Canvas(40, 32)
    mask_emblem(canvas, (20, 16), 13)
    return canvas.result()


def mist() -> Image:
    """A soft cloud, white, ragged at the edges."""
    width, height = 520, 200
    shape = (height, width)
    soft = radial((width / 2, height / 2), (width * 0.48, height * 0.44), shape)
    ragged = fractal_noise(shape, seed=31, octaves=4)
    alpha = np.clip(soft * (0.4 + 0.9 * ragged) - 0.08, 0, 1) * 0.55
    return np.dstack([alpha, alpha, alpha, alpha])


def main() -> None:
    parts = {"backdrop": backdrop, "mask": mask_icon, "mist": mist}
    for name, make in parts.items():
        save(ART / "title" / name, [make()])
        print(name, flush=True)


if __name__ == "__main__":
    main()
