// SPDX-License-Identifier: MIT
//
// This file is part of Counter Strike Nintendo DS Multiplayer Edition (CS:DS)
//
// Vertical ladders, like in Counter-Strike:
// - in the space of a ladder there is no gravity: forward climbs, backward
//   goes down (reversed when the player looks down, or looks away from the
//   wall), left/right move slowly along the ladder
// - at the top, the player is pushed on the ledge
// - at the bottom, backward walks away like on the ground
// - jump leaves the ladder (small jump away from the wall)
// - no fall damage on a ladder
//
// Only the local player climbs (the bots don't use the ladders, the positions
// of the other players come from the network).

#include "ladder.h"
#include "map.h"
#include "party.h"
#include "input.h"
#include "sounds.h"
#include "soundbank.h"

void stepSound(int playerIndex); // movements.c

// Climbing sounds: audio/ladder1.wav ... ladder4.wav (any of them, they are
// played in turn). Without these files, the step sounds are played.
static const mm_word ladderSounds[] = {
#ifdef SFX_LADDER1
    SFX_LADDER1,
#endif
#ifdef SFX_LADDER2
    SFX_LADDER2,
#endif
#ifdef SFX_LADDER3
    SFX_LADDER3,
#endif
#ifdef SFX_LADDER4
    SFX_LADDER4,
#endif
    0 // Unused (the array can't be empty)
};
#define LADDER_SOUND_COUNT ((int)(sizeof(ladderSounds) / sizeof(ladderSounds[0])) - 1)
#define LADDER_SOUND_VOLUME 110
static int ladderSoundIndex = 0;

static void climbSound(void)
{
    if (LADDER_SOUND_COUNT == 0)
    {
        stepSound(0);
        return;
    }
    Play2DSound(ladderSounds[ladderSoundIndex], LADDER_SOUND_VOLUME);
    ladderSoundIndex = (ladderSoundIndex + 1) % (LADDER_SOUND_COUNT > 0 ? LADDER_SOUND_COUNT : 1);
}

// Speeds in 1/4096 units per frame
#define LADDER_CLIMB_SPEED 300     // About 4.4 units per second (walk: 6.4)
#define LADDER_SIDE_SPEED 220      // Left/right: half of the walk speed
#define LADDER_TOP_JUMP 270        // Small jump at the top to go on the ledge
#define LADDER_TOP_PUSH 190        // Push on the ledge
#define LADDER_TOP_PUSH_FRAMES 12
#define LADDER_JUMP_SPEED (JumpForce / 2)
#define LADDER_JUMP_PUSH 220       // Push away from the wall when jumping
#define LADDER_JUMP_PUSH_FRAMES 12
#define LADDER_REGRAB_FRAMES 20    // No ladder after leaving it
#define LADDER_STEP_FRAMES 24      // Step sound while climbing
#define LADDER_LOOK_DOWN 168       // Camera angle (128 = straight ahead)

static int currentLadder = -1;
static int regrabTimer = 0;
static int pushFrames = 0;
static int pushX = 0, pushZ = 0;
static int stepTimer = 0;

static void wallDirection(const Ladder *ladder, int *x, int *z)
{
    *x = 0;
    *z = 0;
    switch (ladder->wallSide)
    {
    case 0:
        *x = 1;
        break;
    case 1:
        *x = -1;
        break;
    case 2:
        *z = 1;
        break;
    default:
        *z = -1;
        break;
    }
}

static void startPush(int x, int z, int speed, int frames)
{
    pushX = x * speed;
    pushZ = z * speed;
    pushFrames = frames;
}

void LadderReset(void)
{
    currentLadder = -1;
    regrabTimer = 0;
    pushFrames = 0;
    stepTimer = 0;
}

bool LadderIsOnLadder(void)
{
    return currentLadder != -1;
}

static int findLadder(void)
{
    Map *map = &allMaps[currentMap];
    if (map->AllLadders == NULL)
        return -1;

    float x = localPlayer->position.x;
    float z = localPlayer->position.z;
    float feet = localPlayer->position.y - localPlayer->ySize;
    float half = localPlayer->xSize; // The box of the player touches the ladder space

    for (int i = 0; i < map->LaddersCount; i++)
    {
        Ladder *ladder = &map->AllLadders[i];
        if (x < ladder->xMin - half || x > ladder->xMax + half ||
            z < ladder->zMin - half || z > ladder->zMax + half)
            continue;

        // Standing on the ledge at the top: not on the ladder (walking
        // backward from the ledge falls on the ladder, then it's caught)
        if (feet < ladder->yBottom - 0.1 || feet >= ladder->yTop - 0.02)
            continue;

        return i;
    }
    return -1;
}

bool LadderUpdateState(bool *onGround, bool jumpRequested)
{
    if (localPlayer->Id == UNUSED || localPlayer->IsDead || localPlayer->Team == SPECTATOR ||
        localPlayer->PlayerPhysic == NULL || roundState == WAIT_START)
    {
        LadderReset();
        return false;
    }

    if (regrabTimer > 0)
    {
        regrabTimer--;
        currentLadder = -1;
        return false;
    }

    currentLadder = findLadder();
    if (currentLadder == -1)
        return false;

    // No fall damage, no landing sound
    *onGround = true;

    // Jump: leave the ladder, away from the wall
    if (isKeyDown(JUMP_BUTTON) || jumpRequested)
    {
        Ladder *ladder = &allMaps[currentMap].AllLadders[currentLadder];
        int wx, wz;
        wallDirection(ladder, &wx, &wz);
        localPlayer->PlayerPhysic->yspeed = LADDER_JUMP_SPEED;
        startPush(-wx, -wz, LADDER_JUMP_PUSH, LADDER_JUMP_PUSH_FRAMES);
        regrabTimer = LADDER_REGRAB_FRAMES;
        currentLadder = -1;
        return true;
    }

    return false;
}

void LadderApplyMovement(float xWithoutY, float zWithoutY)
{
    CS_Physics *physic = localPlayer->PlayerPhysic;
    if (physic == NULL)
        return;

    // Push after leaving a ladder (jump, top)
    if (pushFrames > 0)
    {
        physic->xspeed += pushX;
        physic->zspeed += pushZ;
        pushFrames--;
    }

    if (currentLadder == -1)
        return;

    Ladder *ladder = &allMaps[currentMap].AllLadders[currentLadder];
    int wx, wz;
    wallDirection(ladder, &wx, &wz);

    // Up or down
    int input = 0;
    if (isKey(UP_BUTTON))
        input = 1;
    else if (isKey(DOWN_BUTTON))
        input = -1;

    int direction = 1;
    if (xWithoutY * wx + zWithoutY * wz < -0.2) // Looking away from the wall
        direction = -direction;
    if (GetCameraAngleY() > LADDER_LOOK_DOWN) // Looking down
        direction = -direction;
    int vertical = input * direction;

    // At the bottom, going down: walk like on the ground (to leave the ladder)
    float feet = localPlayer->position.y - localPlayer->ySize;
    if (vertical <= 0 && feet <= ladder->yBottom + 0.03)
        return;

    // Only left/right, along the ladder and slower (forward/backward climb)
    int side = 0;
    if (isKey(RIGHT_BUTTON))
        side = 1;
    else if (isKey(LEFT_BUTTON))
        side = -1;
    int alongX = -wz, alongZ = wx;
    float along = (-zWithoutY * alongX + xWithoutY * alongZ) * side * LADDER_SIDE_SPEED;
    physic->xspeed = alongX * along;
    physic->zspeed = alongZ * along;

    // Vertical speed (the physics removes the gravity after this)
    physic->yspeed = vertical * LADDER_CLIMB_SPEED + physic->gravity;

    if (vertical > 0)
    {
        // Pressed against the ladder (stopped by the wall, moves on the
        // ledge as soon as the feet are above it)
        physic->xspeed += wx * 60;
        physic->zspeed += wz * 60;

        // Top reached: small jump and push on the ledge
        if (feet + LADDER_CLIMB_SPEED / 4096.0 >= ladder->yTop - 0.05)
        {
            physic->yspeed = LADDER_TOP_JUMP;
            startPush(wx, wz, LADDER_TOP_PUSH, LADDER_TOP_PUSH_FRAMES);
            regrabTimer = LADDER_REGRAB_FRAMES;
            currentLadder = -1;
        }
    }

    // Step sounds while climbing
    if (vertical != 0)
    {
        stepTimer--;
        if (stepTimer <= 0)
        {
            climbSound();
            stepTimer = LADDER_STEP_FRAMES;
        }
    }
    else
        stepTimer = 0;
}

// ---------------------------------------------------------------------------
// Drawing (no model needed: rails and rungs made of boxes)

#define LADDER_RAIL_SIZE 0.07
#define LADDER_RUNG_SIZE 0.045
#define LADDER_RUNG_SPACE 0.32
#define LADDER_WALL_GAP 0.03     // Between the wall and the ladder
#define LADDER_DRAW_DISTANCE 40  // Not drawn further than this
#define LADDER_PART_HEIGHT 4.0   // Drawn in parts (4.12 fixed point vertices)

// Colors of the faces (metal)
#define LADDER_COLOR_FRONT RGB15(13, 13, 14)
#define LADDER_COLOR_SIDE RGB15(9, 9, 10)
#define LADDER_COLOR_TOP RGB15(18, 18, 19)
#define LADDER_COLOR_BOTTOM RGB15(5, 5, 6)

static int drawSide;

// u: along the wall, v: up, n: away from the wall (offsets from the base)
static void ladderVertex(float u, float v, float n)
{
    float x = 0, z = 0;
    switch (drawSide)
    {
    case 0: // Wall at +X
        x = -n;
        z = u;
        break;
    case 1:
        x = n;
        z = -u;
        break;
    case 2: // Wall at +Z
        z = -n;
        x = -u;
        break;
    default:
        z = n;
        x = u;
        break;
    }
    NE_PolyVertex(x, v, z);
}

// Box without the face against the wall
static void ladderBox(float u0, float u1, float v0, float v1, float n0, float n1)
{
    // Front
    NE_PolyColor(LADDER_COLOR_FRONT);
    ladderVertex(u0, v0, n1);
    ladderVertex(u1, v0, n1);
    ladderVertex(u1, v1, n1);
    ladderVertex(u0, v1, n1);
    // Sides
    NE_PolyColor(LADDER_COLOR_SIDE);
    ladderVertex(u0, v0, n0);
    ladderVertex(u0, v0, n1);
    ladderVertex(u0, v1, n1);
    ladderVertex(u0, v1, n0);
    ladderVertex(u1, v0, n1);
    ladderVertex(u1, v0, n0);
    ladderVertex(u1, v1, n0);
    ladderVertex(u1, v1, n1);
    // Top
    NE_PolyColor(LADDER_COLOR_TOP);
    ladderVertex(u0, v1, n1);
    ladderVertex(u1, v1, n1);
    ladderVertex(u1, v1, n0);
    ladderVertex(u0, v1, n0);
    // Bottom
    NE_PolyColor(LADDER_COLOR_BOTTOM);
    ladderVertex(u0, v0, n0);
    ladderVertex(u1, v0, n0);
    ladderVertex(u1, v0, n1);
    ladderVertex(u0, v0, n1);
}

void LadderDrawAll(void)
{
    Map *map = &allMaps[currentMap];
    if (map->AllLadders == NULL || map->LaddersCount == 0)
        return;

    Player *viewer = &AllPlayers[GetCurrentCameraPlayer()];
    bool started = false;

    for (int i = 0; i < map->LaddersCount; i++)
    {
        Ladder *ladder = &map->AllLadders[i];
        if (!ladder->drawModel)
            continue;

        // Base: bottom of the ladder, on the wall, in the middle
        float baseX, baseZ, width;
        if (ladder->wallSide <= 1)
        {
            baseX = ladder->wallSide == 0 ? ladder->xMax : ladder->xMin;
            baseZ = (ladder->zMin + ladder->zMax) / 2;
            width = ladder->zMax - ladder->zMin;
        }
        else
        {
            baseX = (ladder->xMin + ladder->xMax) / 2;
            baseZ = ladder->wallSide == 2 ? ladder->zMax : ladder->zMin;
            width = ladder->xMax - ladder->xMin;
        }
        float height = ladder->yTop - ladder->yBottom;

        float dx = baseX - viewer->position.x;
        float dz = baseZ - viewer->position.z;
        if (dx * dx + dz * dz > LADDER_DRAW_DISTANCE * LADDER_DRAW_DISTANCE)
            continue;

        if (!started)
        {
            // No texture, no light: the colors of the faces
            NE_MaterialUse(NULL);
            NE_PolyFormat(31, 0, (NE_LightEnum)0, NE_CULL_NONE, NE_MODULATION);
            started = true;
        }

        drawSide = ladder->wallSide;

        float half = width / 2 - 0.05;
        float n0 = LADDER_WALL_GAP;
        float n1 = n0 + LADDER_RAIL_SIZE;
        float rungN0 = n0 + 0.01;
        float rungN1 = n1 - 0.01;

        // The vertices are 4.12 fixed point (less than 8 units): a high ladder
        // is drawn in parts of LADDER_PART_HEIGHT, each part with its own
        // position
        int rung = 1;
        for (float partY = 0; partY < height; partY += LADDER_PART_HEIGHT)
        {
            float partHeight = height - partY;
            if (partHeight > LADDER_PART_HEIGHT)
                partHeight = LADDER_PART_HEIGHT;

            NE_ViewPush();
            NE_ViewMove(baseX, ladder->yBottom + partY, baseZ);

            NE_PolyBegin(GL_QUADS);
            // Rails
            ladderBox(-half, -half + LADDER_RAIL_SIZE, 0, partHeight, n0, n1);
            ladderBox(half - LADDER_RAIL_SIZE, half, 0, partHeight, n0, n1);
            // Rungs of this part
            for (;; rung++)
            {
                float v = rung * LADDER_RUNG_SPACE;
                if (v >= height - 0.05 || v >= partY + partHeight)
                    break;
                ladderBox(-half + LADDER_RAIL_SIZE, half - LADDER_RAIL_SIZE, v - partY,
                          v - partY + LADDER_RUNG_SIZE, rungN0, rungN1);
            }
            NE_PolyEnd();

            NE_ViewPop();
        }
    }

    if (started)
        NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
}
