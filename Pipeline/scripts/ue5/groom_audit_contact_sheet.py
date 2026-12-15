"""Build labeled Contact Sheet PNGs from captured UE5 groom-fit QA screenshots."""
from __future__ import annotations

import math
from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw, ImageFont


def _load_font(size: int) -> ImageFont.ImageFont:
    for candidate in (
        "C:/Windows/Fonts/segoeuib.ttf",
        "C:/Windows/Fonts/arialbd.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
    ):
        if Path(candidate).exists():
            try:
                return ImageFont.truetype(candidate, size)
            except Exception:
                pass
    return ImageFont.load_default()


def _center_crop_head(img: Image.Image, target_w: int, target_h: int) -> Image.Image:
    w, h = img.size
    # Tight head-and-shoulders crop centered on the face/scalp in Head camera framing
    crop_h = int(h * 0.50)
    crop_w = int(crop_h * (target_w / target_h))
    if crop_w > w:
        crop_w = w
        crop_h = int(crop_w * (target_h / target_w))
    left = max(0, (w - crop_w) // 2)
    top = max(0, int(h * 0.22))
    box = (left, top, min(w, left + crop_w), min(h, top + crop_h))
    return img.crop(box).resize((target_w, target_h), Image.Resampling.LANCZOS)


def build_contact_sheet(
    items: list[dict[str, Any]],
    out_path: Path,
    title: str,
    cols: int = 4,
    tile_w: int = 380,
    tile_h: int = 400,
) -> Path | None:
    """Render a multi-tile labeled contact sheet PNG. Returns out_path or None if empty."""
    valid_items = [it for it in items if it.get("screenshot") and Path(it["screenshot"]).exists()]
    if not valid_items:
        return None

    cols = max(1, min(cols, len(valid_items)))
    rows = math.ceil(len(valid_items) / cols)
    pad = 16
    header_h = 62
    label_h = 68

    sheet_w = pad + cols * (tile_w + pad)
    sheet_h = header_h + pad + rows * (tile_h + label_h + pad)

    canvas = Image.new("RGB", (sheet_w, sheet_h), (24, 26, 32))
    draw = ImageDraw.Draw(canvas)
    f_title = _load_font(22)
    f_name = _load_font(15)
    f_meta = _load_font(12)

    draw.rectangle([(0, 0), (sheet_w, header_h)], fill=(16, 18, 23))
    draw.line([(0, header_h - 1), (sheet_w, header_h - 1)], fill=(65, 72, 86), width=1)
    draw.text((pad, 18), title, fill=(238, 224, 192), font=f_title)

    for idx, it in enumerate(valid_items):
        r = idx // cols
        c = idx % cols
        x0 = pad + c * (tile_w + pad)
        y0 = header_h + pad + r * (tile_h + label_h + pad)

        status = str(it.get("worst_status", "WARN")).upper()
        border_col = (220, 68, 68) if status == "FAIL" else (230, 172, 62)
        badge_bg = (140, 32, 32) if status == "FAIL" else (130, 92, 24)

        draw.rectangle(
            [(x0 - 2, y0 - 2), (x0 + tile_w + 2, y0 + tile_h + label_h + 2)],
            outline=border_col,
            width=2,
            fill=(30, 33, 40),
        )

        with Image.open(it["screenshot"]) as raw_img:
            tile = _center_crop_head(raw_img.convert("RGB"), tile_w, tile_h)
            canvas.paste(tile, (x0, y0))

        # Status badge top-right
        bx0 = x0 + tile_w - 64
        draw.rectangle([(bx0, y0 + 8), (x0 + tile_w - 8, y0 + 30)], fill=badge_bg)
        draw.text((bx0 + 11, y0 + 11), status, fill=(255, 255, 255), font=f_meta)

        # Bottom label strip
        ly = y0 + tile_h + 6
        label_main = f"[{it.get('gender', '?')[0]}/{it.get('category', '?')}] {it.get('option', '?')}"
        if len(label_main) > 40:
            label_main = label_main[:38] + ".."
        draw.text((x0 + 8, ly), label_main, fill=(240, 242, 248), font=f_name)

        worst_pose = it.get("worst_pose", "Base")
        m = it.get("worst_metrics", {})
        line2 = (
            f"Pose: {worst_pose} | Poke: {m.get('severe_poke_verts', 0)}v "
            f"(max {m.get('max_poke_mm', 0):.1f}mm) | P10: {m.get('root_p10_mm', 0):.1f}mm"
        )
        draw.text((x0 + 8, ly + 22), line2, fill=(195, 202, 214), font=f_meta)

        reason = str(m.get("reason", ""))[:48]
        draw.text((x0 + 8, ly + 40), reason, fill=border_col, font=f_meta)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out_path, format="PNG", optimize=True)
    return out_path
