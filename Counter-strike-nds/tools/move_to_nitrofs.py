#!/usr/bin/env python3
"""Move the big files of data/ to nitrofs/data/ (run it once, from anywhere).

The files of data/ are inside the binary of the game, so always in the RAM:
the models, textures and minimaps of all the maps, all the gun images, the
map selection images... about 1.1 MB of the 4 MB of the DS. On Mirage, there
was not even 12 KB left for the image of a gun (the gun in the hands didn't
change). The files of nitrofs/data are in the NDS file too, but they are read
only when they are used (see source/engine/cs_files.h).

    python3 tools/move_to_nitrofs.py

The tools now write these files to nitrofs/data directly (make_textures.py,
make_map_textures.py, make_map_ui.py). The new map models (obj2dl) and
tools/make_static_model.py: write them to nitrofs/data too.

If NitroFS doesn't work with a loader, copy nitrofs/data to the SD card as
cs_data (like the sound bank: soundbank.bin at the root of the SD card).
"""
import os
import shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, "data")
NITRO_DATA = os.path.join(ROOT, "nitrofs", "data")

FILES = [
    # Models of the maps (only the current map is loaded)
    "m_Dust2Part0", "m_Dust2Part1", "m_Dust2Part2", "m_Dust2Part3", "m_Dust2Part4",
    "m_Dust2Part5", "m_Dust2Part6", "m_tutorialMap", "m_Dust2_2x2Part3", "m_Dust2_2x2Part4",
    "m_Aim_MapPart0", "m_Aim_MapPart1", "m_Aim_MapPart2", "m_2000Part0", "m_2000Part1",
    "m_FySnowPart0", "m_FySnowPart1", "m_MiragePart0", "m_MiragePart1", "m_MiragePart2",
    "m_MiragePart3", "m_MiragePart4", "m_MiragePart5",
    # Textures and minimaps of the maps
    "texMap_Dust2", "texMap_General_Map", "MapUI_Dust2", "MapUI_General", "MapUI_Mirage",
    # Map selection images
    "tex_map_image_dust2", "tex_map_image_tutorial", "tex_map_image_dust2_2x2",
    "tex_map_image_aim", "tex_map_image_2000", "tex_map_image_fysnow", "tex_map_image_mirage",
    # Guns, grenades, equipment (gun in the hands, shop)
    "knifect", "glock18", "uspsilencer", "p228", "deagle", "elite", "fivesevent",
    "m3super90", "xm1014", "m249", "mac10", "tmp", "mp5", "ump45", "p90", "famas",
    "galil", "ak47", "scout", "m4a1", "aug", "sg552", "sg550", "awp", "g3sg1",
    "fraggrenade", "smokegrenade", "flashthrowed", "c4", "defuser", "kevlar", "kevlar_helmet",
    # Hostage (only on the hostage maps)
    "obj_Hostage", "tex_Hostage",
]


def main():
    os.makedirs(NITRO_DATA, exist_ok=True)
    moved = already = 0
    missing = []
    for name in FILES:
        source = os.path.join(DATA, name + ".bin")
        target = os.path.join(NITRO_DATA, name + ".bin")
        if os.path.exists(source):
            shutil.move(source, target)
            moved += 1
        elif os.path.exists(target):
            already += 1
        else:
            missing.append(name)
    print(f"Moved: {moved}, already in nitrofs/data: {already}")
    if missing:
        print("Not found (needed by the game!): " + ", ".join(missing))
    # The old build files of the moved data (headers, objects)
    print("Run 'make clean' before 'make'.")


if __name__ == "__main__":
    main()
