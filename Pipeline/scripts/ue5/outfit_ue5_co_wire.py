"""Idempotent, set-agnostic UE 5.9 Mutable CO graph wiring for CO_MurimBase_Male & CO_MurimBase_Female.
Wires 4-LOD outfit slots, 3D SM_ClipVol_* (LOD 0-3), Fit_UnderRobe / Fit_OverTorso cross-set morphs,
Child Objects (UCustomizableObjectNodeObjectChild) with shared ClipMorph modifiers, FullFaceHelmet hide switches,
Upper/Lower Dye + Fabric Variation params, and synchronous compile.
Exports: wire_outfit_into_cos.
"""
from __future__ import annotations

import re
from typing import Any

UV_DATA = "(bInitialized=True,LocalUVDensities[0]=150.000000,LocalUVDensities[1]=150.000000,LocalUVDensities[2]=150.000000,LocalUVDensities[3]=150.000000)"
UV_PACK = "((MaxGridSizeX=Value_4,MaxGridSizeY=Value_4),(MaxGridSizeX=Value_4,MaxGridSizeY=Value_4),(MaxGridSizeX=Value_4,MaxGridSizeY=Value_4),(MaxGridSizeX=Value_4,MaxGridSizeY=Value_4))"
HEAD_HIDE_PINS = (
    "LOD 0 - Section 1 - Mesh", "LOD 0 - Section 2 - Mesh", "LOD 0 - Section 3 - Mesh",
    "LOD 0 - Section 4 - Mesh", "LOD 0 - Section 5 - Mesh",
    "LOD 2 - Section 1 - Mesh", "LOD 3 - Section 1 - Mesh",
)


def _props_map(ni: Any) -> dict[str, str]:
    out: dict[str, str] = {}
    for item in ni.properties:
        k = getattr(item, "name", None) or getattr(item, "property_name", None)
        v = getattr(item, "value", None)
        if v is None:
            v = getattr(item, "property_value", "")
        if k is not None:
            out[str(k)] = str(v)
    return out


def _get_pin(co_sub: Any, co: Any, node_name: str, direction: str, name_hint: str | None = None) -> str:
    ni = co_sub.get_node_info(co, node_name)
    for p in ni.pins:
        if str(p.direction) == direction and (name_hint is None or str(p.name) == name_hint):
            return f"{node_name}.{p.name}"
    if name_hint is None:
        for p in ni.pins:
            if str(p.direction) == direction:
                return f"{node_name}.{p.name}"
    raise RuntimeError(f"{direction} pin '{name_hint}' not found on {node_name}")


def _pin_linked(co_sub: Any, co: Any, node_name: str, pin_name: str) -> bool:
    ni = co_sub.get_node_info(co, node_name)
    return any(str(p.name) == pin_name and bool(p.linked_pin_paths) for p in ni.pins)


def _add_node(co_sub: Any, co: Any, cls_name: str, x: float, y: float, props: dict[str, str] | None = None) -> str:
    import unreal

    ni = co_sub.add_node(co, cls_name, props or {}, unreal.Vector2D(float(x), float(y)))
    if not ni or not ni.name:
        raise RuntimeError(f"Failed add_node({cls_name}, {props})")
    return str(ni.name)


def _ensure_enum_option(co_sub: Any, co: Any, enum_node: str, option_name: str, sw_nodes: list[str]) -> None:
    ni = co_sub.get_node_info(co, enum_node)
    pm = _props_map(ni)
    vals = re.findall(r'Name="([^"]+)"', pm.get("Values", ""))
    if option_name not in vals:
        vals.append(option_name)
        encoded = "(" + ",".join(f'(Name="{v}")' for v in vals) + ")"
        co_sub.set_node_properties(co, enum_node, {"Values": encoded})
    enum_out = _get_pin(co_sub, co, enum_node, "Output")
    for sw_name in sw_nodes:
        sni = co_sub.get_node_info(co, sw_name)
        in_names = [str(p.name) for p in sni.pins if str(p.direction) == "Input"]
        if option_name not in in_names:
            sp_in = f"{sw_name}.Switch Parameter"
            co_sub.remove_link(co, enum_out, sp_in)
            co_sub.add_link(co, enum_out, sp_in)


def _scan_co(co_sub: Any, co: Any) -> dict[str, Any]:
    gi = co_sub.get_graph_info(co)
    enums, groups, all_info = {}, {}, {}
    base_shape_pin = target_shape_pin = render_base_sk = None
    feet_cms, hands_cms = [], []
    min_y = -4800

    for n in gi.nodes:
        cls = str(n.node_type)
        if cls in ("UCustomizableObjectNodeFloatParameter", "UCustomizableObjectNodeColorParameter", "UCustomizableObjectNodeCurve", "UCustomizableObjectNodeFloatArithmeticOp"):
            continue
        ni = co_sub.get_node_info(co, n.name)
        pm = _props_map(ni)
        min_y = min(min_y, int(ni.position.y))
        all_info[str(n.name)] = (cls, ni, pm)
        if cls == "UCustomizableObjectNodeEnumParameter":
            pn = pm.get("ParameterName", "")
            if pn in ("Outfit_Torso", "Outfit_Head", "Outfit_Legs", "ClothingReshape", "EyebrowsStyle"):
                enums[pn] = str(n.name)
        elif cls == "UCustomizableObjectNodeObjectGroup":
            groups[pm.get("GroupName", "")] = str(n.name)
        elif cls == "UCustomizableObjectNodeSkeletalMesh" and int(ni.position.y) == -1000:
            render_base_sk = str(n.name)
        elif cls == "UCONodeSkeletalMeshReshape" and int(ni.position.y) < 0 and base_shape_pin is None:
            for p in ni.pins:
                if str(p.name) == "Base Shape" and p.linked_pin_paths:
                    base_shape_pin = str(p.linked_pin_paths[0])
                elif str(p.name) == "Target Shape" and p.linked_pin_paths:
                    target_shape_pin = str(p.linked_pin_paths[0])
        elif cls == "UCustomizableObjectNodeModifierClipMorph":
            req = pm.get("RequiredTags", "")
            if "Pants" in req and len(feet_cms) < 2:
                feet_cms.append(str(n.name))
            elif "NormalSleeves" in req and len(hands_cms) < 2:
                hands_cms.append(str(n.name))

    def sw_for(en: str) -> list[tuple[str, Any, dict[str, str]]]:
        return [
            (nm, ni, pm) for nm, (c, ni, pm) in all_info.items()
            if c == "UCONodeSwitch" and any(
                str(p.name) == "Switch Parameter" and any(str(x).startswith(en + ".") for x in p.linked_pin_paths)
                for p in ni.pins
            )
        ]

    return {
        "enums": enums, "groups": groups, "all_info": all_info,
        "base_shape": base_shape_pin, "target_shape": target_shape_pin, "render_base": render_base_sk,
        "feet_cms": feet_cms, "hands_cms": hands_cms, "base_y": min_y - 900,
        "torso_sws": sw_for(enums["Outfit_Torso"]),
        "head_sws": sw_for(enums["Outfit_Head"]),
        "legs_sws": sw_for(enums["Outfit_Legs"]),
        "brow_sws": sw_for(enums["EyebrowsStyle"]) if "EyebrowsStyle" in enums else [],
    }


def _build_slot_chain(
    co_sub: Any, co: Any, ctx: dict[str, Any], outfit: str, g_tok: str, slot: str,
    sec_count: int, tags_str: str, base_y: int, morph_name: str = "", rigid_no_reshape: bool = False
) -> str:
    sk_asset = f"/Game/MurimSim/Outfits/{outfit}/Meshes/SK_{g_tok}_{slot}_{outfit}.SK_{g_tok}_{slot}_{outfit}"
    mi_asset = f"/Script/Engine.MaterialInstanceConstant'/Game/MurimSim/Outfits/{outfit}/Materials/MI_{outfit}_{slot}.MI_{outfit}_{slot}'"
    sk_n = _add_node(co_sub, co, "UCustomizableObjectNodeSkeletalMesh", -1800, base_y, {"SkeletalMesh": sk_asset})
    mk_n = _add_node(co_sub, co, "UCONodeSkeletalMeshMake_V2", -880, base_y)
    for _ in range(3):
        co_sub.add_pin(co, mk_n)

    for s_idx in range(sec_count):
        for lod_in, lod_out, max_lod, dy in ((0, "LOD 0", "2", 0), (2, "LOD 3", "-1", 340)):
            sec = _add_node(co_sub, co, "UCONodeSkeletalMeshSection", -1320, base_y + dy + s_idx * 160, {
                "Material": mi_asset, "MaxLOD": max_lod, "Tags": tags_str,
                "TextureParametersMode": "Passthrough", "UVChannelData": UV_DATA, "UVPackagingSettings": UV_PACK,
            })
            co_sub.add_link(co, _get_pin(co_sub, co, sk_n, "Output", f"LOD {lod_in} - Section {s_idx} - Mesh"), _get_pin(co_sub, co, sec, "Input", "Mesh_Input_Pin"))
            co_sub.add_link(co, _get_pin(co_sub, co, sec, "Output", "Mesh Section_Output_Pin"), _get_pin(co_sub, co, mk_n, "Input", lod_out))

    pre_pin = _get_pin(co_sub, co, mk_n, "Output", "Skeletal Mesh")
    if morph_name:
        fc = _add_node(co_sub, co, "UCustomizableObjectNodeFloatConstant", -860, base_y + 120, {"Value": "1.0"})
        fm = _add_node(co_sub, co, "UCONodeSkeletalMeshMorph", -640, base_y, {"MorphTargetName": morph_name})
        co_sub.add_link(co, pre_pin, _get_pin(co_sub, co, fm, "Input", "Skeletal Mesh"))
        co_sub.add_link(co, _get_pin(co_sub, co, fc, "Output"), _get_pin(co_sub, co, fm, "Input", "Factor"))
        fsw = _add_node(co_sub, co, "UCONodeSwitch", -460, base_y, {"PinType": "skeletalMesh"})
        co_sub.add_link(co, _get_pin(co_sub, co, ctx["enums"]["Outfit_Torso"], "Output"), _get_pin(co_sub, co, fsw, "Input", "Switch Parameter"))
        fm_out = _get_pin(co_sub, co, fm, "Output", "Skeletal Mesh")
        for p in co_sub.get_node_info(co, fsw).pins:
            if str(p.direction) == "Input" and str(p.name) != "Switch Parameter":
                co_sub.add_link(co, pre_pin if str(p.name) == "None" else fm_out, f"{fsw}.{p.name}")
        pre_pin = _get_pin(co_sub, co, fsw, "Output", "Skeletal Mesh")

    if rigid_no_reshape:
        return pre_pin
    rs = _add_node(co_sub, co, "UCONodeSkeletalMeshReshape", -260, base_y, {
        "bReshapeVertices": "True", "bRecomputeNormals": "True",
        "bApplyLaplacianSmoothing": "False", "VertexColorUsage": "(R=MaskWeight)",
    })
    co_sub.add_link(co, pre_pin, _get_pin(co_sub, co, rs, "Input", "Base Skeletal Mesh"))
    co_sub.add_link(co, ctx["base_shape"], _get_pin(co_sub, co, rs, "Input", "Base Shape"))
    co_sub.add_link(co, ctx["target_shape"], _get_pin(co_sub, co, rs, "Input", "Target Shape"))
    msw = _add_node(co_sub, co, "UCONodeSwitch", 40, base_y, {"PinType": "skeletalMesh"})
    co_sub.add_link(co, _get_pin(co_sub, co, ctx["enums"]["ClothingReshape"], "Output"), _get_pin(co_sub, co, msw, "Input", "Switch Parameter"))
    co_sub.add_link(co, _get_pin(co_sub, co, rs, "Output", "Skeletal Mesh"), _get_pin(co_sub, co, msw, "Input", "On"))
    co_sub.add_link(co, pre_pin, _get_pin(co_sub, co, msw, "Input", "Off"))
    return _get_pin(co_sub, co, msw, "Output", "Skeletal Mesh")


def _wire_one_co(co_sub: Any, co_path: str, g_tok: str, plan: dict[str, Any], imp_res: dict[str, Any]) -> dict[str, Any]:
    import unreal

    co = unreal.load_asset(co_path)
    assert co is not None, f"CO not found: {co_path}"
    outfit = plan["outfit"]
    ctx = _scan_co(co_sub, co)
    meshes_meta = imp_res["meshes"]
    cv_by_slot = {c["slot"]: c["name"] for c in plan["clipvols"] if c["gender"] == g_tok}

    torso_main = legs_main = head_main = None
    torso_clips, legs_clips, fit_sws = [], [], []
    for nm, ni, pm in ctx["torso_sws"]:
        pt = pm.get("PinType", "").lower()
        if pt == "mesh":
            src = next((str(p.linked_pin_paths[0]) for p in ni.pins if str(p.name) == "None" and p.linked_pin_paths), None)
            torso_clips.append((nm, src))
        elif pt == "skeletalmesh":
            outs = next(([str(x) for x in p.linked_pin_paths] for p in ni.pins if str(p.direction) == "Output"), [])
            if any("CONodeSkeletalMeshMerge" in t for t in outs):
                torso_main = nm
            else:
                fit_src = next((str(p.linked_pin_paths[0]) for p in ni.pins if str(p.direction) == "Input" and str(p.name) not in ("Switch Parameter", "None") and p.linked_pin_paths), None)
                if fit_src:
                    fit_sws.append((nm, fit_src))

    for nm, ni, pm in ctx["legs_sws"]:
        pt = pm.get("PinType", "").lower()
        if pt == "mesh":
            src = next((str(p.linked_pin_paths[0]) for p in ni.pins if str(p.name) == "None" and p.linked_pin_paths), None)
            legs_clips.append((nm, src))
        elif pt == "skeletalmesh":
            legs_main = nm

    head_hide_sws = []
    for nm, ni, pm in ctx["head_sws"]:
        none_linked = any(str(p.name) == "None" and p.linked_pin_paths for p in ni.pins)
        ca_linked = any(str(p.name) == "CrimsonAssassin" and p.linked_pin_paths for p in ni.pins)
        if not none_linked and ca_linked and pm.get("PinType", "").lower() == "skeletalmesh":
            head_main = nm
        elif none_linked and ca_linked:
            head_hide_sws.append(nm)

    # Refresh enum parameters & switches for slots present in this outfit
    slot_enums = [("Torso", "Outfit_Torso", [x[0] for x in ctx["torso_sws"]]), ("Head", "Outfit_Head", [x[0] for x in ctx["head_sws"]]), ("Legs", "Outfit_Legs", [x[0] for x in ctx["legs_sws"]])]
    for sl, ep, sws in slot_enums:
        if f"SK_{g_tok}_{sl}_{outfit}" in meshes_meta:
            _ensure_enum_option(co_sub, co, ctx["enums"][ep], outfit, sws)

    wired_slots: list[str] = []
    y_cur = ctx["base_y"]

    # Torso
    t_key = f"SK_{g_tok}_Torso_{outfit}"
    if t_key in meshes_meta and torso_main and not _pin_linked(co_sub, co, torso_main, outfit):
        t_out = _build_slot_chain(co_sub, co, ctx, outfit, g_tok, "Torso", meshes_meta[t_key]["sections"], '("LongRobe","NormalSleeves","TorsoEquipped")', y_cur)
        co_sub.add_link(co, t_out, _get_pin(co_sub, co, torso_main, "Input", outfit))
        for fsw, fsrc in fit_sws:
            if not _pin_linked(co_sub, co, fsw, outfit):
                co_sub.add_link(co, fsrc, _get_pin(co_sub, co, fsw, "Input", outfit))
        if "Torso" in cv_by_slot:
            cv_n = _add_node(co_sub, co, "UCustomizableObjectNodeStaticMesh", -1900, y_cur, {"StaticMesh": f"/Game/MurimSim/Outfits/{outfit}/Masks/ClipVolumes/{cv_by_slot['Torso']}.{cv_by_slot['Torso']}"})
            cv_pin = _get_pin(co_sub, co, cv_n, "Output")
            for idx, (sw_n, bpin) in enumerate(torso_clips):
                cm = _add_node(co_sub, co, "UCONodeClipMeshWithMesh", -1640, -1380 + idx * 420, {"FaceCullStrategy": "AllVerticesCulled"})
                co_sub.add_link(co, bpin, _get_pin(co_sub, co, cm, "Input", "Base Mesh"))
                co_sub.add_link(co, cv_pin, _get_pin(co_sub, co, cm, "Input", "Clip Mesh"))
                co_sub.add_link(co, _get_pin(co_sub, co, cm, "Output", "Mesh"), _get_pin(co_sub, co, sw_n, "Input", outfit))
        wired_slots.append("Torso")
        y_cur -= 800

    # Head (+ FullFaceHelmet vs open-face pass-through on existing HeadSkin/Eyes/Eyebrows hide switches)
    h_key = f"SK_{g_tok}_Head_{outfit}"
    if h_key in meshes_meta and head_main and not _pin_linked(co_sub, co, head_main, outfit):
        h_tags = '("FullFaceHelmet","HideHair","HideBeard")' if plan["full_face_helmet"] else '("ShoulderHead","HideHair","HideBeard")'
        h_morph = "Fit_OverTorso" if "Fit_OverTorso" in meshes_meta[h_key]["morphs"] else ""
        h_out = _build_slot_chain(co_sub, co, ctx, outfit, g_tok, "Head", meshes_meta[h_key]["sections"], h_tags, y_cur, h_morph, rigid_no_reshape=False)
        co_sub.add_link(co, h_out, _get_pin(co_sub, co, head_main, "Input", outfit))
        # Open-face Head must pass HeadSkin/Eyes/Eyebrows through existing FullFaceHelmet switches; FullFaceHelmet leaves them unlinked (hidden)
        if not plan["full_face_helmet"]:
            for hsw in head_hide_sws:
                none_src = next((str(p.linked_pin_paths[0]) for p in co_sub.get_node_info(co, hsw).pins if str(p.name) == "None" and p.linked_pin_paths), None)
                if none_src and not _pin_linked(co_sub, co, hsw, outfit):
                    co_sub.add_link(co, none_src, _get_pin(co_sub, co, hsw, "Input", outfit))
        wired_slots.append("Head")
        y_cur -= 700

    # Legs
    l_key = f"SK_{g_tok}_Legs_{outfit}"
    if l_key in meshes_meta and legs_main and not _pin_linked(co_sub, co, legs_main, outfit):
        l_morph = "Fit_UnderRobe" if "Fit_UnderRobe" in meshes_meta[l_key]["morphs"] else ""
        l_out = _build_slot_chain(co_sub, co, ctx, outfit, g_tok, "Legs", meshes_meta[l_key]["sections"], '("Pants","BaggyPants")', y_cur, l_morph)
        co_sub.add_link(co, l_out, _get_pin(co_sub, co, legs_main, "Input", outfit))
        if "Legs" in cv_by_slot:
            cv_n = _add_node(co_sub, co, "UCustomizableObjectNodeStaticMesh", -1900, y_cur, {"StaticMesh": f"/Game/MurimSim/Outfits/{outfit}/Masks/ClipVolumes/{cv_by_slot['Legs']}.{cv_by_slot['Legs']}"})
            cv_pin = _get_pin(co_sub, co, cv_n, "Output")
            for idx, (sw_n, bpin) in enumerate(legs_clips):
                cm = _add_node(co_sub, co, "UCONodeClipMeshWithMesh", -1400, -1380 + idx * 420, {"FaceCullStrategy": "AllVerticesCulled"})
                co_sub.add_link(co, bpin, _get_pin(co_sub, co, cm, "Input", "Base Mesh"))
                co_sub.add_link(co, cv_pin, _get_pin(co_sub, co, cm, "Input", "Clip Mesh"))
                co_sub.add_link(co, _get_pin(co_sub, co, cm, "Output", "Mesh"), _get_pin(co_sub, co, sw_n, "Input", outfit))
        wired_slots.append("Legs")
        y_cur -= 700

    # Child Object Groups: Outfit_Feet & Outfit_Hands (share proven C++-calibrated ClipMorph modifiers!)
    for slot, grp_name, tags_str, shared_cms in (
        ("Feet", "Outfit_Feet", '("TightBoot")', ctx["feet_cms"]),
        ("Hands", "Outfit_Hands", '("TightGlove")', ctx["hands_cms"]),
    ):
        s_key = f"SK_{g_tok}_{slot}_{outfit}"
        grp = ctx["groups"].get(grp_name)
        if s_key not in meshes_meta or not grp:
            continue
        has_child = any(
            _props_map(co_sub.get_node_info(co, str(lp).split(".")[0])).get("ObjectName") == outfit
            for p in co_sub.get_node_info(co, grp).pins if str(p.name) == "Objects"
            for lp in p.linked_pin_paths
        )
        if has_child:
            continue
        s_out = _build_slot_chain(co_sub, co, ctx, outfit, g_tok, slot, meshes_meta[s_key]["sections"], tags_str, y_cur)
        child_obj = _add_node(co_sub, co, "UCustomizableObjectNodeObjectChild", 17720, y_cur, {"ObjectName": outfit})
        co_sub.add_link(co, _get_pin(co_sub, co, child_obj, "Output", "Object"), _get_pin(co_sub, co, grp, "Input", "Objects"))
        mods_in = _get_pin(co_sub, co, child_obj, "Input", "Modifiers")
        m_merge = _add_node(co_sub, co, "UCONodeModifierMutableSkeletalMeshMerge", 17380, y_cur, {"ParentSkeletalMeshName": "Body"})
        co_sub.add_link(co, s_out, _get_pin(co_sub, co, m_merge, "Input", "Added"))
        co_sub.add_link(co, _get_pin(co_sub, co, m_merge, "Output", "Modifier"), mods_in)
        for cm_n in shared_cms:
            co_sub.add_link(co, f"{cm_n}.Modifier", mods_in)
        if slot in cv_by_slot:
            cv_sm = _add_node(co_sub, co, "UCustomizableObjectNodeStaticMesh", 16900, y_cur + 260, {"StaticMesh": f"/Game/MurimSim/Outfits/{outfit}/Masks/ClipVolumes/{cv_by_slot[slot]}.{cv_by_slot[slot]}"})
            cv_mod = _add_node(co_sub, co, "UCustomizableObjectNodeModifierClipWithMesh", 17380, y_cur + 260, {
                "FaceCullStrategy": "AllVerticesCulled", "RequiredTags": '("BaseBodySkin")', "MultipleTagPolicy": "OnlyOneRequired",
            })
            co_sub.add_link(co, _get_pin(co_sub, co, cv_sm, "Output"), _get_pin(co_sub, co, cv_mod, "Input", "Clip Mesh"))
            co_sub.add_link(co, _get_pin(co_sub, co, cv_mod, "Output", "Modifier"), mods_in)
        wired_slots.append(slot)
        y_cur -= 700

    return {"co": co.get_name(), "wired_slots": wired_slots}


async def wire_outfit_into_cos(plan: dict[str, Any], imp_res: dict[str, Any]) -> dict[str, Any]:
    """Wire outfit into CO_MurimBase_Male & Female, attach Dye/Variation params, compile, and save."""
    import unreal

    co_sub = unreal.get_editor_subsystem(unreal.CustomizableObjectScriptingSubsystem)
    wired: dict[str, Any] = {}
    compiled: dict[str, Any] = {}
    for g_tok in plan["genders"]:
        co_path = plan["co_paths"][g_tok]
        wired[g_tok] = _wire_one_co(co_sub, co_path, g_tok, plan, imp_res)
        co = unreal.load_asset(co_path)
        ok_var = bool(unreal.MurimMutableTestLibrary.wire_outfit_variation_params_on_co(co, not plan["no_compile"]))
        opts = {
            sp: [co.get_enum_parameter_value(sp, i) for i in range(co.get_enum_parameter_num_values(sp))]
            for sp in ("Outfit_Head", "Outfit_Torso", "Outfit_Hands", "Outfit_Legs", "Outfit_Feet")
            if co.contains_parameter(sp)
        }
        compiled[co.get_name()] = {
            "variation_and_compile_ok": ok_var,
            "is_compiled": bool(co.is_compiled()),
            "params": int(co.get_parameter_count()),
            "outfit_options": opts,
        }
    return {"ok": all(v["is_compiled"] for v in compiled.values()) or plan["no_compile"], "wired": wired, "compiled": compiled}
