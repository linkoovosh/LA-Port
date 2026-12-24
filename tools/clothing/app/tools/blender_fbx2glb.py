"""Blender headless: FBX -> GLB. usage: blender -b --factory-startup -P blender_fbx2glb.py -- in.fbx out.glb
Runs only Blender's own importer/exporter (no add-ons, no scripts from the file)."""
import sys

import bpy

args = sys.argv[sys.argv.index('--') + 1:]
src, dst = args[0], args[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=src, use_custom_props=False, use_image_search=False)
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_yup=True, export_apply=True,
                          export_animations=False, export_skins=False, export_morph=False)
print('fbx2glb ok', dst)
