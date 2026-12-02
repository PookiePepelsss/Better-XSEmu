"""Draws the NovaEmu mark (assets/logo/xsemu-mark.svg: an N on a rounded blue square) into
assets/logo/XSEmu.ico at the sizes Windows asks for. Run: python scripts/make_icon.py"""
from pathlib import Path

from PIL import Image, ImageDraw

BLUE = (0x2F, 0x54, 0xEB, 255)
WHITE = (255, 255, 255, 255)
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]


def mark(size: int) -> Image.Image:
    # drawn 4x larger and scaled down, so the edges are smooth
    big = size * 4
    s = big / 24  # the SVG's 24-unit grid
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([0, 0, big - 1, big - 1], radius=6.5 * s, fill=BLUE)
    points = [(8 * s, 17 * s), (8 * s, 7 * s), (16 * s, 17 * s), (16 * s, 7 * s)]  # M8 17V7l8 10V7
    width = round(3 * s)
    d.line(points, fill=WHITE, width=width, joint="curve")
    r = width / 2
    for x, y in (points[0], points[-1]):  # round caps
        d.ellipse([x - r, y - r, x + r, y + r], fill=WHITE)
    return img.resize((size, size), Image.LANCZOS)


def main() -> None:
    out = Path(__file__).resolve().parent.parent / "assets" / "logo" / "XSEmu.ico"
    largest = mark(SIZES[-1])
    largest.save(out, format="ICO", sizes=[(n, n) for n in SIZES], append_images=[mark(n) for n in SIZES[:-1]])
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
