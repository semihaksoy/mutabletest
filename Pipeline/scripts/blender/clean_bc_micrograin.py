"""Opt-in Tripo BC micro-grain & cross-hatch cleaner (Median-Guided Joint Bilateral). NEVER runs automatically.
Exports: median_filter_rgb, joint_bilateral_rgb, clean_bc_texture, main
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any


def median_filter_rgb(arr: Any, radius: int = 3) -> Any:
    """Apply (2*radius+1)^2 median filter in float32 RGB [0,1] to wipe high-contrast 2-4px cross-hatch dots."""
    import numpy as np

    h, w, _ = arr.shape
    padded = np.pad(arr, ((radius, radius), (radius, radius), (0, 0)), mode="edge")
    stack = [
        padded[radius + dy : radius + dy + h, radius + dx : radius + dx + w, :]
        for dy in range(-radius, radius + 1)
        for dx in range(-radius, radius + 1)
    ]
    return np.median(np.stack(stack, axis=0), axis=0).astype(np.float32)


def joint_bilateral_rgb(
    src: Any, guide: Any, radius: int = 4, sigma_s: float = 2.4, sigma_r: float = 0.045
) -> Any:
    """Edge-preserving joint bilateral filter using a grain-free guide to keep cloth/leather borders crisp."""
    import numpy as np

    h, w, _ = src.shape
    pad_s = np.pad(src, ((radius, radius), (radius, radius), (0, 0)), mode="edge")
    pad_g = np.pad(guide, ((radius, radius), (radius, radius), (0, 0)), mode="edge")
    out = np.zeros_like(src)
    wsum = np.zeros((h, w, 1), dtype=np.float32)
    inv_2s2 = 1.0 / (2.0 * sigma_s * sigma_s)
    inv_2r2 = 1.0 / (2.0 * sigma_r * sigma_r)
    for dy in range(-radius, radius + 1):
        for dx in range(-radius, radius + 1):
            ws = float(np.exp(-(dx * dx + dy * dy) * inv_2s2))
            pg = pad_g[radius + dy : radius + dy + h, radius + dx : radius + dx + w, :]
            ps = pad_s[radius + dy : radius + dy + h, radius + dx : radius + dx + w, :]
            diff = pg - guide
            d2 = np.sum(diff * diff, axis=-1, keepdims=True)
            wt = ws * np.exp(-d2 * inv_2r2)
            out += ps * wt
            wsum += wt
    return np.clip(out / np.maximum(wsum, 1e-6), 0.0, 1.0)


def _load_rgb_f32(path: Path) -> Any:
    import numpy as np

    try:
        import bpy

        im = bpy.data.images.load(str(path), check_existing=False)
        w, h = im.size
        rgb = np.array(im.pixels[:], dtype=np.float32).reshape((h, w, 4))[:, :, :3]
        bpy.data.images.remove(im)
        return rgb, True
    except ImportError:
        from PIL import Image

        im = Image.open(path).convert("RGB")
        return np.asarray(im, dtype=np.float32) / 255.0, False


def _save_rgb_f32(path: Path, rgb: Any, from_bpy: bool) -> None:
    import numpy as np

    path.parent.mkdir(parents=True, exist_ok=True)
    if from_bpy:
        import bpy

        h, w, _ = rgb.shape
        out4 = np.concatenate([rgb, np.ones((h, w, 1), dtype=np.float32)], axis=-1).astype(np.float32)
        im_o = bpy.data.images.new(path.name, width=w, height=h, alpha=False)
        im_o.pixels.foreach_set(out4.ravel())
        im_o.filepath_raw = str(path)
        im_o.file_format = "PNG"
        im_o.save()
        bpy.data.images.remove(im_o)
    else:
        from PIL import Image

        Image.fromarray(np.round(np.clip(rgb, 0.0, 1.0) * 255.0).astype(np.uint8), "RGB").save(path)


def clean_bc_texture(
    src_path: Path,
    out_path: Path | None = None,
    apply_in_place: bool = False,
    median_radius: int = 3,
    bilateral_radius: int = 4,
    sigma_s: float = 2.4,
    sigma_r: float = 0.045,
) -> dict[str, Any]:
    """Run opt-in Median-Guided Joint Bilateral de-grain; overwrites src_path ONLY if apply_in_place=True."""
    import numpy as np

    if not src_path.is_file():
        raise FileNotFoundError(f"BC texture not found: {src_path}")
    rgb, from_bpy = _load_rgb_f32(src_path)
    guide = median_filter_rgb(rgb, radius=median_radius)
    clean = joint_bilateral_rgb(guide, guide, radius=bilateral_radius, sigma_s=sigma_s, sigma_r=sigma_r)
    diff_mean_px = round(float(np.abs(clean - rgb).mean()) * 255.0, 3)

    target = src_path if apply_in_place else (out_path or src_path.with_name(f"{src_path.stem}_clean_preview.png"))
    _save_rgb_f32(target, clean, from_bpy)
    return {
        "ok": True,
        "source": str(src_path),
        "output": str(target),
        "applied_in_place": bool(apply_in_place),
        "diff_mean_px": diff_mean_px,
        "params": {
            "median_radius": median_radius,
            "bilateral_radius": bilateral_radius,
            "sigma_s": sigma_s,
            "sigma_r": sigma_r,
        },
    }


def main(argv: list[str] | None = None) -> int:
    args_in = argv if argv is not None else sys.argv[1:]
    if "--" in args_in:
        args_in = args_in[args_in.index("--") + 1 :]
    p = argparse.ArgumentParser(description="Opt-in Tripo BC micro-grain cleaner (never runs automatically).")
    p.add_argument("--input", required=True, help="Path to source T_<Set>_<Slot>_BC.png")
    p.add_argument("--output", default="", help="Optional preview output PNG path (ignored when --apply is set)")
    p.add_argument("--apply", action="store_true", help="Explicit opt-in: overwrite --input in place after preview approval")
    p.add_argument("--median-radius", type=int, default=3)
    p.add_argument("--bilateral-radius", type=int, default=4)
    p.add_argument("--sigma-s", type=float, default=2.4)
    p.add_argument("--sigma-r", type=float, default=0.045)
    ns = p.parse_args(args_in)
    res = clean_bc_texture(
        src_path=Path(ns.input),
        out_path=Path(ns.output) if ns.output else None,
        apply_in_place=bool(ns.apply),
        median_radius=ns.median_radius,
        bilateral_radius=ns.bilateral_radius,
        sigma_s=ns.sigma_s,
        sigma_r=ns.sigma_r,
    )
    print("PIPELINE_RESULT:" + json.dumps(res, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
