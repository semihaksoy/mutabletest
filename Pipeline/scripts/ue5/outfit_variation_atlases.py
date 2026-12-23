"""512x512 Seamless 2x-SSAA RGBA Shared Atlas Packer for Murim Outfit Variation Layers.
Packs Nano Banana 3 1K grayscale source tiles from RawAssets/03_Outfits/_SharedDetailMaps/sources/
into T_Shared_FabricPatterns_RGBA.png (R=Cotton, G=Quilted, B=CloudBrocade, A=MeanderBrocade) and
T_Shared_WearGrunge_RGBA.png (R=HemMudSplatter, G=TravelGrunge, B=SunFadeMottle, A=MicroBreakup).
Exports: pack_atlases_from_sources, main
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path
from typing import Any

from PIL import Image, ImageChops, ImageFilter, ImageOps


def _find_project_root() -> Path:
    here = Path(__file__).resolve()
    for p in (here.parent, *here.parents):
        if (p / "Pipeline" / "pipeline_config.json").is_file():
            return p
    raise FileNotFoundError("Pipeline/pipeline_config.json not found.")


def _load_gray(path: Path, size: int = 1024) -> Image.Image:
    im = Image.open(path).convert("L")
    if im.size != (size, size):
        im = im.resize((size, size), Image.Resampling.LANCZOS)
    return im


def _seamless_edge_blend(im: Image.Image, margin_px: int) -> Image.Image:
    """Subtle toroidal edge crossfade so wrapped borders have zero visible seam line."""
    if margin_px <= 0:
        return im
    w, h = im.size
    shifted = ImageChops.offset(im, w // 2, h // 2)
    mask = Image.new("L", (w, h), 0)
    px = mask.load()
    for y in range(h):
        dy = min(y, h - 1 - y)
        wy = max(0.0, 1.0 - dy / float(margin_px))
        for x in range(w):
            dx = min(x, w - 1 - x)
            wx = max(0.0, 1.0 - dx / float(margin_px))
            a = max(wx, wy)
            # Smoothstep feather
            a = a * a * (3.0 - 2.0 * a)
            px[x, y] = int(round(a * 255.0))
    return Image.composite(shifted, im, mask)


def _balance_pattern_channel(im: Image.Image, target_size: int = 512, edge_margin: int = 10) -> Image.Image:
    """Normalize pattern luminance around mid-grey (128) and Lanczos downscale 2x SSAA."""
    im = _seamless_edge_blend(im, edge_margin)
    im = ImageOps.autocontrast(im, cutoff=1)
    # Shift mean cleanly to ~128 so shader pat_signed = pat*2 - 1 is brightness-neutral
    hist = im.histogram()
    total = sum(hist) or 1
    mean_v = sum(i * c for i, c in enumerate(hist)) / float(total)
    delta = 128.0 - mean_v
    lut = [max(0, min(255, int(round(i + delta)))) for i in range(256)]
    im = im.point(lut)
    return im.resize((target_size, target_size), Image.Resampling.LANCZOS)


def _balance_mask_channel(
    im: Image.Image, target_size: int = 512, edge_margin: int = 24, cutoff: int = 1
) -> Image.Image:
    """Normalize [0..1] wear/dirt mask preserving black background and Lanczos downscale 2x SSAA."""
    im = _seamless_edge_blend(im, edge_margin)
    im = ImageOps.autocontrast(im, cutoff=cutoff)
    return im.resize((target_size, target_size), Image.Resampling.LANCZOS)


def pack_atlases_from_sources(shared_dir: Path | None = None, size: int = 512) -> dict[str, Any]:
    root = _find_project_root()
    target = shared_dir or (root / "RawAssets" / "03_Outfits" / "_SharedDetailMaps")
    src = target / "sources"
    required = {
        "cotton": src / "T_Src_FabricCotton.png",
        "quilted": src / "T_Src_FabricQuilted.png",
        "brocade": src / "T_Src_FabricCloudBrocade.png",
        "meander": src / "T_Src_FabricMeanderBrocade.png",
        "mud": src / "T_Src_WearMud.png",
        "grunge": src / "T_Src_WearGrunge.png",
    }
    missing = [str(p) for p in required.values() if not p.is_file()]
    if missing:
        raise FileNotFoundError(f"Missing Nano Banana source tiles: {missing}")

    # Fabric Patterns RGBA (R=Cotton, G=Quilted, B=CloudBrocade, A=MeanderBrocade)
    ch_r = _balance_pattern_channel(_load_gray(required["cotton"]), size, edge_margin=18)
    ch_g = _balance_pattern_channel(_load_gray(required["quilted"]), size, edge_margin=6)
    ch_b = _balance_pattern_channel(_load_gray(required["brocade"]), size, edge_margin=6)
    ch_a = _balance_pattern_channel(_load_gray(required["meander"]), size, edge_margin=6)
    pat_rgba = Image.merge("RGBA", (ch_r, ch_g, ch_b, ch_a))
    pat_out = target / "T_Shared_FabricPatterns_RGBA.png"
    pat_rgba.save(pat_out)

    # Wear & Grunge RGBA (R=MudSplatter, G=TravelGrunge, B=SoftSunFade, A=MicroBreakup)
    mud_raw = _load_gray(required["mud"])
    grunge_raw = _load_gray(required["grunge"])
    cotton_raw = _load_gray(required["cotton"])

    w_r = _balance_mask_channel(mud_raw, size, edge_margin=24, cutoff=1)
    w_g = _balance_mask_channel(grunge_raw, size, edge_margin=28, cutoff=2)
    # B: Spatially offset + soft-blurred grunge for organic sun-fade mottling
    fade_src = ImageChops.offset(grunge_raw, 384, 640).filter(ImageFilter.GaussianBlur(radius=14))
    w_b = _balance_mask_channel(fade_src, size, edge_margin=24, cutoff=2)
    # A: Micro textile/grime breakup blending offset grunge + cotton weave
    micro_src = Image.blend(ImageChops.offset(grunge_raw, 512, 256), cotton_raw, 0.45)
    w_a = _balance_mask_channel(micro_src, size, edge_margin=16, cutoff=2)

    wear_rgba = Image.merge("RGBA", (w_r, w_g, w_b, w_a))
    wear_out = target / "T_Shared_WearGrunge_RGBA.png"
    wear_rgba.save(wear_out)

    # Optional Atlas B: Fabric Patterns B RGBA (R=BambooBrocade, G=KikkoHex, B=FlameWave, A=PlumMedallion)
    b_sources = {
        "bamboo": (src / "T_Src_FabricBambooBrocade.png", 4),
        "kikko": (src / "T_Src_FabricKikkoHex.png", 4),
        "flame": (src / "T_Src_FabricFlameWave.png", 6),
        "plum": (src / "T_Src_FabricPlumMedallion.png", 4),
    }
    pat_b_out: Path | None = None
    if all(p.is_file() for p, _ in b_sources.values()):
        chans_b = [_balance_pattern_channel(_load_gray(p), size, edge_margin=m) for p, m in b_sources.values()]
        pat_b_out = target / "T_Shared_FabricPatterns_B_RGBA.png"
        Image.merge("RGBA", tuple(chans_b)).save(pat_b_out)

    # Optional Atlas C: Fabric Patterns C RGBA (R=RuyiKnot, G=CoarseBurlap, B=HeavyTwill, A=FineBasket)
    c_sources = {
        "ruyi": (src / "T_Src_FabricRuyiKnot.png", 4),
        "burlap": (src / "T_Src_FabricCoarseBurlap.png", 8),
        "twill": (src / "T_Src_FabricHeavyTwill.png", 8),
        "basket": (src / "T_Src_FabricFineBasket.png", 6),
    }
    pat_c_out: Path | None = None
    if all(p.is_file() for p, _ in c_sources.values()):
        chans_c = [_balance_pattern_channel(_load_gray(p), size, edge_margin=m) for p, m in c_sources.values()]
        pat_c_out = target / "T_Shared_FabricPatterns_C_RGBA.png"
        Image.merge("RGBA", tuple(chans_c)).save(pat_c_out)

    return {
        "ok": True,
        "size": size,
        "source": "nano_banana_3_2x_ssaa",
        "fabric_patterns_png": str(pat_out),
        "fabric_patterns_b_png": str(pat_b_out) if pat_b_out else None,
        "fabric_patterns_c_png": str(pat_c_out) if pat_c_out else None,
        "wear_grunge_png": str(wear_out),
    }


def _height_to_dx_normal_and_cavity(
    h_1k: Image.Image, target_size: int, strength: float, edge_margin: int
) -> tuple[Image.Image, Image.Image]:
    """Compute toroidal Scharr DirectX (-Y) Normal + Cavity at 1K, 2x-SSAA downscale, and renormalize."""
    h = _seamless_edge_blend(h_1k, edge_margin)
    h = ImageOps.autocontrast(h, cutoff=1)
    # Tiny pre-smooth (0.6px at 1K) removes JPEG micro-ringing before derivative
    h_f = h.filter(ImageFilter.GaussianBlur(radius=0.6))
    w, ht = h_f.size
    buf = h_f.tobytes()

    # Exact toroidal 3x3 Scharr gradient at 1024x1024 -> DirectX (-Y: nx=-dx, ny=-dy)
    n_bytes = bytearray(w * ht * 3)
    scale = strength / (32.0 * 255.0)
    idx = 0
    for y in range(ht):
        ym = ((y - 1) % ht) * w
        y0 = y * w
        yp = ((y + 1) % ht) * w
        for x in range(w):
            xm = (x - 1) % w
            xp = (x + 1) % w
            tl, tc, tr = buf[ym + xm], buf[ym + x], buf[ym + xp]
            ml, mr = buf[y0 + xm], buf[y0 + xp]
            bl, bc, br = buf[yp + xm], buf[yp + x], buf[yp + xp]
            dx = (3 * (tr - tl) + 10 * (mr - ml) + 3 * (br - bl)) * scale
            dy = (3 * (bl - tl) + 10 * (bc - tc) + 3 * (br - tr)) * scale
            nx, ny, nz = -dx, -dy, 1.0
            inv = 1.0 / math.sqrt(nx * nx + ny * ny + nz * nz)
            n_bytes[idx] = max(0, min(255, int(round((nx * inv * 0.5 + 0.5) * 255.0))))
            n_bytes[idx + 1] = max(0, min(255, int(round((ny * inv * 0.5 + 0.5) * 255.0))))
            n_bytes[idx + 2] = max(128, min(255, int(round((nz * inv * 0.5 + 0.5) * 255.0))))
            idx += 3

    n_1k = Image.frombytes("RGB", (w, ht), bytes(n_bytes))
    n_512 = n_1k.resize((target_size, target_size), Image.Resampling.LANCZOS)
    # Per-pixel unit renormalization after 2x-SSAA Lanczos resize
    rb = bytearray(n_512.tobytes())
    for i in range(0, len(rb), 3):
        nx = rb[i] / 127.5 - 1.0
        ny = rb[i + 1] / 127.5 - 1.0
        nz = max(0.01, rb[i + 2] / 127.5 - 1.0)
        inv = 1.0 / math.sqrt(nx * nx + ny * ny + nz * nz)
        rb[i] = max(0, min(255, int(round((nx * inv * 0.5 + 0.5) * 255.0))))
        rb[i + 1] = max(0, min(255, int(round((ny * inv * 0.5 + 0.5) * 255.0))))
        rb[i + 2] = max(128, min(255, int(round((nz * inv * 0.5 + 0.5) * 255.0))))
    n_final = Image.frombytes("RGB", (target_size, target_size), bytes(rb))

    # High-pass cavity centered cleanly at 128, 2x-SSAA downscaled to 512px RGB
    blur_low = h.filter(ImageFilter.GaussianBlur(radius=6.0))
    cav_b = bytearray(w * ht)
    hb, lb = h.tobytes(), blur_low.tobytes()
    for i in range(w * ht):
        cav_b[i] = max(0, min(255, 128 + int((hb[i] - lb[i]) * 1.45)))
    cav_512 = Image.frombytes("L", (w, ht), bytes(cav_b)).resize((target_size, target_size), Image.Resampling.LANCZOS).convert("RGB")
    return n_final, cav_512


def bake_detail_normals_and_cavities(shared_dir: Path | None = None, size: int = 512) -> dict[str, Any]:
    """Bake 1K Nano Banana 3 detail heightmaps into 2x-SSAA 512px DirectX Normal & Cavity PNGs."""
    root = _find_project_root()
    target = shared_dir or (root / "RawAssets" / "03_Outfits" / "_SharedDetailMaps")
    src = target / "sources"
    specs = [
        ("LinenWeave", src / "T_Src_DetailLinenWeave.png", 3.6, 8),
        ("LeatherGrain", src / "T_Src_DetailLeatherGrain.png", 4.2, 20),
        ("BrushedMetal", src / "T_Src_DetailBrushedMetal.png", 2.8, 20),
        ("SilkWeave", src / "T_Src_DetailSilkWeave.png", 2.2, 12),
    ]
    outputs: list[str] = []
    for name, src_p, strength, margin in specs:
        if not src_p.is_file():
            raise FileNotFoundError(f"Missing 1K detail heightmap: {src_p}")
        n_img, cav_img = _height_to_dx_normal_and_cavity(_load_gray(src_p, 1024), size, strength, margin)
        n_path = target / f"T_Shared_{name}_N.png"
        c_path = target / f"T_Shared_{name}_Cav.png"
        n_img.save(n_path)
        cav_img.save(c_path)
        outputs.extend([str(n_path), str(c_path)])
    return {"ok": True, "size": size, "source": "nano_banana_3_1k_2x_ssaa", "outputs": outputs}


def main() -> int:
    if "--details" in sys.argv:
        res = bake_detail_normals_and_cavities()
    elif "--all" in sys.argv:
        res = {"ok": True, "atlases": pack_atlases_from_sources(), "details": bake_detail_normals_and_cavities()}
    else:
        res = pack_atlases_from_sources()
    print("PIPELINE_RESULT:" + json.dumps(res, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
