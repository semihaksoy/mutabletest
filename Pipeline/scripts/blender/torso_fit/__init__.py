"""Reusable opt-in Stage-B sleeved Torso fitting, skinning, and armpit normal-terminator helpers (Blender 5.2).
Exports: anti_crush_sleeve_warp, lift_and_equalize_high_scye_armpit, deflate_upper_arm_balloon_fold_preserving, skin_torso_body_parity, repair_armpit_normal_terminators
"""
from __future__ import annotations

from .armpit_normal_repair import repair_armpit_normal_terminators
from .sleeve_armpit_ops import anti_crush_sleeve_warp, lift_and_equalize_high_scye_armpit
from .torso_skinning_ops import skin_torso_body_parity
from .upper_arm_deflate import deflate_upper_arm_balloon_fold_preserving

__all__ = [
    "anti_crush_sleeve_warp",
    "lift_and_equalize_high_scye_armpit",
    "deflate_upper_arm_balloon_fold_preserving",
    "skin_torso_body_parity",
    "repair_armpit_normal_terminators",
]
