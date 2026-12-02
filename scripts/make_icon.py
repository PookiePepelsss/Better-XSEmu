"""The NovaEmu mark: an N whose right stroke stops short of a point of light (a nova), on a rounded square.

Writes the three SVG variants in assets/logo/ and assets/logo/XSEmu.ico (the window and taskbar
icon) at the sizes Windows asks for, all from the geometry below.
Run: python scripts/make_icon.py
"""
from pathlib import Path

from PIL import Image, ImageDraw

LOGO = Path(__file__).resolve().parent.parent / "assets" / "logo"
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]

# on the SVGs' 24-unit grid
RADIUS = 6.5
STROKE = 2.8
N = [(7.0, 17.5), (7.0, 6.5), (17.0, 17.5), (17.0, 12.4)]  # left stem, diagonal, right stem up to the light
STAR = (17.0, 7.2)  # the light's centre, above the right stem
STAR_R = 2.15       # its radius: a dot, not a sparkle, so it stays crisp at 16 px

VARIANTS = {
    "xsemu-mark.svg": ("#2F54EB", "#FFFFFF", "#FFFFFF"),
    "xsemu-mark-dark.svg": ("#5277FF", "#FFFFFF", "#FFFFFF"),
    "xsemu-mark-mono.svg": ("#18181B", "#FFFFFF", "#5277FF"),  # the star in the accent
}


def svg(fill: str, stroke: str, star: str) -> str:
    n = "M" + "L".join(f"{x:g} {y:g}" for x, y in N)
    return ('<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">'
            f'<rect width="24" height="24" rx="{RADIUS:g}" fill="{fill}"/>'
            f'<path d="{n}" fill="none" stroke="{stroke}" stroke-width="{STROKE:g}" stroke-linecap="round" stroke-linejoin="round"/>'
            f'<circle cx="{STAR[0]:g}" cy="{STAR[1]:g}" r="{STAR_R:g}" fill="{star}"/></svg>')


def raster(size: int, fill=(0x2F, 0x54, 0xEB, 255), ink=(255, 255, 255, 255)) -> Image.Image:
    big = size * 8  # drawn 8x and scaled down, so the edges are smooth
    s = big / 24
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([0, 0, big - 1, big - 1], radius=RADIUS * s, fill=fill)
    pts = [(x * s, y * s) for x, y in N]
    w = round(STROKE * s)
    d.line(pts, fill=ink, width=w, joint="curve")
    for x, y in (pts[0], pts[-1]):  # round caps
        d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=ink)
    cx, cy = STAR
    d.ellipse([(cx - STAR_R) * s, (cy - STAR_R) * s, (cx + STAR_R) * s, (cy + STAR_R) * s], fill=ink)
    return img.resize((size, size), Image.LANCZOS)


def main() -> None:
    for name, colours in VARIANTS.items():
        (LOGO / name).write_text(svg(*colours), encoding="utf-8")
    ico = LOGO / "XSEmu.ico"
    raster(SIZES[-1]).save(ico, format="ICO", sizes=[(n, n) for n in SIZES], append_images=[raster(n) for n in SIZES[:-1]])
    print(f"wrote {', '.join(VARIANTS)} and {ico.name}")


if __name__ == "__main__":
    main()
