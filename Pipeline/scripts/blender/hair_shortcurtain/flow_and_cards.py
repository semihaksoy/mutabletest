"""3-Layer Center-Part ShortCurtain HairCard layout orchestrator for Murim_ShortCurtain_01.
Exports: build_three_layer_cards
"""
from __future__ import annotations

import math
from typing import Any

import numpy as np
from mathutils.bvhtree import BVHTree

from .card_math import (
    deconflict_coplanar_faces,
    emit_ribbon,
    surface_point_from_angles,
    surface_point_part_line,
    trace_card_spine,
)

# Pixel-verified atlas presets (Root = v_top >= 0.996, zero row-bleed, Gate 1 TL/TR/Bottom compliant!)
ATLAS_PRESETS: dict[str, dict[str, Any]] = {
    "l_straight": {
        "base_thick": [(0.004, 0.114, 0.512, 0.996), (0.130, 0.240, 0.512, 0.996)],
        "base_layered": [(0.258, 0.362, 0.512, 0.996), (0.386, 0.490, 0.512, 0.996)],
        "clump_hero": [(0.512, 0.614, 0.635, 0.996), (0.634, 0.742, 0.635, 0.996)],
        "clump_tex": [(0.766, 0.866, 0.635, 0.996), (0.888, 0.988, 0.635, 0.996)],
        "transition": [(0.014, 0.114, 0.015, 0.490), (0.136, 0.240, 0.015, 0.490),
                       (0.260, 0.354, 0.015, 0.490), (0.384, 0.484, 0.015, 0.490)],
        "flyaway": [(0.508, 0.614, 0.265, 0.618), (0.638, 0.736, 0.265, 0.618),
                    (0.762, 0.860, 0.265, 0.618), (0.892, 0.978, 0.265, 0.618)],
        "wave_scale": 1.0,
        "width_scale": 1.0,
        "mirror_u": False,
    },
    "side_swept_fringe": {
        # Tight ink-cropped 8x4 cells (u_span=0.092, v_span=0.240 -> UV aspect <= 3.0x & fuller strands!)
        "base_thick": [(0.012, 0.106, 0.756, 0.996), (0.138, 0.232, 0.756, 0.996)],
        "base_layered": [(0.264, 0.358, 0.756, 0.996), (0.390, 0.484, 0.756, 0.996)],
        "clump_hero": [(0.514, 0.608, 0.756, 0.996), (0.640, 0.734, 0.756, 0.996)],
        "clump_tex": [(0.640, 0.734, 0.756, 0.996), (0.764, 0.858, 0.756, 0.996)],
        "transition": [(0.514, 0.608, 0.006, 0.246), (0.640, 0.734, 0.006, 0.246),
                       (0.764, 0.858, 0.006, 0.246), (0.888, 0.982, 0.006, 0.246)],
        "flyaway": [(0.140, 0.232, 0.006, 0.246), (0.266, 0.358, 0.006, 0.246),
                    (0.390, 0.482, 0.006, 0.246)],
        "wave_scale": 1.0,
        "width_scale": 1.0,
        "mirror_u": True,
    },
}


def build_three_layer_cards(
    mold_bvh: BVHTree, lm: dict[str, Any], seed: int = 42, atlas_mode: str = "l_straight"
) -> dict[str, Any]:
    """Generate ~320 coherent 3-layer Center-Part ShortCurtain haircards with 3D curtain arch & soft S-wave."""
    preset = ATLAS_PRESETS[atlas_mode]
    UV_BASE_THICK, UV_BASE_LAYERED = preset["base_thick"], preset["base_layered"]
    UV_CLUMP_HERO, UV_CLUMP_TEX = preset["clump_hero"], preset["clump_tex"]
    UV_TRANSITION, UV_FLYAWAY = preset["transition"], preset["flyaway"]
    w_sc, wid_sc, mirror_u = float(preset["wave_scale"]), float(preset["width_scale"]), bool(preset["mirror_u"])
    rng = np.random.default_rng(seed)
    head_bvh, body_bvh, head_ctr, z_top = lm["head_bvh"], lm["body_bvh"], lm["head_ctr"], lm["z_top"]
    verts, norms, faces, uvs, vcols, vert_card = [], [], [], [], [], []
    card_count = 0

    def _emit(
        p0: np.ndarray, el: float, hemi: float, zone: str, layer: int,
        length_m: float, width_m: float, n_rows: int, sweep_back: float,
        uv_pool: list, vcb: float, is_wispy: bool = False,
    ) -> None:
        nonlocal card_count
        # Coherent neighbor wave phase so adjacent locks flow together in organic 2A/2B waves
        wave_ph = float(p0[0] * 12.0 + p0[1] * 14.0 + (0.0 if hemi > 0 else math.pi) + rng.uniform(-0.18, 0.18))
        base_amp = 0.0052 if zone in ("curtain_bang", "inner_curtain") else (
            0.0038 if layer == 1 else (0.0028 if layer == 0 and zone != "sideburn" else (0.0026 if zone != "sideburn" else 0.0012))
        )
        wave_amp = base_amp * w_sc
        stagger_m = (((card_count * 0.61803398875) % 1.0) - 0.5) * 0.00110
        sp, nrms = trace_card_spine(
            p0, el, hemi, zone, layer, length_m, n_rows, stagger_m,
            wave_amp, wave_ph, sweep_back, head_bvh, body_bvh, lm,
        )
        uv_rect = uv_pool[card_count % len(uv_pool)]
        twist = math.radians(float(rng.uniform(-4.5, 4.5)))
        emit_ribbon(
            sp, nrms, width_m * wid_sc, ridge_frac=0.068 if layer == 0 else (0.082 if not is_wispy else 0.055),
            twist_rad=twist, uv_rect=uv_rect, vcb=vcb, is_wispy=is_wispy,
            head_bvh=head_bvh, lm=lm, card_id=card_count,
            verts=verts, norms=norms, faces=faces, uvs=uvs, vcols=vcols, vert_card=vert_card,
            flip_u=(mirror_u and hemi > 0.0),
        )
        card_count += 1

    def _ang(az: float, el: float, hemi: float, zone: str, layer: int,
             length_m: float, width_m: float, n_rows: int, uv_pool: list, vcb: float,
             sweep_back: float = 0.0, is_wispy: bool = False) -> None:
        p0 = surface_point_from_angles(head_bvh, head_ctr, az, el)
        if p0 is not None:
            _emit(p0, el, hemi, zone, layer, length_m, width_m, n_rows, sweep_back, uv_pool, vcb, is_wispy)

    def _part(x_m: float, y_m: float, hemi: float, zone: str, layer: int,
              length_m: float, width_m: float, n_rows: int, uv_pool: list, vcb: float,
              sweep_back: float = 0.0, is_wispy: bool = False) -> None:
        res = surface_point_part_line(head_bvh, head_ctr, x_m, y_m, z_top)
        if res is not None:
            _emit(res[0], res[1], hemi, zone, layer, length_m, width_m, n_rows, sweep_back, uv_pool, vcb, is_wispy)

    # --- 1. LAYER 0: SILKY DENSE BASE SHELL (~154 cards, ~48%, vcb 0.33..0.45, UV u<0.50) ---
    for hemi in (-1.0, 1.0):
        # Clean natural center-part foundation (tight shadow crease, Front P95 <= 14.5!)
        for i, el_p in enumerate(np.linspace(0.62, 1.66, 11)):
            x_p = -hemi * 0.0010 if el_p > 0.78 else hemi * 0.0002
            z_t = "inner_curtain" if el_p < 0.86 else ("curtain_bang" if el_p < 1.28 else "side_sweep")
            sb = float(np.clip((el_p - 0.64) / 0.82, 0.0, 1.0))
            ln = 0.084 if z_t == "inner_curtain" else (0.108 if z_t == "curtain_bang" else 0.114)
            uv_p = UV_BASE_THICK if el_p >= 0.82 else (UV_BASE_THICK + UV_BASE_LAYERED)
            _part(x_p, float(el_p), hemi, z_t, 0, length_m=ln,
                  width_m=0.025, n_rows=12, uv_pool=uv_p, vcb=float(rng.uniform(0.34, 0.44)), sweep_back=sb)
        # Staggered upper-forehead curtain reinforcement (3 per side -> lush coverage, low Front overdraw!)
        for j, (x_off, el_b, ln_b) in enumerate([
            (0.014, 0.80, 0.096), (0.030, 0.78, 0.100), (0.048, 0.72, 0.098),
        ]):
            _part(hemi * x_off, el_b, hemi, "curtain_bang" if x_off >= 0.022 else "inner_curtain", 0, length_m=ln_b,
                  width_m=0.024, n_rows=11, uv_pool=UV_BASE_THICK if j < 2 else UV_BASE_LAYERED,
                  vcb=float(rng.uniform(0.34, 0.44)), sweep_back=0.22 + 0.18 * j)
        # Mid-crown (Tier 1 thick) -> lower temple & over-ear sweep (drapes smoothly to upper ear rim!)
        for tier_i, el_base in enumerate((1.24, 0.92, 0.63, 0.56)):
            a_start = 0.26 + 0.08 * tier_i if tier_i < 3 else 1.28
            a_end = 1.88 if tier_i >= 2 else 1.84
            n_t = 7 if tier_i < 3 else 6
            uv_t = UV_BASE_THICK if tier_i < 2 else UV_BASE_LAYERED
            for a_abs in np.linspace(a_start, a_end, n_t):
                z_t = "curtain_bang" if a_abs < 0.62 and el_base < 1.0 else "side_sweep"
                _ang(hemi * float(a_abs), el_base + float(rng.uniform(-0.012, 0.012)), hemi, z_t, 0,
                     length_m=(0.102 - 0.004 * tier_i) if tier_i < 3 else 0.088, width_m=0.025, n_rows=10,
                     uv_pool=uv_t, vcb=float(rng.uniform(0.33, 0.45)), sweep_back=0.58)
        # Pre-auricular & tapered sideburn draping cleanly straight down right in front of the ear (0 ear kinks!)
        for j, a_abs in enumerate(np.linspace(1.16, 1.33, 4)):
            _ang(hemi * float(a_abs), 0.52 - 0.02 * (j % 2), hemi, "sideburn", 0,
                 length_m=0.068 - 0.004 * j, width_m=0.019, n_rows=8, uv_pool=UV_BASE_LAYERED, vcb=float(rng.uniform(0.36, 0.44)))

    for el_r, n_c, ln_r, w_r, uv_b in [
        (1.48, 7, 0.102, 0.025, UV_BASE_THICK), (1.30, 10, 0.098, 0.025, UV_BASE_THICK),
        (0.96, 13, 0.094, 0.024, UV_BASE_THICK), (0.62, 16, 0.088, 0.024, UV_BASE_THICK + UV_BASE_LAYERED),
        (0.28, 16, 0.078, 0.022, UV_BASE_LAYERED), (-0.02, 13, 0.064, 0.019, UV_BASE_LAYERED),
    ]:
        for a in np.linspace(1.94, 2.0 * math.pi - 1.94, n_c):
            az = float(a - 2.0 * math.pi if a > math.pi else a) + float(rng.uniform(-0.016, 0.016))
            _ang(az, el_r + float(rng.uniform(-0.02, 0.02)), 1.0 if az >= 0 else -1.0,
                 "back_occiput", 0, length_m=ln_r, width_m=w_r, n_rows=9,
                 uv_pool=uv_b, vcb=float(rng.uniform(0.33, 0.45)))

    # --- 2. LAYER 1: SCULPTED HERO CURTAIN & LAYERED BREAKUP (~104 cards, ~34%, vcb 0.56..0.68) ---
    for hemi in (-1.0, 1.0):
        for i, el_p in enumerate(np.linspace(0.64, 1.62, 10)):
            x_p = hemi * (0.0014 if el_p < 1.12 else 0.0010)
            z_t = "inner_curtain" if el_p < 0.88 else ("curtain_bang" if el_p < 1.30 else "side_sweep")
            sb = float(np.clip((el_p - 0.66) / 0.78, 0.0, 1.0))
            ln = 0.086 if z_t == "inner_curtain" else (0.108 if z_t == "curtain_bang" else 0.114)
            _part(x_p, float(el_p), hemi, z_t, 1, length_m=ln, width_m=0.020, n_rows=12,
                  uv_pool=UV_CLUMP_HERO if el_p < 1.30 else UV_CLUMP_TEX,
                  vcb=float(rng.uniform(0.56, 0.68)), sweep_back=sb)
        # Sculpted eyebrow-framing hero curtain locks (Tier 3A crisp silky locks)
        for i, (x_off, el_b, z_t) in enumerate([
            (0.016, 0.74, "inner_curtain"), (0.034, 0.74, "curtain_bang"), (0.052, 0.68, "curtain_bang"),
        ]):
            _part(hemi * x_off, el_b, hemi, z_t, 1,
                  length_m=0.088 + 0.006 * i, width_m=0.019, n_rows=11,
                  uv_pool=UV_CLUMP_HERO, vcb=float(rng.uniform(0.58, 0.67)), sweep_back=0.24 + 0.20 * i)
        for tier_i, el_base in enumerate((1.14, 0.84, 0.62, 0.56)):
            a_s = 0.34 + 0.08 * tier_i if tier_i < 3 else 1.34
            a_e = 1.86 if tier_i >= 2 else 1.80
            n_t = 6 if tier_i < 3 else 5
            for a_abs in np.linspace(a_s, a_e, n_t):
                _ang(hemi * float(a_abs), el_base + float(rng.uniform(-0.012, 0.012)), hemi, "side_sweep", 1,
                     length_m=(0.098 - 0.005 * tier_i) if tier_i < 3 else 0.084, width_m=0.019, n_rows=10,
                     uv_pool=UV_CLUMP_HERO if tier_i < 2 else UV_CLUMP_TEX, vcb=float(rng.uniform(0.56, 0.68)))
        for j, a_abs in enumerate((1.16, 1.24, 1.32)):
            _ang(hemi * a_abs, 0.52, hemi, "sideburn", 1, length_m=0.064 - 0.004 * j, width_m=0.016, n_rows=8,
                 uv_pool=UV_CLUMP_TEX, vcb=0.62)

    for el_r, n_c, ln_r, uv_c in [
        (1.46, 5, 0.102, UV_CLUMP_HERO), (1.20, 8, 0.100, UV_CLUMP_HERO),
        (0.82, 11, 0.094, UV_CLUMP_HERO + UV_CLUMP_TEX),
        (0.44, 12, 0.084, UV_CLUMP_TEX), (0.08, 11, 0.068, UV_CLUMP_TEX),
    ]:
        for a in np.linspace(2.02, 2.0 * math.pi - 2.02, n_c):
            az = float(a - 2.0 * math.pi if a > math.pi else a) + float(rng.uniform(-0.018, 0.018))
            _ang(az, el_r + float(rng.uniform(-0.02, 0.02)), 1.0 if az >= 0 else -1.0,
                 "back_occiput", 1, length_m=ln_r, width_m=0.017, n_rows=10,
                 uv_pool=uv_c, vcb=float(rng.uniform(0.56, 0.68)))

    # --- 3. LAYER 2: HAIRLINE TRANSITIONS (Tier 4A) & SILHOUETTE FLYAWAYS (Tier 4B) (~46 cards, ~15%) ---
    for hemi in (-1.0, 1.0):
        for i, el_p in enumerate(np.linspace(0.70, 1.42, 5)):
            x_p = hemi * (0.003 + 0.003 * (i % 2))
            z_t = "curtain_bang" if i < 3 else "side_sweep"
            _part(x_p, float(el_p), hemi, z_t, 2,
                  length_m=(0.080 if i < 3 else 0.094) + float(rng.uniform(-0.004, 0.005)), width_m=0.015, n_rows=11,
                  uv_pool=UV_TRANSITION if i < 3 else UV_FLYAWAY,
                  vcb=float(rng.uniform(0.84, 0.95)), sweep_back=0.28 + i / 6.0, is_wispy=True)
        for i, a_abs in enumerate(np.linspace(0.52, 1.74, 7)):
            el = 1.18 - 0.44 * (i % 3) / 2.0 + float(rng.uniform(-0.02, 0.02))
            _ang(hemi * float(a_abs), el, hemi, "side_sweep", 2,
                 length_m=0.078 + float(rng.uniform(-0.005, 0.005)), width_m=0.014, n_rows=9,
                 uv_pool=UV_FLYAWAY, vcb=float(rng.uniform(0.85, 0.96)), is_wispy=True)

    for el_r, n_c, ln_r in [(1.02, 6, 0.094), (0.50, 8, 0.084), (0.04, 8, 0.068)]:
        for a in np.linspace(2.04, 2.0 * math.pi - 2.04, n_c):
            az = float(a - 2.0 * math.pi if a > math.pi else a) + float(rng.uniform(-0.016, 0.016))
            _ang(az, el_r, 1.0 if az >= 0 else -1.0, "back_occiput", 2,
                 length_m=ln_r, width_m=0.011, n_rows=9,
                 uv_pool=UV_TRANSITION if el_r < 0.2 else UV_FLYAWAY,
                 vcb=float(rng.uniform(0.84, 0.95)), is_wispy=True)

    verts_arr = np.array(verts, dtype=np.float64)
    deconflict_coplanar_faces(verts_arr, faces, vert_card, head_ctr)
    return {
        "verts": verts_arr,
        "norms": np.array(norms, dtype=np.float64),
        "faces": faces,
        "uvs": uvs,
        "vcols": vcols,
        "card_count": card_count,
    }
