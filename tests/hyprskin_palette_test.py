#!/usr/bin/env python3
"""Palette checks for Studio's hyprskin: the accent has to be a colour the
wallpaper actually shows. Run by bin/test; needs Pillow."""

import math
import os
import sys
import tempfile
import unittest
from importlib.machinery import SourceFileLoader
from importlib.util import module_from_spec, spec_from_loader
from pathlib import Path

from PIL import Image, ImageDraw

sys.dont_write_bytecode = True
HYPRSKIN = Path(__file__).resolve().parent.parent / "plugins" / "omacraft.studio" / "bin" / "hyprskin"
_loader = SourceFileLoader("hyprskin", str(HYPRSKIN))
hs = module_from_spec(spec_from_loader("hyprskin", _loader))
_loader.exec_module(hs)


def oklch(hex_value):
    return hs.rgb_to_oklch(hs.hex_to_rgb(hex_value))


def hue_gap(a, b):
    d = abs(a - b) % 360
    return min(d, 360 - d)


class PaletteAccent(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.dir.cleanup()

    def image(self, name, draw):
        img = Image.new("RGB", (400, 240), "black")
        draw(img, ImageDraw.Draw(img))
        path = os.path.join(self.dir.name, name)
        img.save(path)
        return path

    def accent(self, path, **options):
        opts = {"mode": "dark", "style": "balanced", "scheme": "material",
                "contrast": "normal", "engine": "builtin"}
        opts.update(options)
        return oklch(hs.extract_palette(path, opts)["accent"])

    def blue_night(self, img, d):
        # One hue family only: deep to bright blue, like a moonlit sky.
        for y in range(img.height):
            t = y / img.height
            d.line([(0, y), (img.width, y)], fill=(int(10 + 30 * t), int(30 + 60 * t), int(90 + 140 * t)))
        d.ellipse([170, 80, 230, 140], fill=(120, 170, 255))

    def test_second_accent_stays_in_a_single_hue_image(self):
        path = self.image("blue.png", self.blue_night)
        _, _, hue = self.accent(path, accent="second")
        self.assertLess(hue_gap(hue, 260), 35, f"accent hue {hue:.0f} is not in a blue-only image")

    def test_second_accent_uses_a_real_second_colour(self):
        def two(img, d):
            d.rectangle([0, 0, 199, 239], fill=(30, 60, 160))
            d.rectangle([200, 0, 399, 239], fill=(200, 110, 40))
        path = self.image("two.png", two)
        _, _, dominant = self.accent(path, accent="dominant")
        _, _, second = self.accent(path, accent="second")
        self.assertGreater(hue_gap(dominant, second), 60)
        self.assertTrue(hue_gap(second, 260) < 35 or hue_gap(second, 55) < 35, f"second hue {second:.0f}")

    def test_grey_image_gets_a_quiet_accent(self):
        def grey(img, d):
            d.rectangle([0, 0, 399, 239], fill=(92, 92, 94))
            d.rectangle([40, 40, 220, 200], fill=(150, 150, 152))
            for x in (10, 300, 380):  # a few reddish specks, 0.05% of the image
                d.point((x, 230), fill=(120, 60, 60))
        path = self.image("grey.png", grey)
        for accent in ("auto", "second", "vivid"):
            _, chroma, _ = self.accent(path, accent=accent)
            self.assertLess(chroma, 0.05, f"{accent}: grey image gave accent chroma {chroma:.3f}")

    def test_small_vivid_light_in_a_dark_photo_still_leads(self):
        def lamp(img, d):
            d.rectangle([0, 0, 399, 239], fill=(14, 14, 16))
            d.rectangle([60, 60, 340, 180], fill=(40, 40, 42))
            d.rectangle([300, 30, 311, 41], fill=(220, 40, 30))  # a red lamp, 0.15% of the image
        path = self.image("lamp.png", lamp)
        _, chroma, hue = self.accent(path)
        self.assertLess(hue_gap(hue, 30), 30, f"lamp accent hue {hue:.0f}")
        self.assertGreater(chroma, 0.09)

    def test_small_vivid_logo_on_grey_still_leads(self):
        def logo(img, d):
            d.rectangle([0, 0, 399, 239], fill=(48, 48, 50))
            d.polygon([(200, 95), (180, 140), (220, 140)], fill=(23, 147, 209))  # ~1% of the image
        path = self.image("logo.png", logo)
        _, chroma, hue = self.accent(path)
        self.assertLess(hue_gap(hue, 240), 25, f"logo accent hue {hue:.0f}")
        self.assertGreater(chroma, 0.09)


if __name__ == "__main__":
    unittest.main(verbosity=2)
