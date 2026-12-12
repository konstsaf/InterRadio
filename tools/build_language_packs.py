#!/usr/bin/env python3
"""Build InterRadio language-pack ZIP archives from repository sources."""

from __future__ import annotations

import argparse
import json
import re
import struct
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE_DIR = ROOT / "language-packs"
DEFAULT_OUTPUT = ROOT / "dist"
SOURCE_FILES = ("manifest.json", "strings.json", "oled_font.hex")
ARCHIVE_FILES = ("manifest.json", "strings.json", "oled_font.bin")
SOURCE_LIMITS = {"manifest.json": 2048, "strings.json": 24 * 1024, "oled_font.hex": 32 * 1024}
LOCALE_RE = re.compile(r"^[A-Za-z]{2,8}(?:-[A-Za-z0-9]{1,8})+$")
VERSION_RE = re.compile(r"^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?$")


def fail(message: str) -> None:
    raise ValueError(message)


def read_json(path: Path) -> dict:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        fail(f"{path}: invalid UTF-8 JSON ({exc})")
    if not isinstance(value, dict):
        fail(f"{path}: top-level value must be a JSON object")
    return value


def read_font(pack_dir: Path) -> bytes:
    try:
        source = (pack_dir / "oled_font.hex").read_text(encoding="ascii")
        return bytes.fromhex(source)
    except (OSError, UnicodeError, ValueError) as exc:
        fail(f"{pack_dir}/oled_font.hex: invalid hexadecimal font source ({exc})")


def validate_pack(pack_dir: Path) -> tuple[str, str, bytes]:
    for name in SOURCE_FILES:
        path = pack_dir / name
        if not path.is_file():
            fail(f"{pack_dir}: missing required source file {name}")
        if path.stat().st_size == 0 or path.stat().st_size > SOURCE_LIMITS[name]:
            fail(f"{path}: empty file or source size limit exceeded")

    manifest = read_json(pack_dir / "manifest.json")
    required_manifest = {
        "format": "interradio-language-pack",
        "format_version": 1,
        "translation_schema": 1,
        "oled_font_format": 1,
    }
    for key, expected in required_manifest.items():
        if manifest.get(key) != expected:
            fail(f"manifest.json: {key} must be {expected!r}")

    locale = manifest.get("locale")
    display_name = manifest.get("display_name")
    version = manifest.get("package_version")
    if not isinstance(locale, str) or not LOCALE_RE.fullmatch(locale):
        fail("manifest.json: invalid locale tag")
    if locale == "ru-RU":
        fail("ru-RU is built into the firmware and must not be packaged")
    if pack_dir.name != locale:
        fail(f"source directory must be named exactly {locale}")
    if not isinstance(display_name, str) or not 1 <= len(display_name) <= 48:
        fail("manifest.json: display_name must contain 1..48 characters")
    if not isinstance(version, str) or not VERSION_RE.fullmatch(version):
        fail("manifest.json: package_version must be semantic version, e.g. 1.0.0")

    strings = read_json(pack_dir / "strings.json")
    if not 1 <= len(strings) <= 256:
        fail("strings.json must contain 1..256 translations")
    for key, value in strings.items():
        if not isinstance(key, str) or not key or not isinstance(value, str):
            fail("strings.json keys and values must be strings; keys cannot be empty")
        if len(value) > 512:
            fail(f"strings.json: value for {key!r} exceeds 512 characters")

    web_ui = ROOT / "include" / "web_ui.h"
    if web_ui.is_file():
        source = web_ui.read_text(encoding="utf-8")
        required = set(re.findall(r'data-i18n(?:-placeholder|-aria-label)?="([^"]+)"', source))
        required.update(re.findall(r"tr\('([^']+)'", source))
        required.discard("web.language.state.")
        required.update({
            "web.language.state.idle",
            "web.language.state.receiving",
            "web.language.state.processing",
            "web.language.state.installed",
            "web.language.state.failed",
        })
        required.update({
            "oled.network.offline",
            "oled.network.search",
            "oled.stream.loading",
            "oled.menu.title",
            "oled.menu.continue",
            "oled.menu.wifi",
            "oled.menu.audio",
            "oled.menu.factory",
            "oled.menu.restart",
            "oled.menu.hint",
            "oled.confirm.wifi",
            "oled.confirm.factory",
            "oled.confirm.no",
            "oled.confirm.yes",
            "oled.confirm.hint",
            "oled.message.rebooting",
            "oled.message.wifi.cleared",
            "oled.message.audio.reset",
            "oled.message.factory.reset",
            "oled.catalog.folders",
            "oled.catalog.stations",
            "oled.catalog.folder.empty",
            "oled.catalog.folder.hint",
            "oled.catalog.station.hint",
        })
        missing = sorted(required.difference(strings))
        if missing:
            fail("strings.json is missing interface keys: " + ", ".join(missing))

    font = read_font(pack_dir)
    if len(font) < 9 or font[:4] != b"IRF1":
        fail("oled_font.hex: missing IRF1 header")
    fmt, width, height = font[4:7]
    count = struct.unpack_from("<H", font, 7)[0]
    if (fmt, width, height) != (1, 6, 8):
        fail("oled_font.hex: expected IRF1 format 1 with 6x8 glyphs")
    if not 1 <= count <= 512 or len(font) != 9 + count * 12 or len(font) > 16 * 1024:
        fail("oled_font.hex: invalid glyph count, data length or device size limit")
    previous = -1
    for index in range(count):
        offset = 9 + index * 12
        codepoint = struct.unpack_from("<I", font, offset)[0]
        rows = font[offset + 4:offset + 12]
        if codepoint <= previous or codepoint > 0x10FFFF or 0xD800 <= codepoint <= 0xDFFF:
            fail("oled_font.hex: glyph codepoints must be valid and strictly increasing")
        if any(row & 0x03 for row in rows):
            fail("oled_font.hex: bitmap rows contain bits outside the six-pixel glyph width")
        previous = codepoint

    return locale, version, font


def build_one(pack_dir: Path, output_dir: Path) -> Path:
    locale, version, font = validate_pack(pack_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    archive = output_dir / f"InterRadio-{locale}-{version}.zip"
    with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        zf.write(pack_dir / "manifest.json", "manifest.json")
        zf.write(pack_dir / "strings.json", "strings.json")
        zf.writestr("oled_font.bin", font)
    with zipfile.ZipFile(archive, "r") as zf:
        if tuple(sorted(zf.namelist())) != tuple(sorted(ARCHIVE_FILES)) or zf.testzip() is not None:
            fail(f"{archive}: ZIP contents or CRC check failed")
    if archive.stat().st_size > 256 * 1024:
        archive.unlink(missing_ok=True)
        fail(f"{archive}: archive exceeds the device limit of 256 KiB")
    return archive


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--locale", help="build one locale, e.g. en-US")
    group.add_argument("--all", action="store_true", help="build all locale source directories")
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT, help="output directory (default: dist/)")
    args = parser.parse_args()

    if args.all:
        if not SOURCE_DIR.is_dir():
            fail(f"source directory not found: {SOURCE_DIR}")
        packs = sorted(path for path in SOURCE_DIR.iterdir()
                       if path.is_dir() and not path.name.startswith("_"))
    else:
        packs = [SOURCE_DIR / args.locale]

    if not packs:
        fail("no language pack sources found")
    for pack_dir in packs:
        archive = build_one(pack_dir, args.output.resolve())
        print(f"Created: {archive}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        raise SystemExit(1)
