// SPDX-License-Identifier: MIT
//
// This file is part of Counter Strike Nintendo DS Multiplayer Edition (CS:DS)
//
// Hostage rescue, see hostage.h

#include "hostage.h"
#include "map.h"
#include "party.h"
#include "player.h"
#include "playerAnim.h"
#include "ai.h"
#include "input.h"
#include "ui.h"
#include "sounds.h"
#include "lang.h"
#include "localhost.h"
#include "collisions.h"

#include "cs_files.h"
#include "debug.h"

// Model and texture in nitrofs/data (only loaded on the hostage maps)
static const CS_TextureFile texFile_Hostage = CS_TEXTURE_FILE_INIT("tex_Hostage.bin");

// Hold the Defuse button during 2 seconds to pick up a hostage
#define HOSTAGE_PICK_FRAMES 120
// Distance (horizontal) to pick up a hostage
#define HOSTAGE_PICK_DISTANCE 1.6
// Bots: from their waypoint (a dropped hostage may be a bit far from it)
#define HOSTAGE_BOT_PICK_DISTANCE 3.0
// Height difference to pick up a hostage
#define HOSTAGE_PICK_HEIGHT 1.5
// Local game client: wait for the answer of the host before asking again
#define HOSTAGE_REQUEST_FRAMES 60

// Carried hostage: drawn on the back of the carrier
#define HOSTAGE_CARRY_BACK 0.3
#define HOSTAGE_CARRY_UP 0.5

Hostage hostages[HOSTAGE_MAX];
int hostageCount = 0;
int SendHostagePick = -1;

// Places of the hostages at the start of the rounds
static Vector3 hostageSpawns[HOSTAGE_MAX];
static int hostageSpawnAngles[HOSTAGE_MAX];

// Rescue zone (box), and the waypoint inside it for the bots
static float rescueXMin, rescueXMax, rescueYMin, rescueYMax, rescueZMin, rescueZMax;
static int rescueWaypoint = -1;

static NE_Model *hostageModel = NULL;
static NE_Material *hostageMaterial = NULL;
static NE_Palette *hostagePalette = NULL;

// Bot going to pick up each hostage (NO_PLAYER: none), the other
// counter-terrorist bots guard the site of the hostage
static int hostageBots[HOSTAGE_MAX];
static void updateHostageBots(void);

// Hostage guarded by each counter-terrorist bot, chosen at random at the
// start of the round (-1: not chosen yet)
static int guardedHostage[MaxPlayer];

// Local player picking up a hostage
static int localPickTimer = 0;
static int localPickHostage = -1;
static int requestTimer = 0;

void HostageSetSpawn(int index, float x, float y, float z, int angle)
{
    if (index < 0 || index >= HOSTAGE_MAX)
        return;
    hostageSpawns[index].x = x;
    hostageSpawns[index].y = y;
    hostageSpawns[index].z = z;
    hostageSpawnAngles[index] = angle;
    if (hostageCount < index + 1)
        hostageCount = index + 1;
}

void HostageSetRescueZone(float xMin, float xMax, float yMin, float yMax, float zMin, float zMax)
{
    rescueXMin = xMin;
    rescueXMax = xMax;
    rescueYMin = yMin;
    rescueYMax = yMax;
    rescueZMin = zMin;
    rescueZMax = zMax;
}

void HostagesLoad(int map)
{
    hostageCount = 0;
    rescueWaypoint = -1;

    if (allMaps[map].mapType != MAP_TYPE_HOSTAGE)
        return;

    // Places of the hostages and rescue zone (collisions.c, code exported by
    // the Godot tools: CSHostage, CSRescueZone)
    LoadAllHostages(map);

    if (hostageCount == 0)
        return;

    // The waypoints are created before (LoadMap())
    rescueWaypoint = getNearestWaypoint((rescueXMin + rescueXMax) / 2, (rescueYMin + rescueYMax) / 2,
                                        (rescueZMin + rescueZMax) / 2);

    // Model in the same coordinates as the animated players (see
    // tools/make_static_model.py), 16 colors texture
    // Without model: the rules work, the hostages are not drawn
    void *mesh = CS_FileLoad("obj_Hostage.bin", NULL);
    if (mesh == NULL)
    {
        bootLog("hostage: obj_Hostage.bin not found");
        HostagesResetRound();
        return;
    }
    hostageModel = NE_ModelCreate(NE_Static);
    NE_ModelLoadStaticMesh(hostageModel, mesh);
    NE_ModelFreeMeshWhenDeleted(hostageModel);
    hostageMaterial = NE_MaterialCreate();
    hostagePalette = NE_PaletteCreate();
    CS_MaterialTexLoadBMPtoRGB256(hostageMaterial, hostagePalette, (void *)&texFile_Hostage, 0);
    NE_ModelSetMaterial(hostageModel, hostageMaterial);
    NE_ModelScaleI(hostageModel, PLAYER_ANIM_MODEL_SCALE, PLAYER_ANIM_MODEL_SCALE, PLAYER_ANIM_MODEL_SCALE);

    HostagesResetRound();
}

void HostagesUnload(void)
{
    if (hostageModel != NULL)
    {
        NE_ModelDelete(hostageModel);
        hostageModel = NULL;
    }
    CS_MaterialDeleteSafe(&hostageMaterial);
    CS_PaletteDeleteSafe(&hostagePalette);
    hostageCount = 0;
    rescueWaypoint = -1;
    localPickTimer = 0;
    SendHostagePick = -1;
}

bool IsHostageGame(void)
{
    // Casual and competitive (not the free training, Deathmatch, GunGame)
    return hostageCount > 0 && currentPartyMode <= 1;
}

void HostagesResetRound(void)
{
    for (int i = 0; i < hostageCount; i++)
    {
        Hostage *hostage = &hostages[i];
        hostage->state = HOSTAGE_WAITING;
        hostage->carrier = NO_PLAYER;
        hostage->picker = NO_PLAYER;
        hostage->position = hostageSpawns[i];
        hostage->angle = hostageSpawnAngles[i];
        hostage->waypoint = getNearestWaypoint(hostage->position.x, hostage->position.y, hostage->position.z);
        hostageBots[i] = NO_PLAYER;
    }
    for (int i = 0; i < MaxPlayer; i++)
        guardedHostage[i] = -1;
    localPickTimer = 0;
    localPickHostage = -1;
    requestTimer = 0;
    SendHostagePick = -1;
}

int HostageCarriedBy(int playerIndex)
{
    if (playerIndex < 0)
        return -1;
    for (int i = 0; i < hostageCount; i++)
    {
        if (hostages[i].state == HOSTAGE_CARRIED && hostages[i].carrier == playerIndex)
            return i;
    }
    return -1;
}

// Position of a player (bots, network players and local player)
static void playerPosition(int playerIndex, float *x, float *y, float *z)
{
    Player *player = &AllPlayers[playerIndex];
    *x = player->PlayerModel->x / 4096.0;
    *y = player->PlayerModel->y / 4096.0;
    *z = player->PlayerModel->z / 4096.0;
}

// Waiting hostage near a position (-1: none)
static int findHostageNear(float x, float y, float z, float distance)
{
    int found = -1;
    float best = distance * distance;
    for (int i = 0; i < hostageCount; i++)
    {
        Hostage *hostage = &hostages[i];
        if (hostage->state != HOSTAGE_WAITING)
            continue;
        if (fabsf(hostage->position.y - y) > HOSTAGE_PICK_HEIGHT)
            continue;
        float dx = hostage->position.x - x;
        float dz = hostage->position.z - z;
        float d = dx * dx + dz * dz;
        if (d <= best)
        {
            best = d;
            found = i;
        }
    }
    return found;
}

static bool canCarry(int playerIndex)
{
    Player *player = &AllPlayers[playerIndex];
    return player->Id != UNUSED && !player->IsDead && player->Team == COUNTERTERRORISTS &&
           roundState == PLAYING && HostageCarriedBy(playerIndex) == -1;
}

static void carry(int hostageIndex, int playerIndex)
{
    Hostage *hostage = &hostages[hostageIndex];
    hostage->state = HOSTAGE_CARRIED;
    hostage->carrier = playerIndex;
    hostage->picker = NO_PLAYER;
}

static void drop(int hostageIndex)
{
    Hostage *hostage = &hostages[hostageIndex];
    int carrier = hostage->carrier;
    if (carrier != NO_PLAYER && AllPlayers[carrier].PlayerModel != NULL)
    {
        playerPosition(carrier, &hostage->position.x, &hostage->position.y, &hostage->position.z);
        hostage->angle = (int)AllPlayers[carrier].Angle;
    }
    hostage->state = HOSTAGE_WAITING;
    hostage->carrier = NO_PLAYER;
    hostage->picker = NO_PLAYER;
    hostage->waypoint = getNearestWaypoint(hostage->position.x, hostage->position.y, hostage->position.z);
}

static bool inRescueZone(int playerIndex)
{
    float x, y, z;
    playerPosition(playerIndex, &x, &y, &z);
    return x >= rescueXMin && x <= rescueXMax && y >= rescueYMin && y <= rescueYMax && z >= rescueZMin && z <= rescueZMax;
}

// A hostage is in the rescue zone: the counter-terrorists win the round
static void rescue(int hostageIndex)
{
    Hostage *hostage = &hostages[hostageIndex];
    hostage->state = HOSTAGE_RESCUED;
    hostage->carrier = NO_PLAYER;

    CounterScore++;

    if (LoseCountTerrorists > 0)
        LoseCountTerrorists--;

    if (LoseCountCounterTerrorists < 4)
        LoseCountCounterTerrorists++;

    addMoneyToTeam(allPartyModes[currentPartyMode].loseTheRoundMoney + allPartyModes[currentPartyMode].loseIncrease * LoseCountTerrorists, TERRORISTS);
    addMoneyToTeam(allPartyModes[currentPartyMode].winTheRoundBombMoney, COUNTERTERRORISTS);

    showPartyEventText(HOSTAGE_RESCUED_TEXT);
    setEndRound();
    CheckAfterRound();
}

void HostagesUpdate(void)
{
    if (!IsHostageGame())
        return;

    // Local player: hold the Defuse button near a hostage (without moving)
    int nearHostage = -1;
    if (canCarry(0) && localPlayer->PlayerModel != NULL)
    {
        float x, y, z;
        playerPosition(0, &x, &y, &z);
        nearHostage = findHostageNear(x, y, z, HOSTAGE_PICK_DISTANCE);
    }
    localPickHostage = nearHostage;

    if (requestTimer > 0)
        requestTimer--;

    if (nearHostage != -1 && isKey(DEFUSE_BUTTON) && !isLocalPlayerMoving() && requestTimer == 0)
    {
        localPickTimer++;
        if (localPickTimer >= HOSTAGE_PICK_FRAMES)
        {
            localPickTimer = 0;
            if (applyRules)
                carry(nearHostage, 0);
            else
            {
                // Local game client: the host decides (an other player may
                // have taken it)
                SendHostagePick = nearHostage;
                requestTimer = HOSTAGE_REQUEST_FRAMES;
            }
        }
    }
    else
        localPickTimer = 0;

    if (!applyRules)
        return;

    updateHostageBots();

    for (int i = 0; i < hostageCount; i++)
    {
        Hostage *hostage = &hostages[i];

        // A bot stopped picking it up (killed...)
        if (hostage->picker != NO_PLAYER)
        {
            Player *picker = &AllPlayers[hostage->picker];
            if (picker->Id == UNUSED || picker->IsDead || !picker->isPlantingBomb || hostage->state != HOSTAGE_WAITING)
                hostage->picker = NO_PLAYER;
        }

        if (hostage->state != HOSTAGE_CARRIED)
            continue;

        // The carrier is dead (or left the game): the hostage stays there
        Player *carrier = &AllPlayers[hostage->carrier];
        if (carrier->Id == UNUSED || carrier->IsDead || carrier->Team != COUNTERTERRORISTS)
        {
            drop(i);
            continue;
        }

        if (roundState == PLAYING && inRescueZone(hostage->carrier))
        {
            rescue(i);
            return;
        }
    }
}

//////////////////////////////////////////////////////////////////////////////
// Bots

// A free counter-terrorist bot (alive, not carrying, not going to an other
// hostage)
static bool isFreeBot(int playerIndex, int hostageIndex)
{
    Player *player = &AllPlayers[playerIndex];
    if (player->Id == UNUSED || !player->isAi || player->IsDead || player->Team != COUNTERTERRORISTS)
        return false;
    if (HostageCarriedBy(playerIndex) != -1)
        return false;
    for (int i = 0; i < hostageCount; i++)
        if (i != hostageIndex && hostageBots[i] == playerIndex)
            return false;
    return true;
}

// The nearest free bot goes to each hostage on the floor (one bot per hostage)
static void updateHostageBots(void)
{
    for (int i = 0; i < hostageCount; i++)
    {
        Hostage *hostage = &hostages[i];
        if (hostage->state != HOSTAGE_WAITING || roundState != PLAYING)
        {
            hostageBots[i] = NO_PLAYER;
            continue;
        }

        if (hostageBots[i] != NO_PLAYER && isFreeBot(hostageBots[i], i))
            continue;

        hostageBots[i] = NO_PLAYER;
        float best = 0;
        for (int p = 1; p < MaxPlayer; p++)
        {
            if (!isFreeBot(p, i) || AllPlayers[p].PlayerModel == NULL)
                continue;
            float x, y, z;
            playerPosition(p, &x, &y, &z);
            float dx = hostage->position.x - x;
            float dz = hostage->position.z - z;
            float d = dx * dx + dz * dz;
            if (hostageBots[i] == NO_PLAYER || d < best)
            {
                hostageBots[i] = p;
                best = d;
            }
        }

        // New bot for this hostage: it goes now (ai.c: path finished)
        if (hostageBots[i] != NO_PLAYER && !AllPlayers[hostageBots[i]].isPlantingBomb)
            AllPlayers[hostageBots[i]].PathCount = 0;
    }
}

// Site (bomb zone) nearest to a hostage, -1: no site
static int siteNearHostage(int hostageIndex)
{
    Map *map = &allMaps[currentMap];
    int found = -1;
    float best = 0;
    for (int s = 0; s < TwoSites && map->AllBombsTriggersCollisions != NULL; s++)
    {
        Site *site = &map->AllBombsTriggersCollisions[s];
        if (site->nearWaypointCount <= 0)
            continue;
        float dx = (site->collisionBox.BoxXRangeA + site->collisionBox.BoxXRangeB) / 2 - hostages[hostageIndex].position.x;
        float dz = (site->collisionBox.BoxZRangeA + site->collisionBox.BoxZRangeB) / 2 - hostages[hostageIndex].position.z;
        float d = dx * dx + dz * dz;
        if (found == -1 || d < best)
        {
            found = s;
            best = d;
        }
    }
    return found;
}

int HostageBotTargetWaypoint(int playerIndex)
{
    if (!IsHostageGame() || roundState != PLAYING)
        return -1;

    Player *player = &AllPlayers[playerIndex];
    if (player->Team != COUNTERTERRORISTS)
        return -1;

    // Carrying: to the rescue zone
    if (HostageCarriedBy(playerIndex) != -1)
        return rescueWaypoint;

    // The bot of a hostage: to the hostage
    for (int i = 0; i < hostageCount; i++)
    {
        if (hostageBots[i] == playerIndex && hostages[i].state == HOSTAGE_WAITING && hostages[i].waypoint >= 0)
            return hostages[i].waypoint;
    }

    // The other bots guard the site of a hostage on the floor (a random
    // waypoint of the site, like the normal behaviour). The hostage is chosen
    // at random at the start of the round (the bots split up); when it is not
    // on the floor anymore, the other one.
    int found = guardedHostage[playerIndex];
    if (found < 0 || found >= hostageCount || hostages[found].state != HOSTAGE_WAITING)
    {
        int waiting[HOSTAGE_MAX];
        int waitingCount = 0;
        for (int i = 0; i < hostageCount; i++)
            if (hostages[i].state == HOSTAGE_WAITING)
                waiting[waitingCount++] = i;
        if (waitingCount == 0)
            return -1; // Nothing on the floor: normal behaviour
        // Keep the first choice of the round if its hostage comes back on the
        // floor (dropped): only choose when there is no choice yet
        if (found < 0 || found >= hostageCount)
            guardedHostage[playerIndex] = waiting[random() % waitingCount];
        found = hostages[guardedHostage[playerIndex]].state == HOSTAGE_WAITING ? guardedHostage[playerIndex] : waiting[0];
    }

    int site = siteNearHostage(found);
    if (site == -1)
        return hostages[found].waypoint;
    Site *siteRef = &allMaps[currentMap].AllBombsTriggersCollisions[site];
    return siteRef->nearWaypoints[random() % siteRef->nearWaypointCount];
}

bool HostageBotTryPickup(int playerIndex)
{
    if (!IsHostageGame() || !applyRules || !canCarry(playerIndex))
        return false;

    Player *player = &AllPlayers[playerIndex];
    if (!player->isAi)
        return false;

    float x, y, z;
    playerPosition(playerIndex, &x, &y, &z);
    int index = findHostageNear(x, y, z, HOSTAGE_BOT_PICK_DISTANCE);
    if (index == -1 || hostages[index].picker != NO_PLAYER)
        return false;
    // Only the bot of this hostage (the others guard)
    if (hostageBots[index] != playerIndex)
        return false;

    // Same as planting the bomb: the bot stops (ai.c doesn't move it)
    hostages[index].picker = playerIndex;
    player->isPlantingBomb = true;
    player->bombTimer = HOSTAGE_PICK_FRAMES;
    player->PathCount = 0;
    return true;
}

void HostageBotPickupTick(int playerIndex)
{
    Player *player = &AllPlayers[playerIndex];

    int index = -1;
    for (int i = 0; i < hostageCount; i++)
    {
        if (hostages[i].picker == playerIndex)
        {
            index = i;
            break;
        }
    }

    if (index == -1 || hostages[index].state != HOSTAGE_WAITING || !canCarry(playerIndex))
    {
        if (index != -1)
            hostages[index].picker = NO_PLAYER;
        player->isPlantingBomb = false;
        player->bombTimer = 0;
        return;
    }

    player->bombTimer--;
    if (player->bombTimer <= 0)
    {
        player->isPlantingBomb = false;
        player->bombTimer = 0;
        carry(index, playerIndex);
        // Then to the rescue zone (ai.c: path finished)
        player->PathCount = 0;
    }
}

//////////////////////////////////////////////////////////////////////////////
// Local game

void HostageRequestPickup(int playerIndex, int hostageIndex)
{
    if (!IsHostageGame() || hostageIndex < 0 || hostageIndex >= hostageCount || !canCarry(playerIndex))
        return;

    Hostage *hostage = &hostages[hostageIndex];
    if (hostage->state != HOSTAGE_WAITING)
        return;

    // The player must be near the hostage (bad data)
    float x, y, z;
    playerPosition(playerIndex, &x, &y, &z);
    if (fabsf(hostage->position.x - x) > 2.5 || fabsf(hostage->position.z - z) > 2.5)
        return;

    carry(hostageIndex, playerIndex);
}

void HostageSetFromNetwork(int hostageIndex, int state, int carrierId, float x, float y, float z)
{
    if (hostageIndex < 0 || hostageIndex >= hostageCount)
        return;

    Hostage *hostage = &hostages[hostageIndex];
    hostage->state = state;
    hostage->carrier = NO_PLAYER;
    hostage->picker = NO_PLAYER;
    if (state == HOSTAGE_CARRIED)
    {
        for (int i = 0; i < MaxPlayer; i++)
        {
            if (AllPlayers[i].Id != UNUSED && AllPlayers[i].Id == carrierId)
            {
                hostage->carrier = i;
                break;
            }
        }
        if (hostage->carrier == NO_PLAYER)
            hostage->state = HOSTAGE_WAITING;
    }
    else if (state == HOSTAGE_WAITING)
    {
        hostage->position.x = x;
        hostage->position.y = y;
        hostage->position.z = z;
    }

    // Answer of the host: a new pick up can be asked
    requestTimer = 0;
}

//////////////////////////////////////////////////////////////////////////////
// Drawing

void HostagesDraw(void)
{
    if (!IsHostageGame() || hostageModel == NULL)
        return;

    NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

    for (int i = 0; i < hostageCount; i++)
    {
        Hostage *hostage = &hostages[i];
        float x, y, z;
        int angle;

        if (hostage->state == HOSTAGE_WAITING)
        {
            x = hostage->position.x;
            y = hostage->position.y;
            z = hostage->position.z;
            angle = hostage->angle;
        }
        else if (hostage->state == HOSTAGE_CARRIED)
        {
            // Not drawn for the carrier himself (first person view)
            if (hostage->carrier == CurrentCameraPlayer)
                continue;
            Player *carrier = &AllPlayers[hostage->carrier];
            if (carrier->PlayerModel == NULL || (carrier->IsDead && carrier->deathTimer == 0))
                continue;

            // On his back: behind him (Angle: 512 = one turn, the bots look
            // at (sin, cos) of Angle - 256)
            playerPosition(hostage->carrier, &x, &y, &z);
            float a = (carrier->Angle - 256) * (M_TWOPI / 512.0);
            x -= sinf(a) * HOSTAGE_CARRY_BACK;
            z -= cosf(a) * HOSTAGE_CARRY_BACK;
            y += HOSTAGE_CARRY_UP;
            angle = (int)carrier->Angle;
        }
        else
            continue;

        NE_ModelSetCoord(hostageModel, x, y, z);
        hostageModel->ry = angle + PLAYER_ANIM_MODEL_ROTATION;
        NE_ModelDraw(hostageModel);
    }
}

void HostagesDrawUI(void)
{
    if (!IsHostageGame() || localPlayer->IsDead || localPlayer->Team != COUNTERTERRORISTS)
        return;

    char text[40];

    if (localPickTimer > 0)
    {
        // Progress bar (like the defuse bar)
        NE_PolyFormat(20, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
        NE_2DDrawQuad(ScreenWidthDivided4, 155,
                      ScreenWidthDivided4 + mapInt(localPickTimer, 0, HOSTAGE_PICK_FRAMES, 0, ScreenWidthDivided4 * 2), 170,
                      1, RGB15(3, 3, 3));
        NE_PolyFormat(24, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
        NE_2DDrawQuad(84, 140, 176, 155, 1, RGB15(3, 3, 3));
        NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

        snprintf(text, sizeof(text), "%s", TR("Picking up..."));
        TextPrint(0, 11, 18, NE_White, text);
    }
    else if (HostageCarriedBy(0) != -1)
    {
        snprintf(text, sizeof(text), "%s", TR("Carrying a hostage"));
        TextPrint(0, 16 - strlen(text) / 2, 18, NE_White, text);
    }
    else if (localPickHostage != -1 && roundState == PLAYING)
    {
        snprintf(text, sizeof(text), TR("%s: pick up the hostage"), TR(inputsNames[inputs[DEFUSE_BUTTON].nameIndex]));
        TextPrint(0, 16 - strlen(text) / 2, 18, NE_White, text);
    }
}
