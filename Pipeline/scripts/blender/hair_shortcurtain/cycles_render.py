"""Velvet-Silk Cycles+AgX turnaround preview renderer for ShortCurtain haircard QA.
Exports: render_cycles_turnaround, wire_hair_preview_materials
"""
from __future__ import annotations

import math
from pathlib import Path

import bpy
from mathutils import Vector


def _build_velvet_hair_material(
    mat_name: str, attr_png: Path | None, tang_png: Path | None, cov_power: float = 0.46
) -> bpy.types.Material:
    mat = bpy.data.materials.get(mat_name) or bpy.data.materials.new(mat_name)
    mat.use_nodes = True
    mat.use_backface_culling = False
    if hasattr(mat, "surface_render_method"):
        mat.surface_render_method = "DITHERED"
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (0.018, 0.017, 0.019, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.54
    bsdf.inputs["Specular IOR Level"].default_value = 0.045
    if "Anisotropic" in bsdf.inputs:
        bsdf.inputs["Anisotropic"].default_value = 0.74
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = 0.018
        bsdf.inputs["Coat Roughness"].default_value = 0.48
    if "Sheen Weight" in bsdf.inputs:
        bsdf.inputs["Sheen Weight"].default_value = 0.032
        bsdf.inputs["Sheen Roughness"].default_value = 0.56
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    vcol = nt.nodes.new("ShaderNodeVertexColor")
    vcol.layer_name = "Col"
    sep_vc = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(vcol.outputs["Color"], sep_vc.inputs["Color"])

    if attr_png and attr_png.is_file():
        tex_a = nt.nodes.new("ShaderNodeTexImage")
        img_a = bpy.data.images.load(str(attr_png), check_existing=True)
        img_a.colorspace_settings.name = "Non-Color"
        tex_a.image = img_a
        sep_a = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(tex_a.outputs["Color"], sep_a.inputs["Color"])

        # Alpha = pow(Attr.R, cov_power) * vcol.R
        pw = nt.nodes.new("ShaderNodeMath")
        pw.operation = "POWER"
        pw.inputs[1].default_value = cov_power
        nt.links.new(sep_a.outputs["Red"], pw.inputs[0])
        m_a = nt.nodes.new("ShaderNodeMath")
        m_a.operation = "MULTIPLY"
        nt.links.new(pw.outputs["Value"], m_a.inputs[0])
        nt.links.new(sep_vc.outputs["Red"], m_a.inputs[1])
        nt.links.new(m_a.outputs["Value"], bsdf.inputs["Alpha"])

        # Base color modulation from Attr.G (depth) * vcol.B (3-layer AO)
        mr_g = nt.nodes.new("ShaderNodeMapRange")
        mr_g.inputs["From Min"].default_value = 0.22
        mr_g.inputs["From Max"].default_value = 0.86
        mr_g.inputs["To Min"].default_value = 0.54
        mr_g.inputs["To Max"].default_value = 1.28
        nt.links.new(sep_a.outputs["Green"], mr_g.inputs["Value"])

        m_ao = nt.nodes.new("ShaderNodeMath")
        m_ao.operation = "MULTIPLY"
        nt.links.new(mr_g.outputs["Result"], m_ao.inputs[0])
        nt.links.new(sep_vc.outputs["Blue"], m_ao.inputs[1])

        mix_c = nt.nodes.new("ShaderNodeMix")
        mix_c.data_type = "RGBA"
        mix_c.blend_type = "MULTIPLY"
        mix_c.inputs["Factor"].default_value = 1.0
        mix_c.inputs[6].default_value = (0.022, 0.021, 0.024, 1.0)
        nt.links.new(m_ao.outputs["Value"], mix_c.inputs[7])
        nt.links.new(mix_c.outputs[2], bsdf.inputs["Base Color"])

        # Roughness & Bump
        mr_r = nt.nodes.new("ShaderNodeMapRange")
        mr_r.inputs["From Min"].default_value = 0.20
        mr_r.inputs["From Max"].default_value = 0.88
        mr_r.inputs["To Min"].default_value = 0.64
        mr_r.inputs["To Max"].default_value = 0.46
        nt.links.new(sep_a.outputs["Green"], mr_r.inputs["Value"])
        nt.links.new(mr_r.outputs["Result"], bsdf.inputs["Roughness"])

        bump = nt.nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = 0.40
        bump.inputs["Distance"].default_value = 0.004
        nt.links.new(sep_a.outputs["Green"], bump.inputs["Height"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    return mat


def _build_scalp_material(mat_name: str, scalp_png: Path | None) -> bpy.types.Material:
    mat = bpy.data.materials.get(mat_name) or bpy.data.materials.new(mat_name)
    mat.use_nodes = True
    if hasattr(mat, "surface_render_method"):
        mat.surface_render_method = "DITHERED"
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (0.010, 0.010, 0.011, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.82
    bsdf.inputs["Specular IOR Level"].default_value = 0.02
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    vcol = nt.nodes.new("ShaderNodeVertexColor")
    vcol.layer_name = "Col"
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(vcol.outputs["Color"], sep.inputs["Color"])
    if scalp_png and scalp_png.is_file():
        tex = nt.nodes.new("ShaderNodeTexImage")
        img = bpy.data.images.load(str(scalp_png), check_existing=True)
        img.colorspace_settings.name = "Non-Color"
        tex.image = img
        mul = nt.nodes.new("ShaderNodeMath")
        mul.operation = "MULTIPLY"
        nt.links.new(tex.outputs["Alpha"], mul.inputs[0])
        nt.links.new(sep.outputs["Red"], mul.inputs[1])
        nt.links.new(mul.outputs["Value"], bsdf.inputs["Alpha"])
    else:
        nt.links.new(sep.outputs["Red"], bsdf.inputs["Alpha"])
    return mat


ATLAS_MAT_CONFIG = {
    "l_straight": ("M_HE_Hair_L_Straight_Attr", "T_M_Hair_L_Straight_Attr.png", "T_M_Hair_L_Straight_Tangent.png", 0.48),
    "side_swept_fringe": ("M_HE_Hair_M_SideSweptFringe_Attr", "T_M_Hair_M_SideSweptFringe_Attr.png", "T_M_Hair_M_SideSweptFringe_Tangent.png", 0.46),
}


def wire_hair_preview_materials(tex_dir: Path, atlas_mode: str = "l_straight") -> str:
    """Wire real UE5 hair atlas + ScalpRoot textures onto Blender materials; return hair material name."""
    mat_name, attr_name, tang_name, cov_p = ATLAS_MAT_CONFIG[atlas_mode]
    _build_velvet_hair_material(mat_name, tex_dir / attr_name, tex_dir / tang_name, cov_power=cov_p)
    _build_scalp_material("M_HR_Cycles_ScalpRoot", tex_dir / "T_M_Cycles_ScalpRoot.png")
    return mat_name


def render_cycles_turnaround(
    scene: bpy.types.Scene, hair_obj: bpy.types.Object, head_obj: bpy.types.Object,
    body_obj: bpy.types.Object | None, out_dir: Path, tex_dir: Path, head_ctr: Vector,
    atlas_mode: str = "l_straight",
) -> list[str]:
    """Render 4-view Cycles+AgX studio turnaround (FRONT, 3/4, SIDE, BACK) without mutating head mats."""
    out_dir.mkdir(parents=True, exist_ok=True)
    wire_hair_preview_materials(tex_dir, atlas_mode=atlas_mode)

    # Temporarily assign clean neutral clay skin & clean eye/lash mats during render only (restored cleanly)
    clay_skin = bpy.data.materials.new("_TmpNeutralSkin")
    clay_skin.use_nodes = True
    bsdf_s = clay_skin.node_tree.nodes.get("Principled BSDF")
    if bsdf_s:
        bsdf_s.inputs["Base Color"].default_value = (0.36, 0.25, 0.20, 1.0)
        bsdf_s.inputs["Roughness"].default_value = 0.58
    clay_eye = bpy.data.materials.new("_TmpNeutralEye")
    clay_eye.use_nodes = True
    if bsdf_e := clay_eye.node_tree.nodes.get("Principled BSDF"):
        bsdf_e.inputs["Base Color"].default_value = (0.28, 0.21, 0.17, 1.0)
        bsdf_e.inputs["Roughness"].default_value = 0.50
    clear_mat = bpy.data.materials.new("_TmpClearAccessory")
    clear_mat.use_nodes = True
    nt_c = clear_mat.node_tree
    nt_c.nodes.clear()
    nt_c.links.new(nt_c.nodes.new("ShaderNodeBsdfTransparent").outputs["BSDF"],
                   nt_c.nodes.new("ShaderNodeOutputMaterial").inputs["Surface"])
    saved_mats = []
    for o in [head_obj, body_obj]:
        if o and o.type == "MESH":
            saved_mats.append((o, list(o.data.materials)))
            for i in range(len(o.data.materials)):
                mn = (o.data.materials[i].name.lower() if o.data.materials[i] else "")
                if i == 0 or "skin" in mn or "head" in mn:
                    o.data.materials[i] = clay_skin
                elif any(k in mn for k in ("lash", "edge", "saliva", "cartilage", "lacrimal", "occlusion", "tear", "shell")):
                    o.data.materials[i] = clear_mat
                else:
                    o.data.materials[i] = clay_eye
    hidden_lash = []
    for o in bpy.data.objects:
        if any(k in o.name.lower() for k in ("eyelash", "eye_edge", "saliva", "caruncle")):
            if not o.hide_render:
                o.hide_render = True
                hidden_lash.append(o)

    try:
        from murim_auto_tailor.stage_a_adaptive_bake import _enable_cycles_gpu
        _enable_cycles_gpu(scene)
    except Exception:
        scene.render.engine = "CYCLES"
        scene.cycles.device = "CPU"
    scene.cycles.samples = 28
    scene.cycles.use_denoising = True
    scene.cycles.transparent_max_bounces = 32
    scene.render.resolution_x = 768
    scene.render.resolution_y = 768
    scene.view_settings.view_transform = "AgX"

    # Neutral studio world
    world = bpy.data.worlds.new("_TmpStudioWorld")
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.16, 0.17, 0.19, 1.0)
        bg.inputs["Strength"].default_value = 0.65
    old_world = scene.world
    scene.world = world

    tmp_objs = []
    for nm, loc, energy, sz in [
        ("_TmpKey", (head_ctr.x - 0.85, head_ctr.y - 1.15, head_ctr.z + 0.65), 110.0, 0.75),
        ("_TmpFill", (head_ctr.x + 0.95, head_ctr.y - 0.85, head_ctr.z + 0.25), 55.0, 0.90),
        ("_TmpRim", (head_ctr.x + 0.35, head_ctr.y + 1.10, head_ctr.z + 0.60), 85.0, 0.65),
    ]:
        ld = bpy.data.lights.new(nm, "AREA")
        ld.energy, ld.size = energy, sz
        lo = bpy.data.objects.new(nm, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (head_ctr - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        tmp_objs.append(lo)

    cd = bpy.data.cameras.new("_TmpCam")
    cd.lens = 85.0
    cam = bpy.data.objects.new("_TmpCam", cd)
    scene.collection.objects.link(cam)
    tmp_objs.append(cam)
    old_cam = scene.camera
    scene.camera = cam

    views = [
        ("01_front.png", 0.0, 0.02),
        ("02_front34.png", -38.0, 0.02),
        ("03_side_left.png", -90.0, 0.02),
        ("04_back.png", 180.0, 0.02),
    ]
    out_files = []
    target = Vector((head_ctr.x, head_ctr.y, head_ctr.z + 0.015))
    dist = 0.68
    for fname, yaw_deg, dz in views:
        ang = math.radians(yaw_deg)
        cam_pos = Vector((target.x + math.sin(ang) * dist, target.y - math.cos(ang) * dist, target.z + dz))
        cam.location = cam_pos
        cam.rotation_euler = (target - cam_pos).to_track_quat("-Z", "Y").to_euler()
        fp = out_dir / fname
        scene.render.filepath = str(fp)
        bpy.ops.render.render(write_still=True)
        out_files.append(str(fp))

    # Restore scene cleanly
    scene.camera = old_cam
    scene.world = old_world
    for o, mats in saved_mats:
        for i, m in enumerate(mats):
            o.data.materials[i] = m
    for o in hidden_lash:
        o.hide_render = False
    for o in tmp_objs:
        bpy.data.objects.remove(o, do_unlink=True)
    bpy.data.worlds.remove(world)
    bpy.data.materials.remove(clay_skin)
    bpy.data.materials.remove(clay_eye)
    bpy.data.materials.remove(clear_mat)
    return out_files
