// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021-2022, Fewnity - Grégory Machefer
//
// This file is part of Counter Strike Nintendo DS Multiplayer Edition (CS:DS)

#ifndef MAP_H_ /* Include guard */
#define MAP_H_

#include "../main.h"

#include "tex_map_image_dust2_bin.h"
#include "tex_map_image_tutorial_bin.h"
#include "tex_map_image_dust2_2x2_bin.h"
#include "tex_map_image_aim_bin.h"
#include "tex_map_image_2000_bin.h"
#include "tex_map_image_fysnow_bin.h"
#include "tex_map_image_mirage_bin.h"

enum mapEnum
{
    DUST2 = 0,
    TUTORIAL = 1,
    DUST2_2x2 = 2,
    AIM_MAP = 3,
    B2000 = 4,
    FYSNOW = 5,
    MIRAGE = 6,
    DUST2_HOSTAGE = 7, // Dust II with hostages (cs_): data of Dust II, spawns swapped
};

typedef struct //
{
    NE_Model *Model;
    // bool shadowed;
} MapModel;

// Map scenario (the prefix of the map name in Counter-Strike)
enum MapType
{
    MAP_TYPE_OTHER = 0,   // No objective (aim_, fy_, ...)
    MAP_TYPE_DEFUSE = 1,  // de_: bomb defuse
    MAP_TYPE_HOSTAGE = 2, // cs_: hostage rescue (see source/party/hostage.c)
};

typedef struct //
{
    const char *name;
    enum MapType mapType;
    Vector3 allTerroristsSpawns[6];
    Vector3 allCounterTerroristsSpawns[6];
    float startPlayerAngleTerrorists;
    float startPlayerAngleCounterTerrorists;
    int CollisionsCount;
    Wall *AllWallsCollisions;

    int StairsCount;
    Stairs *AllStairs;

    int LaddersCount;
    Ladder *AllLadders;

    int zonesCount;
    Zone *AllZones;
    int BombsTriggersCollisionsCount;
    Site *AllBombsTriggersCollisions;
    int occlusionZoneCount;
    OcclusionZone *AllOcclusionZone;
    int shadowCollisionBoxCount;
    CollisionBox *AllShadowCollisionBox;

    MapModel *models; // Allocated by loadMapModels()
    int modelsCount;
    void *image;
    // void *MapImage;
    int forcePartyMode;

    Vector3 cameraPosition;
    Vector3 cameraLookPosition;
} Map;

#define MAP_COUNT 8
extern Map allMaps[MAP_COUNT];

void AddAllSpawnPoints();
void AddSpawnPoint(int mapIndex, int team, int index, float x, float y, float z);
void SetAngles(int mapIndex, float terroristsAngle, float CounterAngle);
Wall *getMapWalls();
int getMapWallsCount();
void LoadMapTextures();
void LoadMap(int mapToLoad);
void UnLoadMap(int mapToUnload);
void SetMapNames();
void SetMapPartyMode();
void SetMapTypes();
void SetMapCameraPosition();
void TextureToLoad(int TextureNumb);
// Map whose data (model, collisions, waypoints...) is used by a map: a copy of
// a map (like DUST2_HOSTAGE) uses the data of the original map
int MapDataOf(int map);

#endif // MAP_H_