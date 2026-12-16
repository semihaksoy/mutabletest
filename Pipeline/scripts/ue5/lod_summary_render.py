"""High-resolution Pillow renderer for the 4-LOD Master Optimization Summary infographic.
Exports: render_4lod_infographic
"""
from __future__ import annotations

from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw, ImageFont

BG = (15, 18, 24)
CARD_BG = (24, 28, 37)
ROW_ALT = (20, 24, 32)
BORDER = (48, 56, 72)
TEXT_W = (242, 245, 250)
TEXT_MUT = (165, 175, 192)
ACCENT = (220, 165, 65)

GREEN_BG, GREEN_FG = (24, 92, 56), (155, 250, 190)
AMBER_BG, AMBER_FG = (112, 74, 20), (255, 220, 140)
RED_BG, RED_FG = (108, 30, 38), (255, 168, 175)
BLUE_BG, BLUE_FG = (26, 68, 118), (165, 215, 255)

LOD_META = [
    ("LOD 0 · YAKIN / LOBİ", "0 – 4.5 m  |  ScreenSize 1.00", (56, 130, 220)),
    ("LOD 1 · YAKIN AKSİYON", "4.5 – 9.0 m  |  ScreenSize 0.52", (46, 168, 128)),
    ("LOD 2 · İZOMETRİK OYUN", "9.0 – 14.0 m  |  ScreenSize 0.28", (215, 148, 42)),
    ("LOD 3 · UZAK KALABALIK", "14.0 m+  |  ScreenSize 0.16", (195, 72, 92)),
]


def _load_font(name: str, size: int) -> ImageFont.FreeTypeFont:
    for p in (Path(r"C:\Windows\Fonts") / name, Path(r"C:\Windows\Fonts\segoeui.ttf")):
        if p.exists():
            return ImageFont.truetype(str(p), size)
    return ImageFont.load_default()


def _fmt_k(n: int) -> str:
    return f"{n:,}".replace(",", ".")


def _pct_drop(l0: int, lx: int) -> str:
    if l0 <= 0:
        return ""
    if lx == l0:
        return "Ref"
    return f"{(lx - l0) / l0 * 100.0:+.1f}%"


def _feature_rows(outfit_name: str) -> list[tuple[str, list[tuple[str, tuple[int, int, int], tuple[int, int, int]]]]]:
    return [
        ("Cilt Shader (Skin)", [
            ("SSS · 14-15 Tex · 634-650px", BLUE_BG, BLUE_FG),
            ("SSS · 14-15 Tex · 634-650px", BLUE_BG, BLUE_FG),
            ("DefaultLit · 12 Tex · 573-641px", AMBER_BG, AMBER_FG),
            ("Crowd · 2-3 Tex · 394-422px", GREEN_BG, GREEN_FG),
        ]),
        ("Saç & Sakal Shader", [
            ("AKTİF · Marschner + PDO", BLUE_BG, BLUE_FG),
            ("OPTİMİZE · Marschner (PDO Yok)", AMBER_BG, AMBER_FG),
            ("OPTİMİZE · DefaultLit · 1 Tex", GREEN_BG, GREEN_FG),
            ("OPTİMİZE · DefaultLit · 1 Tex", GREEN_BG, GREEN_FG),
        ]),
        ("Chaos Cloth (700v Kafes)", [
            ("AKTİF · 700v Dinamik Proxy", GREEN_BG, GREEN_FG),
            ("AKTİF · Aynı 700v Proxy (LOD 1)", GREEN_BG, GREEN_FG),
            ("KAPALI · 0.00 ms (Skinned)", RED_BG, RED_FG),
            ("KAPALI · 0.00 ms (Skinned)", RED_BG, RED_FG),
        ]),
        ("3B Vücut Maskeleme", [
            ("AKTİF · ClipVol (0 Taşma)", GREEN_BG, GREEN_FG),
            ("AKTİF · ClipVol (LOD 1 Temiz)", GREEN_BG, GREEN_FG),
            ("AKTİF · ClipVol (LOD 2 Temiz)", GREEN_BG, GREEN_FG),
            ("AKTİF · ClipVol (LOD 3 Temiz)", GREEN_BG, GREEN_FG),
        ]),
        ("Diş (Teeth) & Kirpik", [
            ("AKTİF · SSS Diş + 3D Kirpik", GREEN_BG, GREEN_FG),
            ("KAPALI · Culled (-2 DC)", RED_BG, RED_FG),
            ("KAPALI · Culled (-2 DC)", RED_BG, RED_FG),
            ("KAPALI · Culled (-2 DC)", RED_BG, RED_FG),
        ]),
        ("Kaş · Bıyık · ScalpRoot", [
            ("AKTİF · 3D Haircards", GREEN_BG, GREEN_FG),
            ("AKTİF · 3D Haircards", GREEN_BG, GREEN_FG),
            ("KAPALI → 4-Ch Boyalı Kaş", AMBER_BG, AMBER_FG),
            ("KAPALI → 4-Ch Boyalı Kaş", AMBER_BG, AMBER_FG),
        ]),
        ("Gözler (Eye_L + Eye_R)", [
            ("AKTİF · 1K Göz Atlası", GREEN_BG, GREEN_FG),
            ("AKTİF · 1K Göz Atlası", GREEN_BG, GREEN_FG),
            ("AKTİF · 1K Göz Atlası", GREEN_BG, GREEN_FG),
            ("KAPALI · Culled (-2 DC)", RED_BG, RED_FG),
        ]),
        (f"Kıyafet ({outfit_name})", [
            ("AKTİF · Full LOD 0 (4 Sampler)", BLUE_BG, BLUE_FG),
            ("OPTİMİZE · LOD 1 + 700v Cloth", AMBER_BG, AMBER_FG),
            ("OPTİMİZE · LOD 2 + Mipmap", GREEN_BG, GREEN_FG),
            ("OPTİMİZE · LOD 3 + Mipmap", GREEN_BG, GREEN_FG),
        ]),
    ]


def render_4lod_infographic(data: dict[str, Any], out_png: Path, outfit_name: str = "CrimsonAssassin") -> tuple[int, int]:
    """Render live 4-LOD UE 5.9 PIE measurements & renders into a crisp high-res PNG."""
    f_title = _load_font("segoeuib.ttf", 36)
    f_sub = _load_font("segoeui.ttf", 20)
    f_lod_hdr = _load_font("segoeuib.ttf", 26)
    f_lod_sub = _load_font("segoeui.ttf", 17)
    f_sec_hdr = _load_font("segoeuib.ttf", 22)
    f_big = _load_font("consolab.ttf", 24)
    f_num = _load_font("consolab.ttf", 19)
    f_badge = _load_font("segoeuib.ttf", 16)
    f_label = _load_font("segoeuib.ttf", 18)

    w, left_col, pad = 2240, 390, 20
    col_w = (w - left_col - pad * 6) // 4
    y_title, h_title = 20, 95
    y_col_hdr, h_col_hdr = y_title + h_title + 14, 78
    img_h, img_bar = 385, 62
    row_vis_h = img_h + img_bar + 14
    y_vis = [y_col_hdr + h_col_hdr + 14 + idx * row_vis_h for idx in range(3)]

    feat_rows = _feature_rows(outfit_name)
    y_mat_hdr, h_mat_row = y_vis[2] + row_vis_h + 14, 54
    table_rows = [
        ("Male Çıplak (Groom Yok)", "male_bare_no_groom"),
        ("Male Çıplak + Full Groom", "male_bare_groom"),
        (f"Male Full {outfit_name} + Groom", "male_outfit_groom"),
        ("Female Çıplak (Groom Yok)", "female_bare_no_groom"),
        (f"Female Hair + Full {outfit_name}", "female_outfit_hair"),
    ]
    y_tbl_hdr, h_tbl_row = y_mat_hdr + 44 + len(feat_rows) * h_mat_row + 22, 48
    y_footer, h_footer = y_tbl_hdr + 44 + len(table_rows) * h_tbl_row + 18, 58
    h = y_footer + h_footer + 20

    canvas = Image.new("RGB", (w, h), BG)
    draw = ImageDraw.Draw(canvas)

    def col_x(i: int) -> int:
        return pad + left_col + pad + i * (col_w + pad)

    def rrect(box: list[int], fill: tuple[int, int, int], outline: tuple[int, int, int] | None = None, r: int = 10) -> None:
        draw.rounded_rectangle(box, radius=r, fill=fill, outline=outline, width=1 if outline else 0)

    rrect([pad, y_title, w - pad, y_title + h_title], CARD_BG, BORDER, 12)
    draw.text((pad + 24, y_title + 14), "MURIM RPG — 4-LOD KARAKTER OPTİMİZASYON & AKTİF / PASİF ÖZET TABLOSU", font=f_title, fill=ACCENT)
    draw.text(
        (pad + 24, y_title + 58),
        f"Canlı UE 5.9 PIE ({outfit_name})  •  3B ClipVolumes (LOD 0–3)  •  700v Chaos Cloth Proxy (LOD 0–1)  •  LOD 3 Crowd Skin (2–3 Tex)",
        font=f_sub, fill=TEXT_MUT,
    )

    rrect([pad, y_col_hdr, pad + left_col, y_col_hdr + h_col_hdr], CARD_BG, BORDER, 10)
    draw.text((pad + 20, y_col_hdr + 24), "KONFİGÜRASYON / SİSTEM", font=f_sec_hdr, fill=TEXT_W)
    for i, (title, sub, bar_col) in enumerate(LOD_META):
        x0 = col_x(i)
        rrect([x0, y_col_hdr, x0 + col_w, y_col_hdr + h_col_hdr], CARD_BG, BORDER, 10)
        draw.rectangle([x0 + 2, y_col_hdr + 2, x0 + col_w - 2, y_col_hdr + 8], fill=bar_col)
        draw.text((x0 + 16, y_col_hdr + 15), title, font=f_lod_hdr, fill=TEXT_W)
        draw.text((x0 + 16, y_col_hdr + 48), sub, font=f_lod_sub, fill=TEXT_MUT)

    vis_specs = [
        ("male_outfit_groom", f"MALE FULL {outfit_name.upper()}\n+ FULL GROOM", "Koşu (Run 3/4)\n700v Cloth: L0 & L1 AÇIK\nL2 & L3: Skinned (0 ms)", y_vis[0], True),
        ("female_outfit_hair", f"FEMALE FULL {outfit_name.upper()}\n+ CUSTOM HAIR", "Koşu (Run 3/4)\n700v Cloth: L0 & L1 AÇIK\nL2 & L3: Skinned (0 ms)", y_vis[1], True),
        ("male_bare_groom", "MALE BARE\n+ FULL GROOM", "A-Pose Referans\nGözler L3'te Culled\nKaş L2+'da 4-Ch Boyalı", y_vis[2], False),
    ]
    for key, title, desc, y0, has_outfit in vis_specs:
        rrect([pad, y0, pad + left_col, y0 + img_h + img_bar], CARD_BG, BORDER, 10)
        draw.multiline_text((pad + 20, y0 + 26), title, font=f_lod_hdr, fill=ACCENT, spacing=6)
        draw.multiline_text((pad + 20, y0 + 112), desc, font=f_sub, fill=TEXT_MUT, spacing=8)
        l0_t, l3_t = data[key]["lod0"]["tris"], data[key]["lod3"]["tris"]
        l0_dc, l3_dc = data[key]["lod0"]["dc"], data[key]["lod3"]["dc"]
        rrect([pad + 18, y0 + 245, pad + left_col - 18, y0 + 390], (18, 22, 30), BORDER, 8)
        draw.text((pad + 30, y0 + 258), "L0 → L3 TOPLAM TASARRUF", font=f_badge, fill=TEXT_MUT)
        draw.text((pad + 30, y0 + 286), f"Tris : {_pct_drop(l0_t, l3_t)}", font=f_big, fill=GREEN_FG)
        draw.text((pad + 30, y0 + 320), f"DC   : {l0_dc} → {l3_dc} ({l3_dc - l0_dc:+d})", font=f_big, fill=BLUE_FG)
        draw.text((pad + 30, y0 + 356), f"{_fmt_k(l0_t)} → {_fmt_k(l3_t)}", font=f_num, fill=TEXT_W)

        for i in range(4):
            x0 = col_x(i)
            info = data[key][f"lod{i}"]
            rrect([x0, y0, x0 + col_w, y0 + img_h + img_bar], CARD_BG, BORDER, 10)
            img_path = Path(info.get("img", ""))
            if img_path.is_file():
                im = Image.open(img_path).convert("RGB")
                iw, ih = im.size
                cw = int(ih * (col_w - 8) / img_h)
                lx = max(0, (iw - cw) // 2)
                im = im.crop((lx, 0, min(iw, lx + cw), ih)).resize((col_w - 8, img_h - 4), Image.Resampling.LANCZOS)
                canvas.paste(im, (x0 + 4, y0 + 4))
            by = y0 + img_h + 4
            draw.rectangle([x0 + 4, by, x0 + col_w - 4, y0 + img_h + img_bar - 4], fill=(17, 21, 28))
            draw.text((x0 + 14, by + 6), f"{_fmt_k(info['tris'])} tris", font=f_big, fill=TEXT_W)
            draw.text((x0 + col_w - 108, by + 8), f"{info['dc']} DC", font=f_big, fill=BLUE_FG)
            c_lbl = "CLOTH AÇIK" if (info["cloth_on"] and has_outfit) else ("CLOTH KAPALI" if has_outfit else "BARE")
            c_col = GREEN_FG if (info["cloth_on"] and has_outfit) else (RED_FG if has_outfit else TEXT_MUT)
            draw.text((x0 + 14, by + 35), f"{_pct_drop(l0_t, info['tris'])} vs L0", font=f_badge, fill=GREEN_FG if i > 0 else TEXT_MUT)
            draw.text((x0 + col_w - 140, by + 35), c_lbl, font=f_badge, fill=c_col)

    draw.text((pad + 8, y_mat_hdr + 6), "SİSTEM BAZINDA AKTİF / PASİF MATRİSİ (LOD 0 → LOD 3)", font=f_sec_hdr, fill=ACCENT)
    for r_idx, (feat_name, cells) in enumerate(feat_rows):
        ry = y_mat_hdr + 42 + r_idx * h_mat_row
        rrect([pad, ry, w - pad, ry + h_mat_row - 4], CARD_BG if r_idx % 2 == 0 else ROW_ALT, BORDER, 6)
        draw.text((pad + 20, ry + 14), feat_name, font=f_label, fill=TEXT_W)
        for c_idx, (txt, pbg, pfg) in enumerate(cells):
            x0 = col_x(c_idx)
            rrect([x0 + 6, ry + 8, x0 + col_w - 6, ry + h_mat_row - 12], pbg, None, 8)
            tw = draw.textbbox((0, 0), txt, font=f_badge)[2]
            draw.text((x0 + (col_w - tw) // 2, ry + 15), txt, font=f_badge, fill=pfg)

    draw.text((pad + 8, y_tbl_hdr + 6), "TÜM KONFİGÜRASYONLAR — CANLI ÜÇGEN (TRIS) VE DRAW CALL TABLOSU", font=f_sec_hdr, fill=ACCENT)
    for r_idx, (row_lbl, key) in enumerate(table_rows):
        ry = y_tbl_hdr + 42 + r_idx * h_tbl_row
        rrect([pad, ry, w - pad, ry + h_tbl_row - 4], CARD_BG if r_idx % 2 == 0 else ROW_ALT, BORDER, 6)
        draw.text((pad + 20, ry + 12), row_lbl, font=f_label, fill=TEXT_W)
        l0_t = data[key]["lod0"]["tris"]
        for c_idx in range(4):
            x0 = col_x(c_idx)
            info = data[key][f"lod{c_idx}"]
            draw.text((x0 + 16, ry + 12), f"{_fmt_k(info['tris']):>7s} tris", font=f_num, fill=TEXT_W)
            draw.text((x0 + 195, ry + 12), f"·  {info['dc']:>2d} DC", font=f_num, fill=BLUE_FG)
            draw.text((x0 + 318, ry + 12), _pct_drop(l0_t, info["tris"]), font=f_num, fill=GREEN_FG if c_idx > 0 else TEXT_MUT)

    rrect([pad, y_footer, w - pad, y_footer + h_footer], CARD_BG, BORDER, 10)
    draw.text(
        (pad + 24, y_footer + 17),
        "TEXTURE & VRAM STANDARDI:  Groom 225.2 MB (161/161 PASS)  •  Skin 156.9 MB (Paylaşımlı)  •  Mipmap & Streaming: %100 AKTİF (0 NoMipmaps / 0 NeverStream)",
        font=f_label, fill=TEXT_MUT,
    )
    out_png.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out_png)
    return w, h
