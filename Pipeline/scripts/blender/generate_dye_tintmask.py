"""MurimSim Stage-A 3-Channel RGB Dye / TintMask Generator (P1.4).

Generates a UE 5.9 Mutable-ready 3-channel Linear RGB TintMask (`T_<Outfit>_<Slot>_TintMask.png`, sRGB=OFF):
  - R channel: Primary cloth region (e.g., main robe fabric)
  - G channel: Secondary trim / sash / belt region
  - B channel: Accent / leather / metallic / dark detail region

Works BOTH standalone (with numpy+PIL) AND inside Blender 5.2 headless (`blender --background --python ...`)
with zero external pip dependencies!

Usage (Blender 5.2):
  blender --background --python generate_dye_tintmask.py -- --input T_Outfit_Torso_BC.png --out T_Outfit_Torso_TintMask.png
Usage (Batch folder):
  blender --background --python generate_dye_tintmask.py -- --dir textures/ --suffix _BC.png
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import numpy as np


def _load_rgb_u8(path: Path) -> np.ndarray:
    try:
        from PIL import Image
        return np.asarray(Image.open(path).convert("RGB"), dtype=np.uint8)
    except ImportError:
        import bpy
        img = bpy.data.images.load(str(path), check_existing=False)
        w, h = img.size[0], img.size[1]
        buf = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(buf)
        bpy.data.images.remove(img)
        rgba = buf.reshape((h, w, 4))
        return np.clip(np.round(rgba[..., :3] * 255.0), 0, 255).astype(np.uint8)


def _save_rgb_u8(arr: np.ndarray, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    try:
        from PIL import Image
        Image.fromarray(arr, mode="RGB").save(path)
    except ImportError:
        import bpy
        h, w, _ = arr.shape
        img = bpy.data.images.new(name="_TintMaskTmp", width=w, height=h, alpha=False, float_buffer=False)
        # Set Non-Color BEFORE writing pixels so Blender 5.2 never resets/discards the buffer on colorspace change
        img.colorspace_settings.name = "Non-Color"
        rgba = np.ones((h, w, 4), dtype=np.float32)
        rgba[..., :3] = arr.astype(np.float32) / 255.0
        img.pixels.foreach_set(rgba.ravel())
        img.update()
        img.filepath_raw = str(path)
        img.file_format = "PNG"
        img.save()
        bpy.data.images.remove(img)
        # Round-trip read-back guard: guarantee saved PNG is non-zero!
        chk = _load_rgb_u8(path)
        assert int(chk.max()) > 0, f"Saved TintMask PNG read back as solid black: {path}"


def generate_auto_tintmask(base_rgb: np.ndarray) -> np.ndarray:
    """Segment a PBR outfit BaseColor (H, W, 3) uint8 into smooth 3-channel RGB dye masks."""
    rgb = base_rgb.astype(np.float32) / 255.0
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    cmax = np.maximum(np.maximum(r, g), b)
    cmin = np.minimum(np.minimum(r, g), b)
    delta = cmax - cmin
    sat = np.where(cmax > 1e-4, delta / np.maximum(cmax, 1e-4), 0.0)
    lum = 0.299 * r + 0.587 * g + 0.114 * b

    valid = lum > 0.02
    if not np.any(valid):
        out = np.zeros_like(base_rgb)
        out[..., 0] = 255
        return out

    sat_thresh = float(np.clip(np.percentile(sat[valid], 42), 0.14, 0.42))
    lum_dark = float(np.clip(np.percentile(lum[valid], 22), 0.06, 0.22))

    # Smooth sigmoid partition:
    #  - R (Primary):   Chromatic main cloth (saturation > threshold)
    #  - G (Secondary): Desaturated mid/bright sash, belt, trims
    #  - B (Accent):    Deep dark leather / straps / hardware
    w_primary = 1.0 / (1.0 + np.exp(-14.0 * (sat - sat_thresh)))
    w_non_primary = 1.0 - w_primary
    w_accent_raw = 1.0 / (1.0 + np.exp(22.0 * (lum - lum_dark)))
    w_accent = w_non_primary * w_accent_raw
    w_secondary = w_non_primary * (1.0 - w_accent_raw)

    total = np.maximum(w_primary + w_secondary + w_accent, 1e-5)
    mask = np.stack([w_primary / total, w_secondary / total, w_accent / total], axis=-1)
    return np.clip(np.round(mask * 255.0), 0, 255).astype(np.uint8)


def generate_from_material_id(id_rgb: np.ndarray) -> np.ndarray:
    """Convert an RGB Material ID bake directly to normalized 3-channel TintMask."""
    f = id_rgb.astype(np.float32) / 255.0
    s = np.maximum(f.sum(axis=-1, keepdims=True), 1.0)
    return np.clip(np.round((f / s) * 255.0), 0, 255).astype(np.uint8)


def _process_one(inp: Path, out: Path, mode: str) -> None:
    arr = _load_rgb_u8(inp)
    mask = generate_auto_tintmask(arr) if mode == "auto" else generate_from_material_id(arr)
    _save_rgb_u8(mask, out)
    means = mask.mean(axis=(0, 1)) / 255.0
    print(f"SAVED TintMask ({mode}): {out} [{mask.shape[1]}x{mask.shape[0]}] | R(Prim)={means[0]:.2f} G(Sec)={means[1]:.2f} B(Acc)={means[2]:.2f}")


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    p = argparse.ArgumentParser(description="Generate MurimSim 3-channel RGB Dye TintMask (Linear, sRGB=OFF)")
    p.add_argument("--input", default="", help="Source BaseColor or Material-ID PNG")
    p.add_argument("--out", default="", help="Output TintMask PNG path")
    p.add_argument("--dir", default="", help="Batch-process all *_BC.png in directory")
    p.add_argument("--suffix", default="_BC.png", help="Input filename suffix for --dir mode")
    p.add_argument("--mode", choices=("auto", "material-id"), default="auto")
    args = p.parse_args(argv)

    saved: list[str] = []
    if args.dir:
        d = Path(args.dir)
        for fp in sorted(d.glob(f"*{args.suffix}")):
            out_path = d / (fp.name[:-len(args.suffix)] + "_TintMask.png")
            _process_one(fp, out_path, args.mode)
            saved.append(str(out_path))
    elif args.input and args.out:
        out_path = Path(args.out)
        _process_one(Path(args.input), out_path, args.mode)
        saved.append(str(out_path))
    else:
        raise SystemExit("Provide either --input + --out OR --dir!")

    print("PIPELINE_RESULT:" + json.dumps({"ok": len(saved) > 0, "stage": "generate_dye_tintmask", "saved": saved, "count": len(saved)}))


if __name__ == "__main__":
    main()
