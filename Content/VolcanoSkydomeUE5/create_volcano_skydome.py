"""Import the included sky texture, build an unlit material, and add a sky sphere.

Run from the Unreal Editor with the Python Editor Script Plugin enabled.
Copy this script and volcano_sky_2to1.png into the same folder before running.
"""
import os
import unreal

CONTENT_DIR = "/Game/VolcanoSkydome"
TEXTURE_NAME = "T_VolcanoSky"
MATERIAL_NAME = "M_VolcanoSkydome"
ACTOR_LABEL = "Volcano Skydome"
DOME_SCALE = 20000.0  # Engine basic sphere radius is about 50 cm; dome radius ~10 km.


def ensure_folder(path):
    if not unreal.EditorAssetLibrary.does_directory_exist(path):
        unreal.EditorAssetLibrary.make_directory(path)


def import_sky_texture():
    source = os.path.join(os.path.dirname(__file__), "volcano_sky_2to1.png")
    if not os.path.isfile(source):
        raise RuntimeError("Missing volcano_sky_2to1.png beside this script: " + source)

    ensure_folder(CONTENT_DIR)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", CONTENT_DIR)
    task.set_editor_property("destination_name", TEXTURE_NAME)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    texture_path = CONTENT_DIR + "/" + TEXTURE_NAME
    texture = unreal.load_asset(texture_path)
    if not texture:
        raise RuntimeError("Texture import failed: " + texture_path)
    texture.set_editor_property("srgb", True)
    unreal.EditorAssetLibrary.save_loaded_asset(texture)
    return texture


def create_sky_material(texture):
    material_path = CONTENT_DIR + "/" + MATERIAL_NAME
    material = unreal.load_asset(material_path)
    if not material:
        factory = unreal.MaterialFactoryNew()
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            MATERIAL_NAME, CONTENT_DIR, unreal.Material, factory
        )
    if not material:
        raise RuntimeError("Could not create material: " + material_path)

    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    unreal.MaterialEditingLibrary.delete_all_material_expressions(material)
    sample = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionTextureSample, -400, 0
    )
    sample.set_editor_property("texture", texture)
    connected = unreal.MaterialEditingLibrary.connect_material_property(
        sample, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR
    )
    if not connected:
        raise RuntimeError("Could not connect sky texture to material emissive color")
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material


def place_dome(material):
    # Make reruns predictable by removing the previously generated actor.
    for actor in unreal.EditorLevelLibrary.get_all_level_actors():
        if actor.get_actor_label() == ACTOR_LABEL:
            actor.destroy_actor()

    sphere = unreal.load_asset("/Engine/BasicShapes/Sphere.Sphere")
    if not sphere:
        raise RuntimeError("Could not load the Engine BasicShapes Sphere asset")

    actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.StaticMeshActor, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0)
    )
    if not actor:
        raise RuntimeError("Could not spawn the sky sphere")
    actor.set_actor_label(ACTOR_LABEL)
    actor.set_actor_scale3d(unreal.Vector(DOME_SCALE, DOME_SCALE, DOME_SCALE))
    component = actor.get_editor_property("static_mesh_component")
    component.set_editor_property("static_mesh", sphere)
    component.set_material(0, material)
    # The profile is what gets saved with the level. With collision left on, the game sees the player
    # starting inside a solid ball and moves them out to its surface, 10 km away.
    component.set_collision_profile_name("NoCollision")
    component.set_cast_shadow(False)
    return actor


def main():
    texture = import_sky_texture()
    material = create_sky_material(texture)
    actor = place_dome(material)
    unreal.log("Created volcano skydome: {} using {}".format(actor.get_actor_label(), MATERIAL_NAME))


main()
