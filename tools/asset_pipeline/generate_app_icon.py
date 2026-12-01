from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
OUT_ICO = ROOT / "game" / "platforms" / "windows" / "app.ico"
OUT_PNG = ROOT / "assets" / "textures" / "app_icon.png"
OUT_PNG_512 = ROOT / "assets" / "textures" / "app_icon_512.png"
OUT_WEB_DIR = ROOT / "game" / "platforms" / "web"
OUT_LINUX_PNG = ROOT / "game" / "platforms" / "linux" / "ironline-ops.png"
OUT_ANDROID_RES = ROOT / "game" / "platforms" / "android" / "app" / "src" / "main" / "res"

ANDROID_MIPMAPS = {
    "mipmap-mdpi": 48,
    "mipmap-hdpi": 72,
    "mipmap-xhdpi": 96,
    "mipmap-xxhdpi": 144,
    "mipmap-xxxhdpi": 192,
}


def make_base_icon(size: int = 512) -> Image.Image:
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    cx = (size - 1) * 0.5
    cy = (size - 1) * 0.5
    nx = (x - cx) / (size * 0.5)
    ny = (y - cy) / (size * 0.5)

    # Rounded tactical octagon / shield SDF
    ax = np.abs(nx)
    ay = np.abs(ny)
    oct_d = np.maximum(np.maximum(ax, ay), (ax + ay) * 0.7071) - 0.88

    # Subtle radial brushed gunmetal background inside octagon
    radial = np.sqrt(nx * nx + ny * ny)
    vignette = np.clip(1.0 - radial * 0.65, 0.25, 1.0)
    diag = (nx * 0.35 - ny * 0.65) * 0.5 + 0.5

    r = (18.0 + 22.0 * diag) * vignette
    g = (22.0 + 25.0 * diag) * vignette
    b = (28.0 + 30.0 * diag) * vignette

    # Diagonal tactical micro-scanlines
    lines = (((x + y) // max(2, size // 64)) % 2).astype(np.float32) * 3.0
    r += lines
    g += lines
    b += lines * 1.1

    # Inner recessed plate
    inner_mask = np.clip((0.76 - (np.maximum(np.maximum(ax, ay), (ax + ay) * 0.7071))) * 35.0, 0.0, 1.0)
    r = r * (1.0 - inner_mask * 0.22)
    g = g * (1.0 - inner_mask * 0.22)
    b = b * (1.0 - inner_mask * 0.20)

    # Metallic amber/gold rim bevel
    rim = np.exp(-((np.maximum(np.maximum(ax, ay), (ax + ay) * 0.7071) - 0.84) ** 2) / 0.00055)
    outer_rim = np.exp(-((np.maximum(np.maximum(ax, ay), (ax + ay) * 0.7071) - 0.88) ** 2) / 0.00025)
    r = np.clip(r + rim * 215.0 + outer_rim * 95.0, 0, 255)
    g = np.clip(g + rim * 140.0 + outer_rim * 65.0, 0, 255)
    b = np.clip(b + rim * 38.0 + outer_rim * 28.0, 0, 255)

    # Alpha mask with crisp anti-aliased edge
    aa = np.clip(0.5 - oct_d * (size * 0.35), 0.0, 1.0) * 255.0
    rgba = np.stack([r, g, b, aa], axis=-1).astype(np.uint8)
    img = Image.fromarray(rgba, mode="RGBA")

    # Vector overlay: crisp crosshair ring + forward chevron emblem
    overlay = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay)

    s = size
    # Outer tactical reticle ring segments (4 arcs)
    ring_r = int(s * 0.31)
    ring_w = max(2, int(s * 0.026))
    bbox = [cx - ring_r, cy - ring_r, cx + ring_r, cy + ring_r]
    for start in (22, 112, 202, 292):
        draw.arc(bbox, start=start, end=start + 46, fill=(245, 168, 52, 245), width=ring_w)

    # Cardinal reticle ticks
    tick_in = s * 0.22
    tick_out = s * 0.39
    tick_w = max(2, int(s * 0.024))
    ticks = [
        ((cx, cy - tick_out), (cx, cy - tick_in)),
        ((cx, cy + tick_in), (cx, cy + tick_out)),
        ((cx - tick_out, cy), (cx - tick_in, cy)),
        ((cx + tick_in, cy), (cx + tick_out, cy)),
    ]
    for p0, p1 in ticks:
        draw.line([p0, p1], fill=(255, 198, 92, 255), width=tick_w)

    # Twin stacked tactical armor chevrons + glowing core pip
    chev1 = [
        (cx - s * 0.145, cy + s * 0.055),
        (cx, cy - s * 0.125),
        (cx + s * 0.145, cy + s * 0.055),
        (cx + s * 0.095, cy + s * 0.055),
        (cx, cy - s * 0.058),
        (cx - s * 0.095, cy + s * 0.055),
    ]
    chev2 = [
        (cx - s * 0.115, cy + s * 0.145),
        (cx, cy - s * 0.005),
        (cx + s * 0.115, cy + s * 0.145),
        (cx + s * 0.070, cy + s * 0.145),
        (cx, cy + s * 0.048),
        (cx - s * 0.070, cy + s * 0.145),
    ]
    draw.polygon(chev1, fill=(238, 243, 250, 255))
    draw.polygon(chev2, fill=(245, 162, 46, 255))

    dot_r = max(2, int(s * 0.024))
    draw.ellipse([cx - dot_r, cy - s * 0.018 - dot_r, cx + dot_r, cy - s * 0.018 + dot_r], fill=(255, 224, 145, 255))

    # Subtle glow behind vector emblem
    glow = overlay.filter(ImageFilter.GaussianBlur(radius=max(1, s * 0.014)))
    img = Image.alpha_composite(img, glow)
    img = Image.alpha_composite(img, overlay)
    return img


def make_round_launcher_icon(base: Image.Image, px: int) -> Image.Image:
    """Renders the tactical emblem centered inside a dark steel circular badge."""
    badge = Image.new("RGBA", (px, px), (0, 0, 0, 0))
    draw = ImageDraw.Draw(badge)
    pad = max(1, px // 32)
    draw.ellipse([pad, pad, px - pad - 1, px - pad - 1], fill=(20, 24, 32, 255), outline=(245, 168, 52, 240), width=max(2, px // 24))
    inner = int(px * 0.78)
    offset = (px - inner) // 2
    emblem = base.resize((inner, inner), Image.Resampling.LANCZOS)
    badge.alpha_composite(emblem, (offset, offset))
    return badge


def main() -> None:
    OUT_ICO.parent.mkdir(parents=True, exist_ok=True)
    OUT_PNG.parent.mkdir(parents=True, exist_ok=True)
    OUT_WEB_DIR.mkdir(parents=True, exist_ok=True)
    OUT_LINUX_PNG.parent.mkdir(parents=True, exist_ok=True)

    base = make_base_icon(512)
    base.save(OUT_PNG_512, format="PNG")
    base.resize((256, 256), Image.Resampling.LANCZOS).save(OUT_PNG, format="PNG")
    base.resize((256, 256), Image.Resampling.LANCZOS).save(OUT_LINUX_PNG, format="PNG")

    ico_sizes = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
    base.save(OUT_ICO, format="ICO", sizes=ico_sizes)
    base.save(OUT_WEB_DIR / "favicon.ico", format="ICO", sizes=[(16, 16), (32, 32), (48, 48)])
    base.resize((192, 192), Image.Resampling.LANCZOS).save(OUT_WEB_DIR / "icon-192.png", format="PNG")
    base.save(OUT_WEB_DIR / "icon-512.png", format="PNG")

    for folder, px in ANDROID_MIPMAPS.items():
        mip_dir = OUT_ANDROID_RES / folder
        mip_dir.mkdir(parents=True, exist_ok=True)
        base.resize((px, px), Image.Resampling.LANCZOS).save(mip_dir / "ic_launcher.png", format="PNG")
        make_round_launcher_icon(base, px).save(mip_dir / "ic_launcher_round.png", format="PNG")

    print(f"Generated icons across Windows, Linux, Web, Android, and {OUT_PNG}")


if __name__ == "__main__":
    main()
