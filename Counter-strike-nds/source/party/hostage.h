// SPDX-License-Identifier: MIT
//
// This file is part of Counter Strike Nintendo DS Multiplayer Edition (CS:DS)
//
// Hostage rescue (maps of type MAP_TYPE_HOSTAGE, like in Counter-Strike 2):
// - the hostages wait at the bomb sites, the terrorists defend them
// - a counter-terrorist picks a hostage up (hold the Defuse button, the player
//   doesn't move), then carries it (slower)
// - the carrier dies: the hostage is dropped where he died
// - a hostage brought into the rescue zone: the counter-terrorists win
// - the time is over: the terrorists win
// - no bomb on these maps
//
// The rules are applied by the game that applies the rules (single player,
// host of a local game: applyRules). The clients of a local game receive the
// state of the hostages (HOSTAGE message) and send their pick ups
// (HOSTAGEPICK).

#ifndef HOSTAGE_H_
#define HOSTAGE_H_

#include "main.h"

#define HOSTAGE_MAX 2

enum HostageState
{
    HOSTAGE_WAITING = 0, // On the floor (at the start, or dropped)
    HOSTAGE_CARRIED = 1, // Carried by a counter-terrorist
    HOSTAGE_RESCUED = 2, // In the rescue zone (not drawn)
};

typedef struct
{
    int state;       // HostageState
    int carrier;     // Player index of the carrier (HOSTAGE_CARRIED)
    int picker;      // Bot picking it up (NO_PLAYER: nobody)
    Vector3 position; // On the floor (y: like the players, center of the body)
    int angle;
    int waypoint;    // Nearest waypoint (bots)
} Hostage;

extern Hostage hostages[HOSTAGE_MAX];
extern int hostageCount;
// Hostage to pick up, sent to the host of a local game (-1: nothing)
extern int SendHostagePick;

// Data of the maps (LoadAllHostages() in collisions.c): place of a hostage at
// the start of the rounds (y: like the players, angle: 512 = one turn), and
// the rescue zone (box where the center of the carrier must be)
void HostageSetSpawn(int index, float x, float y, float z, int angle);
void HostageSetRescueZone(float xMin, float xMax, float yMin, float yMax, float zMin, float zMax);

// Map loading: hostages, rescue zone, model (only on the hostage maps)
void HostagesLoad(int map);
void HostagesUnload(void);

// Hostage rules active (hostage map, casual or competitive)
bool IsHostageGame(void);

// New round: the hostages are back at their places
void HostagesResetRound(void);

// Every frame in game: local player pick up, rules (carrier dead, rescue)
void HostagesUpdate(void);

// Hostage carried by a player (-1: none)
int HostageCarriedBy(int playerIndex);

// Bots: waypoint to go to (hostage, rescue zone), -1: nothing to do
int HostageBotTargetWaypoint(int playerIndex);
// Terrorist bots: waypoint to go to when a hostage is carried (chase the
// carrier, or wait in the rescue zone), -1: normal behaviour
int HostageTerroristTargetWaypoint(int playerIndex);
// Terrorist bots waiting (rescue zone, or chaser already at its waypoint):
// they look in the direction of the nearest carrier, so he is in their field
// of view when he comes (before, they could wait with their back to him)
void HostageTerroristFaceCarrier(int playerIndex);
// Bots: position of the hostage of the bot, to walk straight to it from the
// waypoint (false: nothing to pick up, player->searchForHostage reset)
bool HostageBotApproachPosition(int playerIndex, Vector3 *position);
// Bots: start to pick up a hostage if one is near (true: started)
bool HostageBotTryPickup(int playerIndex);
// Bots: picking up (every frame while player->isPlantingBomb)
void HostageBotPickupTick(int playerIndex);

// Local game host: pick up request of a client
void HostageRequestPickup(int playerIndex, int hostageIndex);
// Local game client: state received from the host
void HostageSetFromNetwork(int hostageIndex, int state, int carrierId, float x, float y, float z);

// Drawing (3D after the map, UI of the top screen)
void HostagesDraw(void);
void HostagesDrawUI(void);

#endif // HOSTAGE_H_
