#!/usr/bin/env python3
"""Packs the frames in art/ into sprite sheets in assets/sprites/.

Every folder art/<sprite>/ with a sprite.json becomes assets/sprites/<sprite>.png, one image
with all its frames, and assets/sprites/<sprite>.json, which says where each frame is and
which frames make up each animation. The game reads only those two files.

art/<sprite>/sprite.json:

    {
        "pivot": [96, 180],                  point of a frame that sits on the entity's
                                             position, in frame pixels (usually the feet)
        "animations": {
            "run":  {"fps": 14, "loop": true},
            "land": {"fps": 20, "loop": false,
                     "hold": {"1": 2.0},     optional: frame 1 lasts twice as long
                     "pivot": [96, 178]}     optional: another pivot for this animation
        }
    }

art/<sprite>/<animation>/*.png are the frames of an animation, in file-name order. They can
have any size; the pivot is in their pixels. Transparent borders are cut off and identical
frames are stored once, so frames can be drawn on a generous canvas.

Usage:
    python3 tools/pack_sprites.py           pack every sprite
    python3 tools/pack_sprites.py --watch   pack again whenever a file in art/ changes
    python3 tools/pack_sprites.py --check   only tell whether assets/ is up to date (for CI)

Needs Pillow:  pip install pillow
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import sys
import time
from dataclasses import dataclass
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "art"
OUTPUT = ROOT / "assets" / "sprites"

PADDING = 2          # transparent pixels between frames, so neighbours never bleed in
MAX_SIZE = 4096      # the largest texture every GPU supports


class PackError(Exception):
    pass


@dataclass
class Frame:
    image: Image.Image          # trimmed
    pivot: tuple[float, float]  # relative to the trimmed image
    x: int = 0
    y: int = 0


def read_metadata(folder: Path) -> dict:
    path = folder / "sprite.json"
    try:
        metadata = json.loads(path.read_text())
    except json.JSONDecodeError as error:
        raise PackError(f"{path}: {error}") from error
    if "pivot" not in metadata or "animations" not in metadata:
        raise PackError(f"{path}: needs \"pivot\" and \"animations\"")
    return metadata


def load_frame(path: Path, pivot) -> tuple[bytes, Frame]:
    image = Image.open(path).convert("RGBA")
    box = image.getchannel("A").getbbox() or (0, 0, 1, 1)
    trimmed = image.crop(box)
    frame = Frame(trimmed, (pivot[0] - box[0], pivot[1] - box[1]))
    key = hashlib.sha1(trimmed.tobytes() + repr((trimmed.size, frame.pivot)).encode()).digest()
    return key, frame


def collect(folder: Path):
    """Reads one sprite: its unique frames and the animations as lists of frame indices."""
    metadata = read_metadata(folder)
    declared = metadata["animations"]
    present = {p.name for p in folder.iterdir() if p.is_dir()}
    if missing := sorted(set(declared) - present):
        raise PackError(f"{folder}: sprite.json names animations without a folder: {missing}")
    if extra := sorted(present - set(declared)):
        raise PackError(f"{folder}: folders missing from sprite.json: {extra}")

    frames: list[Frame] = []
    index_of: dict[bytes, int] = {}
    animations = []
    for name, settings in declared.items():
        files = sorted((folder / name).glob("*.png"))
        if not files:
            raise PackError(f"{folder / name}: no .png frames")
        fps = float(settings.get("fps", 12))
        if fps <= 0:
            raise PackError(f"{folder}/sprite.json: {name}: fps must be positive")
        hold = {int(k): float(v) for k, v in settings.get("hold", {}).items()}
        pivot = settings.get("pivot", metadata["pivot"])
        indices, durations = [], []
        for number, path in enumerate(files, start=1):
            key, frame = load_frame(path, pivot)
            if key not in index_of:
                index_of[key] = len(frames)
                frames.append(frame)
            indices.append(index_of[key])
            durations.append(round(hold.get(number, 1.0) / fps, 6))
        animations.append({"name": name, "frames": indices, "durations": durations,
                           "is_looping": bool(settings.get("loop", True))})
    return frames, animations


def pack(frames: list[Frame]) -> tuple[int, int]:
    """Shelf packing, tallest frames first. Returns the size of the sheet."""
    order = sorted(range(len(frames)), key=lambda i: (-frames[i].image.height, i))
    area = sum((f.image.width + PADDING) * (f.image.height + PADDING) for f in frames)
    widest = max(f.image.width for f in frames) + PADDING
    width = 64
    while width < widest or width * width < area * 1.15:
        width *= 2
    if width > MAX_SIZE:
        raise PackError(f"the frames do not fit into {MAX_SIZE}x{MAX_SIZE}")

    x = y = PADDING
    shelf = 0
    for i in order:
        frame = frames[i]
        w, h = frame.image.size
        if x + w + PADDING > width:
            x, y = PADDING, y + shelf + PADDING
            shelf = 0
        frame.x, frame.y = x, y
        x += w + PADDING
        shelf = max(shelf, h)
    height = y + shelf + PADDING
    height = (height + 3) // 4 * 4
    if height > MAX_SIZE:
        raise PackError(f"the frames do not fit into {MAX_SIZE}x{MAX_SIZE}")
    return width, height


def build(folder: Path) -> tuple[bytes, bytes]:
    """The PNG and JSON of one sprite, as bytes, so they can be compared or written."""
    frames, animations = collect(folder)
    width, height = pack(frames)
    sheet = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    for frame in frames:
        sheet.paste(frame.image, (frame.x, frame.y))
    png = io.BytesIO()
    sheet.save(png, "PNG", optimize=True)

    atlas = {
        "texture": f"sprites/{folder.name}.png",
        "frames": [
            {"x": f.x, "y": f.y, "width": f.image.width, "height": f.image.height,
             "pivot_x": f.pivot[0], "pivot_y": f.pivot[1]}
            for f in frames
        ],
        "animations": animations,
    }
    text = json.dumps(atlas, indent=1)
    return png.getvalue(), (text + "\n").encode()


def sprite_folders() -> list[Path]:
    return sorted(p.parent for p in ART.glob("*/sprite.json"))


def pack_all(check: bool) -> bool:
    """Packs every sprite. With check, only compares. Returns whether all is up to date."""
    OUTPUT.mkdir(parents=True, exist_ok=True)
    is_up_to_date = True
    for folder in sprite_folders():
        png, text = build(folder)
        for data, path in ((png, OUTPUT / f"{folder.name}.png"),
                           (text, OUTPUT / f"{folder.name}.json")):
            if path.exists() and path.read_bytes() == data:
                continue
            is_up_to_date = False
            if check:
                print(f"out of date: {path.relative_to(ROOT)}")
            else:
                path.write_bytes(data)
                print(f"packed {path.relative_to(ROOT)}")
    return is_up_to_date


def snapshot() -> dict[Path, float]:
    return {p: p.stat().st_mtime for p in ART.rglob("*") if p.is_file()}


def watch() -> None:
    print(f"watching {ART.relative_to(ROOT)}/, Ctrl+C stops")
    seen: dict[Path, float] = {}
    while True:
        current = snapshot()
        if current != seen:
            seen = current
            try:
                if pack_all(check=False):
                    print("up to date")
            except (PackError, OSError) as error:
                # Half-saved files and typos are common while drawing; keep watching
                print(f"error: {error}", file=sys.stderr)
        time.sleep(0.5)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--watch", action="store_true", help="pack again on every change")
    mode.add_argument("--check", action="store_true", help="fail if assets/ is out of date")
    args = parser.parse_args()
    try:
        if args.watch:
            watch()
        if args.check:
            return 0 if pack_all(check=True) else 1
        pack_all(check=False)
    except PackError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
