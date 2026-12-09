// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021-2022, Fewnity - Grégory Machefer
//
// This file is part of Counter Strike Nintendo DS Multiplayer Edition (CS:DS)

#ifndef COLLISION_H_ /* Include guard */
#define COLLISION_H_
#include "../main.h"

extern PhysicalGrenade *grenades[GrenadeCount];
extern int LastStairs;

void LoadAllCollisions(int mapToLoad); /**/
void LoadAllStairs(int mapToLoad);     /**/
void LoadAllLadders(int mapToLoad);
void LoadAllHostages(int mapToLoad);
void CreateLadder(int mapIndex, float xMin, float xMax, float zMin, float zMax, float yBottom, float yTop, int wallSide, bool drawModel, int index);
void CalculatePlayerColBox(int PlayerId);
void CalculateTriggerColBox(float xPos, float zPos, float xSize, float zSize, int TriggerId);
void CalculateShadowColBox(float xPos, float yPos, float zPos, float xSize, float ySize, float zSize, int collisionBoxIndex);
void SetBombZone(float xPos, float zPos, float xSize, float zSize, int TriggerId, int waypoint, int nearWaypointCount, int nearWaypoint[nearWaypointCount]);
void SetBombDefuseZone(float xPos, float zPos, CollisionBox2D *DefuseZoneCollisions);
void SetBombTakingZone(float xPos, float zPos, CollisionBox2D *DefuseZoneCollisions);
void checkTakingBombZone(CollisionBox2D bombDefuseZone);
void LoadMap(int mapToLoad);
void LoadAllBombZones(int mapToLoad);
void loadMapModels(int mapToLoad);
void UnLoadMap(int mapToUnload);
CollisionBox CalculateColBox(Vector3 position, Vector3 size);

void CheckZones(CollisionBox2D bombDefuseZone, bool *CanPutBomb, bool *canDefuseBomb);
void getValuesForRaycast(Vector3Int StartPosition, Vector3Int EndPosition, float *x, float *y, float *z);
int checkBombZoneWaypoint();
void checkPlayerOcclusionZone(int playerIndex);
void CheckStairs(int *CanJump, bool *isInDownStairs);
void CreateStairs(float xSideA, float xSideB, float zSideA, float zSideB, float startY, float endY, int direction, int index);
void CreateWall(float xPos, float yPos, float zPos, float xSize, float ySize, float zSize, int Zone, int index);
void SetPlayerForCollisions();
bool CheckStairsForGrenades(PhysicalGrenade *grenade);
void CalculateAllTriggerColBoxs(int mapToLoad);
bool getHitDistance(Vector3Int corner1, Vector3Int corner2, Vector3 dirfrac, Vector3Int startPosition, float *t);
bool PointInTriangle(float px, float py, float p1x, float p1y, float p2x, float p2y, float p3x, float p3y);
float sign(float p1x, float p1y, float p2x, float p2y, float p3x, float p3y);
bool checkZoneForOcclusion(OcclusionZone *zone, int posx, int posz);
int signInt(int p1x, int p1y, int p2x, int p2y, int p3x, int p3y);
bool PointInTriangleInt(int px, int py, int p1x, int p1y, int p2x, int p2y, int p3x, int p3y);
void checkShopZone();
void SetCollisionBox(float xPos, float yPos, float zPos, float xSize, float ySize, float zSize, CollisionBoxF *collisionBox);

// Hitbox of the players for the shots (see CalculatePlayerColBox()): the box
// of the physics (ySize above and under the position) is higher by
// PLAYER_HITBOX_EXTRA_TOP (half a head). The shots in the neck were
// headshots: the head part starts at HEADSHOT_HEIGHT above the position
// (before 0.64), up to the top of the hitbox (0.9 + 0.13).
#define PLAYER_HITBOX_EXTRA_TOP 0.13
#define HEADSHOT_HEIGHT 0.77
#define LEGSHOT_HEIGHT 0.2

#endif // COLLISION_H_