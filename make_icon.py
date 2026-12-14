#!/usr/bin/env python3
"""Durak launcher icon: two fanned cards, white line art on a transparent 140x140 PNG (spec 50 section 2).

    python3 apps/durak/make_icon.py <out.png>

Drawn with Pillow at 4x and downsampled (anti-aliasing). Deterministic output.
"""
import math
import sys

from PIL import Image, ImageDraw

SIZE = 140
SS = 4                      # supersampling factor
S = SIZE * SS
LINE = 5 * SS               # stroke width (car-readable at 140 px)
WHITE = (255, 255, 255, 255)


def spade(d, cx, cy, h):
    """Outline of a spade (two lobes + point + stem) centred at cx, cy, height h."""
    pts = []
    for i in range(0, 361, 6):
        t = math.radians(i)
        # heart curve, flipped (point up) = spade body
        x = 16 * math.sin(t) ** 3
        y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
        pts.append((cx + x * h / 34.0, cy + y * h / 34.0 + h * 0.05))
    d.polygon(pts, fill=WHITE)
    d.polygon([(cx, cy + h * 0.2), (cx - h * 0.18, cy + h * 0.5), (cx + h * 0.18, cy + h * 0.5)], fill=WHITE)


def heart(d, cx, cy, h):
    pts = []
    for i in range(0, 361, 6):
        t = math.radians(i)
        x = 16 * math.sin(t) ** 3
        y = -(13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t))
        pts.append((cx + x * h / 34.0, cy + y * h / 34.0))
    d.polygon(pts, outline=WHITE, width=LINE)


def card(angle, symbol, dx=0.0, scale=0.42):
    w, h = int(S * 0.46), int(S * 0.64)
    layer = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    x0, y0 = (S - w) // 2, (S - h) // 2
    d.rounded_rectangle([x0, y0, x0 + w, y0 + h], radius=10 * SS, outline=WHITE, width=LINE)
    symbol(d, S / 2.0 + dx * w, S / 2.0 - 0.08 * h, h * scale)
    layer = layer.rotate(angle, resample=Image.BICUBIC, center=(S / 2.0, S * 0.80))
    return layer


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else 'icon.png'
    img = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    back = card(14, heart, dx=-0.2, scale=0.3)
    front = card(-12, spade)
    # the front card hides the back card's lines beneath it: punch its body out first
    mask = Image.new('L', (S, S), 0)
    md = ImageDraw.Draw(mask)
    w, h = int(S * 0.46), int(S * 0.64)
    x0, y0 = (S - w) // 2, (S - h) // 2
    md.rounded_rectangle([x0 + LINE, y0 + LINE, x0 + w - LINE, y0 + h - LINE], radius=8 * SS, fill=255)
    mask = mask.rotate(-12, resample=Image.BICUBIC, center=(S / 2.0, S * 0.80))
    shift_b = (1, 0, S * 0.07, 0, 1, 0)     # back card a little to the left
    shift_f = (1, 0, -S * 0.07, 0, 1, 0)    # front card a little to the right
    back = back.transform((S, S), Image.AFFINE, shift_b)
    front = front.transform((S, S), Image.AFFINE, shift_f)
    mask = mask.transform((S, S), Image.AFFINE, shift_f)
    back.putalpha(Image.composite(Image.new('L', (S, S), 0), back.getchannel('A'), mask))
    img = Image.alpha_composite(img, back)
    img = Image.alpha_composite(img, front)
    img = img.resize((SIZE, SIZE), Image.LANCZOS)
    img.save(out, optimize=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
