#!/usr/bin/env python3
"""Build the native Fruit Ninja RGB565 GPKG package with legacy 64x64 sprites."""
from __future__ import annotations

import argparse
import base64
import io
import json
import struct
import zlib
from pathlib import Path

from PIL import Image

GAME_ID = 0x46524E4A
SPRITES = (
    (1001, "apple", 0, 0),
    (1002, "orange", 32, 0),
    (1003, "watermelon", 0, 32),
    (1004, "bomb", 32, 32),
)
TITLE_ASSET_ID = 1005
TRANSPARENT = 0xF81F


def rgb565(r: int, g: int, b: int) -> int:
    if (r, g, b) == (255, 0, 255):
        return TRANSPARENT
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def build(sheet_path: Path, title_path: Path, output_path: Path) -> None:
    sheet = Image.open(sheet_path).convert("RGB")
    if sheet.size != (64, 64):
        raise SystemExit(f"sprite sheet must be 64x64, got {sheet.size}")
    title_data = base64.b64decode(title_path.read_text(encoding="ascii"))
    title = Image.open(io.BytesIO(title_data)).convert("RGB")
    if title.size != (160, 120):
        raise SystemExit(f"title image must be 160x120, got {title.size}")

    assets = []
    for asset_id, _name, x, y in SPRITES:
        crop = sheet.crop((x, y, x + 32, y + 32)).resize((64, 64), Image.Resampling.NEAREST)
        raw = bytearray()
        for pixel in crop.get_flattened_data():
            raw.extend(struct.pack("<H", rgb565(*pixel)))
        assets.append((asset_id, 1, 1, 64, 64, TRANSPARENT, 0, bytes(raw)))

    title_raw = bytearray()
    for pixel in title.get_flattened_data():
        title_raw.extend(struct.pack("<H", rgb565(*pixel)))
    assets.append((TITLE_ASSET_ID, 1, 0, 160, 120, 0, 0, bytes(title_raw)))

    # GPAK v1: header, four 24-byte directory entries, then RGB565 pixels.
    header_size, entry_size = 16, 24
    data_offset = header_size + len(assets) * entry_size
    entries, data = bytearray(), bytearray()
    for asset_id, kind, flags, width, height, key, reserved, payload in assets:
        offset = data_offset + len(data)
        entries.extend(struct.pack(
            "<IHHHHHHII", asset_id, kind, flags, width, height, key,
            reserved, offset, len(payload)
        ))
        data.extend(payload)
    gpak_size = header_size + len(entries) + len(data)
    gpak = struct.pack("<4sHHII", b"GPAK", 1, len(assets), header_size, gpak_size)
    gpak += entries + data

    metadata = json.dumps({
        "name": "FRUIT_NINJA",
        "logic": "native_builtin",
        "game_id": GAME_ID,
        "package_version": 1,
        "assets": {"apple": 1001, "orange": 1002, "watermelon": 1003, "bomb": 1004},
        "logical_resolution": [320, 240],
        "pixel_format": "RGB565"
    }, separators=(",", ":")).encode("utf-8")

    # GPKG v1: assets section and native-game metadata section.
    sections = ((2, gpak), (3, metadata))
    directory_offset = 24
    section_size = 16
    content_offset = directory_offset + len(sections) * section_size
    directory, content = bytearray(), bytearray()
    for section_type, payload in sections:
        offset = content_offset + len(content)
        directory.extend(struct.pack(
            "<HHIII", section_type, 0, offset, len(payload),
            zlib.crc32(payload) & 0xFFFFFFFF
        ))
        content.extend(payload)
    total_size = content_offset + len(content)
    header = struct.pack(
        "<4sHHIIII", b"GPKG", 1, len(sections), directory_offset,
        total_size, GAME_ID, 0
    )
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_bytes(header + directory + content)
    print(f"PASS: {output_path} ({total_size} bytes)")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sheet", type=Path, default=Path("assets/fruit_ninja_sprites.png"))
    parser.add_argument("--title", type=Path, default=Path("assets/fruit_ninja_title.png.b64"))
    parser.add_argument("--output", type=Path, default=Path("FRUIT_NINJA.gpkg"))
    args = parser.parse_args()
    build(args.sheet, args.title, args.output)


if __name__ == "__main__":
    main()
