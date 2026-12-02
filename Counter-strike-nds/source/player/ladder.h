// SPDX-License-Identifier: MIT
//
// This file is part of Counter Strike Nintendo DS Multiplayer Edition (CS:DS)
//
// Vertical ladders (the Ladder data of the maps: CreateLadder())

#ifndef LADDER_H_
#define LADDER_H_

#include "main.h"

// Forget the state of the local player (map change)
void LadderReset(void);

// Is the local player on a ladder? (no gravity, no fall damage)
bool LadderIsOnLadder(void);

// After CheckStairs(): find the ladder of the local player, jump to leave it.
// Sets *onGround to true on a ladder (like CheckStairs() on stairs). Returns
// true if the jump button was used to leave the ladder (the normal jump must
// not be done).
bool LadderUpdateState(bool *onGround, bool jumpRequested);

// After MovePlayer(): climbing (changes the speeds of the local player)
void LadderApplyMovement(float xWithoutY, float zWithoutY);

// Draw the ladders of the map (drawModel), after the map models
void LadderDrawAll(void);

#endif // LADDER_H_
