import json
import unreal


def replace_slot_item(character, sub, slot_name, wardrobe_path):
    wi = unreal.load_asset(wardrobe_path)
    if not wi:
        unreal.log_warning(f"Missing wardrobe item: {wardrobe_path}")
        return None
    col = sub.get_preview_collection(character) if sub.is_object_added_for_editing(character) else character.internal_collection
    item_key = col.try_add_item_from_wardrobe_item(slot_name, wi)
    col.default_instance.set_single_slot_selection(slot_name, item_key)
    return item_key


def clear_slot_if_present(character, sub, slot_name):
    try:
        col = sub.get_preview_collection(character) if sub.is_object_added_for_editing(character) else character.internal_collection
        col.default_instance.clear_slot_selection(slot_name)
    except Exception:
        pass


def make_perm_tex(tex, tex_folder, tex_cache):
    if not tex:
        return None
    p = tex.get_path_name()
    if "/Engine/Transient" not in p:
        return tex
    if p in tex_cache:
        return tex_cache[p]
    tname = tex.get_name()
    if not tname.startswith("T_"):
        tname = "T_" + tname
    pkg_path = f"{tex_folder}/{tname}"
    saved = unreal.SabarmatiMetaHumanTools.save_transient_object_as_asset(tex, pkg_path)
    tex_cache[p] = saved
    return saved


def create_mic(mname, mat_folder, parent_path, textures=None, scalars=None, vectors=None):
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    eal = unreal.EditorAssetLibrary
    mel = unreal.MaterialEditingLibrary

    parent = unreal.load_asset(parent_path)
    if not parent:
        raise RuntimeError(f"Failed to load parent material: {parent_path}")

    pkg_path = f"{mat_folder}/{mname}"
    if eal.does_asset_exist(pkg_path):
        eal.delete_asset(pkg_path)
    mic = asset_tools.create_asset(
        mname, mat_folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()
    )
    if not mic:
        return None
    mel.set_material_instance_parent(mic, parent)
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mic, k, float(v))
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mic, k, v)
    for k, t in (textures or {}).items():
        if t:
            mel.set_material_instance_texture_parameter_value(mic, k, t)
    mel.update_material_instance(mic)
    eal.save_loaded_asset(mic, False)
    return mic


def build_character(name, preset_path, slots, skin_tint, iris_brightness, alt_hair_path=None):
    sub = unreal.get_editor_subsystem(unreal.MetaHumanCharacterEditorSubsystem)
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    eal = unreal.EditorAssetLibrary

    dest_base = f"/Game/Sabarmati/MetaHumans/{name}"
    for sub_dir in ["Cloth", "Materials", "Textures", "Grooms"]:
        dir_path = f"{dest_base}/{sub_dir}"
        if eal.does_directory_exist(dir_path):
            eal.delete_directory(dir_path)

    preset = unreal.load_asset(preset_path)
    if not preset:
        raise RuntimeError(f"Failed to load preset: {preset_path}")

    ch_path = f"{dest_base}/CH_{name}"
    if eal.does_asset_exist(ch_path):
        eal.delete_asset(ch_path)
    ch = asset_tools.duplicate_asset(f"CH_{name}", dest_base, preset)

    sub.try_add_object_to_edit(ch)
    # Remove any default outfit (DefaultGarment triggers 4K textures & broken Dataflow in -game)
    clear_slot_if_present(ch, sub, "Outfits")
    for slot_name, wardrobe_path in slots.items():
        replace_slot_item(ch, sub, slot_name, wardrobe_path)

    sub.assemble_for_preview(ch)
    eal.save_loaded_asset(ch, False)

    actor = sub.spawn_meta_human_actor(ch)
    if not actor:
        sub.remove_object_to_edit(ch)
        raise RuntimeError(f"Failed to spawn preview actor for {name}")

    tex_folder = f"{dest_base}/Textures"
    mat_folder = f"{dest_base}/Materials"
    groom_folder = f"{dest_base}/Grooms"
    tex_cache = {}
    summary = {"meshes": {}, "grooms": {}, "textures": {}}
    saved_face = None

    unified_body_skel = unreal.load_asset(
        "/Game/MetaHumans/Common/Female/Medium/NormalWeight/Body/metahuman_base_skel.metahuman_base_skel"
    )
    default_spec = unreal.load_asset(
        "/Game/MetaHumans/Common/Textures/T_Default_Masks_SpecRoughMetal.T_Default_Masks_SpecRoughMetal"
    )
    default_ao = unreal.load_asset(
        "/Game/MetaHumans/Common/Face/Textures/Simplified/T_MH_BentNormal_Reduced_AO.T_MH_BentNormal_Reduced_AO"
    )
    default_teeth_occ = unreal.load_asset(
        "/Game/MetaHumans/Common/Face/Textures/Simplified/T_Teeth_mouthOcc.T_Teeth_mouthOcc"
    )
    body_bc = unreal.load_asset("/Game/MetaHumans/Kellan/Body/Textures/T_Body_BaseColor.T_Body_BaseColor")
    body_n = unreal.load_asset("/Game/MetaHumans/Kellan/Body/Textures/T_Body_Normal.T_Body_Normal")
    body_s = unreal.load_asset("/Game/MetaHumans/Kellan/Body/Textures/T_Body_Specular.T_Body_Specular")

    mi_teeth = unreal.load_asset("/Game/MetaHumans/Kellan/Face/Materials/MI_Teeth_Simplified.MI_Teeth_Simplified")
    mi_eye_occ = unreal.load_asset("/Game/MetaHumans/Common/Face/Materials/MI_EyeOcclusion_Inst.MI_EyeOcclusion_Inst")
    mi_lacrimal = unreal.load_asset("/Game/MetaHumans/Common/Face/Materials/MI_lacrimal_fluid_Inst.MI_lacrimal_fluid_Inst")
    mi_lash_lo = unreal.load_asset("/Game/MetaHumans/Kellan/Materials/M_EyelashLowerLODs_Inst.M_EyelashLowerLODs_Inst")
    mi_lash_hi = unreal.load_asset("/Game/MetaHumans/Kellan/Materials/M_EyeLash_HigherLODs_Inst.M_EyeLash_HigherLODs_Inst")
    m_hide = unreal.load_asset("/MetaHumanCharacter/Materials/M_Hide.M_Hide")

    for comp in actor.get_components_by_class(unreal.SkeletalMeshComponent):
        cname = comp.get_name()
        sm = comp.get_skeletal_mesh_asset()
        if not sm:
            continue
        sm_name = f"SKM_{name}_{cname}"
        sm_path = f"{dest_base}/{sm_name}"
        if eal.does_asset_exist(sm_path):
            eal.delete_asset(sm_path)
        saved_sm = asset_tools.duplicate_asset(sm_name, dest_base, sm)

        if cname == "Body":
            if unified_body_skel and hasattr(unreal.SabarmatiMetaHumanTools, "assign_skeletal_mesh_skeleton"):
                unreal.SabarmatiMetaHumanTools.assign_skeletal_mesh_skeleton(saved_sm, unified_body_skel)
            # The preview body material points at the shared MetaHuman skin library, not at
            # Kellan's darker body maps. Use that light neutral skin as the substrate so the
            # tint below produces a believable South Asian complexion instead of charcoal.
            body_textures = {
                "BaseColor": unreal.load_asset(
                    "/MetaHumanCharacter/Optional/BodyTextures/T_Skin_V2_Body_BC.T_Skin_V2_Body_BC"),
                "Normal": unreal.load_asset(
                    "/MetaHumanCharacter/Optional/BodyTextures/SurfaceDetail/T_Chr0018_Body_N.T_Chr0018_Body_N"),
                "Specular": body_s,
            }
            body_textures = {k: v for k, v in body_textures.items() if v}
            summary["body_params"] = sorted(body_textures)
            # The preview actor's body material already carries the preset's complexion,
            # subsurface profile, freckles and makeup routing. Duplicate that material
            # instead of rebuilding a simplified one, so the shipped resident reads like the
            # MetaHuman the artist approved rather than a grey, under-shaded approximation.
            skeletal_mats = list(saved_sm.materials)
            saved_body_mats = []
            for idx, mat in enumerate(comp.get_materials()):
                if not mat or idx >= len(skeletal_mats):
                    continue
                mat_name = f"MI_{name}_Body_{idx}"
                mat_path = f"{mat_folder}/{mat_name}"
                if eal.does_asset_exist(mat_path):
                    eal.delete_asset(mat_path)
                dup = asset_tools.duplicate_asset(mat_name, mat_folder, mat)
                if dup:
                    eal.save_loaded_asset(dup, False)
                    skeletal_mats[idx].material_interface = dup
                    saved_body_mats.append(dup.get_path_name())
            if not saved_body_mats:
                mi_body = create_mic(
                    f"MI_{name}_Body",
                    mat_folder,
                    "/Game/MetaHumans/Kellan/Body/Materials/MI_BodySynthesized_Simplified.MI_BodySynthesized_Simplified",
                    textures=body_textures,
                    vectors={"BaseColor_ColorCorrect": skin_tint},
                )
                if len(skeletal_mats) > 0 and mi_body:
                    skeletal_mats[0].material_interface = mi_body
            summary["body_materials"] = saved_body_mats
            saved_sm.materials = skeletal_mats

        elif cname == "Face":
            # Save live 1024x1024 synthesized textures from Face MID[0]
            src_mats = comp.get_materials()
            head_mid = src_mats[0] if len(src_mats) > 0 else None
            tex_map = {}
            if isinstance(head_mid, unreal.MaterialInstanceDynamic):
                param_pairs = [
                    ("Basecolor", "BaseColor"),
                    ("Normal", "Normal"),
                    ("Normal Animated Delta wm1", "Normal_WM1"),
                    ("Normal Animated Delta wm2", "Normal_WM2"),
                    ("Normal Animated Delta wm3", "Normal_WM3"),
                    ("Basecolor Animated Delta cm1", "BaseColor_CM1"),
                    ("Basecolor Animated Delta cm2", "BaseColor_CM2"),
                    ("Basecolor Animated Delta cm3", "BaseColor_CM3"),
                ]
                for src_p, dst_p in param_pairs:
                    t = make_perm_tex(head_mid.get_texture_parameter_value(src_p), tex_folder, tex_cache)
                    if t:
                        tex_map[dst_p] = t
                        summary["textures"][dst_p] = {
                            "path": t.get_path_name(),
                            "x": t.blueprint_get_size_x(),
                            "y": t.blueprint_get_size_y(),
                        }
            tex_map["Specular"] = default_spec
            tex_map["BentNormalAO"] = default_ao
            tex_map["TeethMaskOCC"] = default_teeth_occ

            mi_head = create_mic(
                f"MI_{name}_Head",
                mat_folder,
                "/Game/MetaHumans/Kellan/Face/Materials/MI_HeadSynthesized_Simplified_LOD1.MI_HeadSynthesized_Simplified_LOD1",
                textures=tex_map,
                vectors={"BaseColor_ColorCorrect": unreal.LinearColor(1.0, 1.0, 1.0, 1.0)},
            )
            mi_eye = create_mic(
                f"MI_{name}_Eye",
                mat_folder,
                "/Game/MetaHumans/Kellan/Face/Materials/MI_MetaHumanEye_Simplified.MI_MetaHumanEye_Simplified",
                scalars={"IrisBrightness": iris_brightness, "IrisContrast": 1.15},
            )

            skeletal_mats = list(saved_sm.materials)
            for idx, smat in enumerate(skeletal_mats):
                sname = str(smat.material_slot_name)
                if "head_" in sname:
                    smat.material_interface = mi_head
                elif "eyeLeft" in sname or "eyeRight" in sname:
                    smat.material_interface = mi_eye
                elif "teeth" in sname and mi_teeth:
                    smat.material_interface = mi_teeth
                elif "eyeshell" in sname and mi_eye_occ:
                    smat.material_interface = mi_eye_occ
                elif "eyeEdge" in sname and mi_lacrimal:
                    smat.material_interface = mi_lacrimal
                elif "eyelashes_HiLOD" in sname and mi_lash_hi:
                    smat.material_interface = mi_lash_hi
                elif "eyelashes" in sname and mi_lash_lo:
                    smat.material_interface = mi_lash_lo
                elif ("saliva" in sname or "cartilage" in sname) and m_hide:
                    smat.material_interface = m_hide
            saved_sm.materials = skeletal_mats
            saved_face = saved_sm

        ok = eal.save_loaded_asset(saved_sm, False)
        summary["meshes"][cname] = {"asset": saved_sm.get_path_name(), "saved": ok}

    for comp in actor.get_components_by_class(unreal.GroomComponent):
        cname = comp.get_name()
        if cname == "Peachfuzz":
            continue
        ga = comp.get_editor_property("groom_asset")
        ba = comp.get_editor_property("binding_asset")
        if ga and ba:
            gb_name = f"GB_{name}_{cname}"
            gb_path = f"{groom_folder}/{gb_name}"
            if eal.does_asset_exist(gb_path):
                eal.delete_asset(gb_path)
            saved_ba = asset_tools.duplicate_asset(gb_name, groom_folder, ba)
            if saved_ba and saved_face:
                saved_ba.set_editor_property("target_skeletal_mesh", saved_face)
            ok = eal.save_loaded_asset(saved_ba, False) if saved_ba else False
            summary["grooms"][cname] = {
                "groom": ga.get_path_name(),
                "binding": saved_ba.get_path_name() if saved_ba else None,
                "saved": ok,
            }

    if alt_hair_path:
        # The wardrobe mirror offers one long and one cropped cut per resident. Save the
        # alternate groom binding beside the primary one so the runtime can swap strand hair
        # without rebuilding the character in the editor.
        try:
            if actor:
                actor.destroy_actor()
            if replace_slot_item(ch, sub, "Hair", alt_hair_path):
                sub.assemble_for_preview(ch)
                alt_actor = sub.spawn_meta_human_actor(ch)
                if alt_actor:
                    for comp in alt_actor.get_components_by_class(unreal.GroomComponent):
                        if comp.get_name() != "Hair":
                            continue
                        ba = comp.get_editor_property("binding_asset")
                        if ba and saved_face:
                            gb_path = f"{groom_folder}/GB_{name}_HairAlt"
                            if eal.does_asset_exist(gb_path):
                                eal.delete_asset(gb_path)
                            saved_alt = asset_tools.duplicate_asset(f"GB_{name}_HairAlt", groom_folder, ba)
                            if saved_alt:
                                saved_alt.set_editor_property("target_skeletal_mesh", saved_face)
                                ok = eal.save_loaded_asset(saved_alt, False)
                                summary["alt_hair"] = {"asset": saved_alt.get_path_name(), "saved": ok}
                    alt_actor.destroy_actor()
                replace_slot_item(ch, sub, "Hair", slots["Hair"])
                sub.assemble_for_preview(ch)
        except Exception as exc:
            summary["alt_hair"] = {"error": str(exc)}

    sub.remove_object_to_edit(ch)
    return summary


def main():
    report = {}
    # Skin tint calibrates Kellan's lighter Body texture toward each MetaHuman preset's natural complexion
    report["Mira"] = build_character(
        "Mira",
        "/MetaHumanCharacter/Optional/Presets/Asha.Asha",
        {
            "Hair": "/MetaHumanCharacter/Optional/Grooms/Bindings/Hair/WI_Hair_L_Straight.WI_Hair_L_Straight",
            "Eyebrows": "/MetaHumanCharacter/Optional/Grooms/Bindings/Eyebrows/WI_Eyebrows_M_Natural.WI_Eyebrows_M_Natural",
            "Eyelashes": "/MetaHumanCharacter/Optional/Grooms/Bindings/Eyelashes/WI_Eyelashes_L_Curl.WI_Eyelashes_L_Curl",
        },
        unreal.LinearColor(0.82, 0.64, 0.52, 1.0),
        0.22,
        "/MetaHumanCharacter/Optional/Grooms/Bindings/Hair/WI_Hair_M_BobStraight.WI_Hair_M_BobStraight",
    )
    report["Arjun"] = build_character(
        "Arjun",
        "/MetaHumanCharacter/Optional/Presets/Mateo.Mateo",
        {
            "Hair": "/MetaHumanCharacter/Optional/Grooms/Bindings/Hair/WI_Hair_S_Casual.WI_Hair_S_Casual",
            "Eyebrows": "/MetaHumanCharacter/Optional/Grooms/Bindings/Eyebrows/WI_Eyebrows_M_Full.WI_Eyebrows_M_Full",
            "Beard": "/MetaHumanCharacter/Optional/Grooms/Bindings/Beards/WI_Beard_S_Stubble.WI_Beard_S_Stubble",
        },
        unreal.LinearColor(0.66, 0.50, 0.40, 1.0),
        0.24,
        "/MetaHumanCharacter/Optional/Grooms/Bindings/Hair/WI_Hair_S_BuzzCut.WI_Hair_S_BuzzCut",
    )

    report["bp_pawns"] = unreal.SabarmatiMetaHumanTools.create_sabarmati_pawn_blueprints()

    out_path = "/Users/mehulgohil/.gemini/antigravity/brain/d0948513-1af5-4af1-9afa-763566916e28/scratch/mh_build_report.json"
    with open(out_path, "w") as f:
        json.dump(report, f, indent=2)
    unreal.log("Sabarmati MetaHuman build complete: " + out_path)


if __name__ == "__main__":
    main()
