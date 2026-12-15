"""Automated UE 5.9 Groom Texture Budget QA Gate & Non-Destructive MaxTextureSize Enforcer.

Enforces the official MurimSim LOD0 Hair & Facial Groom Texture Standard:
  - Hair Attr: <= 2048  | Hair Tangent: <= 512
  - Beard/Goatee Attr: <= 1024 | Beard Tangent: <= 256
  - Mustache Attr: <= 512 | Mustache Tangent: <= 256
  - Eyebrows Attr: <= 512 | Eyebrows Tangent: <= 256
  - ScalpRoot: <= 512 | Eyelashes: <= 512

Exports: audit_or_apply_budget, main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

PIPELINE_DIR = Path(__file__).resolve().parents[2]
if str(PIPELINE_DIR) not in sys.path:
    sys.path.insert(0, str(PIPELINE_DIR))

from scripts.ue5.mcp_client import UeMcpClient

# Official LOD0 MaxTextureSize caps (px on longest edge) and required sRGB flag (None = keep).
CATEGORY_BUDGETS: dict[str, dict[str, Any]] = {
    "Hair_Attr": {"max_size": 2048, "srgb": False},
    "Hair_Tangent": {"max_size": 512, "srgb": False},
    "Beard_Attr": {"max_size": 1024, "srgb": False},
    "Beard_Tangent": {"max_size": 256, "srgb": False},
    "Mustache_Attr": {"max_size": 512, "srgb": False},
    "Mustache_Tangent": {"max_size": 256, "srgb": False},
    "Eyebrows_Attr": {"max_size": 512, "srgb": False},
    "Eyebrows_Tangent": {"max_size": 256, "srgb": False},
    "ScalpRoot": {"max_size": 512, "srgb": None},
    "Eyelashes": {"max_size": 512, "srgb": False},
}

# Documented visual-QA exceptions (asset name -> {"max_size": int, "reason": str})
DOCUMENTED_EXCEPTIONS: dict[str, dict[str, Any]] = {}


def audit_or_apply_budget(apply_fix: bool = False, include_eyelashes: bool = True) -> dict[str, Any]:
    mcp = UeMcpClient()
    mcp.connect()
    payload = json.dumps({
        "budgets": CATEGORY_BUDGETS,
        "exceptions": DOCUMENTED_EXCEPTIONS,
        "apply_fix": apply_fix,
        "include_eyelashes": include_eyelashes,
    })
    code = f"""
import unreal, json

CFG = json.loads({payload!r})
budgets = CFG["budgets"]
exceptions = CFG["exceptions"]
do_apply = bool(CFG["apply_fix"])
inc_lashes = bool(CFG["include_eyelashes"])

ar = unreal.AssetRegistryHelpers.get_asset_registry()

def classify(name: str) -> str | None:
    nl = name.lower()
    if "eyelash" in nl:
        return "Eyelashes"
    if "scalproot" in nl or "scalp_root" in nl:
        return "ScalpRoot"
    is_tang = ("tangent" in nl) or nl.endswith("_t")
    if "eyebrow" in nl:
        return "Eyebrows_Tangent" if is_tang else "Eyebrows_Attr"
    if "mustache" in nl:
        return "Mustache_Tangent" if is_tang else "Mustache_Attr"
    if "beard" in nl or "goatee" in nl or "stubble" in nl:
        return "Beard_Tangent" if is_tang else "Beard_Attr"
    if "hair" in nl or "murim_" in nl:
        return "Hair_Tangent" if is_tang else "Hair_Attr"
    return None

def bpp(comp_str: str) -> float:
    c = str(comp_str).upper()
    if any(k in c for k in ("DEFAULT", "DXT1", "BC1", "GRAYSCALE", "ALPHA")):
        return 0.5
    if any(k in c for k in ("NORMALMAP", "BC5", "MASKS", "BC7", "DXT5", "HDR")):
        return 1.0
    if "VECTOR" in c or "USERINTERFACE" in c:
        return 4.0
    return 1.0

def eff_dims(w: int, h: int, max_sz: int, lod_bias: int) -> tuple[int, int]:
    ew, eh = w, h
    if max_sz > 0 and max(ew, eh) > max_sz:
        scale = max_sz / float(max(ew, eh))
        ew = max(1, int(round(ew * scale)))
        eh = max(1, int(round(eh * scale)))
    if lod_bias > 0:
        ew = max(1, ew >> lod_bias)
        eh = max(1, eh >> lod_bias)
    return ew, eh

def vram_mb(w: int, h: int, comp_str: str) -> float:
    return (w * h * bpp(comp_str) * 1.333333) / (1024.0 * 1024.0)

targets = []
for ad in ar.get_assets_by_path("/Game/MurimSim/Characters/Textures/Hair", recursive=True):
    if "Texture" in str(ad.asset_class_path.asset_name):
        targets.append(ad)
if inc_lashes:
    for ad in ar.get_assets_by_path("/Game/MurimSim/Characters/Textures/Skin", recursive=True):
        if "Texture" in str(ad.asset_class_path.asset_name) and "eyelash" in str(ad.asset_name).lower():
            targets.append(ad)

checked = 0
unknown = []
violations = []
updated = []
cat_stats = {{}}
total_before_mb = 0.0
total_after_mb = 0.0

for ad in targets:
    t = ad.get_asset()
    if not isinstance(t, unreal.Texture2D):
        continue
    nm = t.get_name()
    cat = classify(nm)
    if cat is None or cat not in budgets:
        unknown.append(nm)
        continue
    checked += 1
    spec = budgets[cat]
    cap = int(exceptions.get(nm, {{}}).get("max_size", spec["max_size"]))
    req_srgb = spec["srgb"]

    # Imported source dimensions (falls back to blueprint_get_size if unavailable)
    src_w = int(t.blueprint_get_size_x())
    src_h = int(t.blueprint_get_size_y())
    cur_cap = int(t.get_editor_property("max_texture_size"))
    lod_bias = int(t.get_editor_property("lod_bias"))
    cur_srgb = bool(t.get_editor_property("srgb"))
    comp = str(t.get_editor_property("compression_settings"))

    ew_before, eh_before = eff_dims(src_w, src_h, cur_cap, lod_bias)
    mb_before = vram_mb(ew_before, eh_before, comp)
    total_before_mb += mb_before

    needs_cap = max(ew_before, eh_before) > cap or (cur_cap > cap)
    needs_srgb = (req_srgb is not None) and (cur_srgb != req_srgb)

    if do_apply and (needs_cap or needs_srgb):
        if needs_cap:
            t.set_editor_property("max_texture_size", cap)
        if needs_srgb:
            t.set_editor_property("srgb", bool(req_srgb))
        t.modify()
        try:
            t.post_edit_change()
        except Exception:
            pass
        unreal.EditorAssetLibrary.save_loaded_asset(t, only_if_is_dirty=False)
        updated.append({{"name": nm, "category": cat, "from": f"{{ew_before}}x{{eh_before}}", "cap": cap}})
        new_cap = int(t.get_editor_property("max_texture_size"))
        ew_after, eh_after = eff_dims(src_w, src_h, new_cap, lod_bias)
    else:
        ew_after, eh_after = ew_before, eh_before
        if needs_cap or needs_srgb:
            violations.append({{
                "name": nm,
                "category": cat,
                "eff": f"{{ew_before}}x{{eh_before}}",
                "cap": cap,
                "srgb": cur_srgb,
                "req_srgb": req_srgb,
            }})

    mb_after = vram_mb(ew_after, eh_after, comp)
    total_after_mb += mb_after
    cs = cat_stats.setdefault(cat, {{"count": 0, "before_mb": 0.0, "after_mb": 0.0, "cap": cap}})
    cs["count"] += 1
    cs["before_mb"] = round(cs["before_mb"] + mb_before, 2)
    cs["after_mb"] = round(cs["after_mb"] + mb_after, 2)

if do_apply and updated:
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)

dirty = (
    len(unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages())
    + len(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages())
)
json.dumps({{
    "ok": len(violations) == 0 and len(unknown) == 0,
    "mode": "apply" if do_apply else "audit",
    "checked": checked,
    "unknown_count": len(unknown),
    "unknown": unknown,
    "violation_count": len(violations),
    "violations": violations[:30],
    "updated_count": len(updated),
    "vram_before_mb": round(total_before_mb, 2),
    "vram_after_mb": round(total_after_mb, 2),
    "vram_saved_mb": round(total_before_mb - total_after_mb, 2),
    "categories": cat_stats,
    "dirty": dirty,
}})
"""
    res = json.loads(mcp.exec_python(code))
    print("PIPELINE_RESULT:" + json.dumps(res))
    return res


def main() -> int:
    ap = argparse.ArgumentParser(description="Audit or enforce LOD0 Hair & Facial Groom texture size caps.")
    ap.add_argument("--apply", action="store_true", help="Apply MaxTextureSize caps and save cleanly.")
    ap.add_argument("--no-eyelashes", action="store_true", help="Skip T_MH_Eyelashes_* textures.")
    args = ap.parse_args()
    res = audit_or_apply_budget(apply_fix=args.apply, include_eyelashes=not args.no_eyelashes)
    return 0 if res["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
