// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021-2022, Fewnity - Grégory Machefer
//
// This file is part of Counter Strike Nintendo DS Multiplayer Edition (CS:DS)

#include "main.h"
#include "equipment.h"
#include "cs_files.h"

// Images in nitrofs/data (loaded when they are shown, see cs_files.h)
static const CS_TextureFile texFile_c4 = CS_TEXTURE_FILE_INIT("c4.bin");
static const CS_TextureFile texFile_defuser = CS_TEXTURE_FILE_INIT("defuser.bin");
static const CS_TextureFile texFile_kevlar = CS_TEXTURE_FILE_INIT("kevlar.bin");
static const CS_TextureFile texFile_kevlar_helmet = CS_TEXTURE_FILE_INIT("kevlar_helmet.bin");

/**
 * @brief Load equipments data
 * Data source : https://counterstrike.fandom.com/wiki/Category:Equipment
 * @param equipment
 */
void LoadEquipments()
{
    int equipmentIndex = 0;

    // C4
    allEquipments[equipmentIndex].type = C4;                // Set equipment type
    allEquipments[equipmentIndex].Price = 0;                // Set equipment price
    allEquipments[equipmentIndex].texture = (void *)&texFile_c4; // Set equipment texture for shop
    allEquipments[equipmentIndex].team = TERRORISTS;        // Set equipment team
    allEquipments[equipmentIndex].isHided = true;           // Set if the equipment is hided from shop
    allEquipments[equipmentIndex].name = "";                // Set equipment name
    allEquipments[equipmentIndex].description = "";         // Set equipment description
    equipmentIndex++;

    // Defusekit
    allEquipments[equipmentIndex].type = DEFUSER;
    allEquipments[equipmentIndex].Price = 400;
    allEquipments[equipmentIndex].texture = (void *)&texFile_defuser;
    allEquipments[equipmentIndex].team = COUNTERTERRORISTS;
    allEquipments[equipmentIndex].name = "Defuse kit";
    allEquipments[equipmentIndex].description = "Decrease the defuse time of bombs by half";
    equipmentIndex++;

    // Kevlar vest
    allEquipments[equipmentIndex].type = KEVLAR_VEST;
    allEquipments[equipmentIndex].Price = 650;
    allEquipments[equipmentIndex].texture = (void *)&texFile_kevlar;
    allEquipments[equipmentIndex].team = BOTH;
    allEquipments[equipmentIndex].name = "Kevlar vest";
    allEquipments[equipmentIndex].description = "The Kevlar Vest protects the chest";
    equipmentIndex++;

    // Kevlar vest and helmet
    allEquipments[equipmentIndex].type = KEVLAR_VEST_AND_HELMET;
    allEquipments[equipmentIndex].Price = 1000;
    allEquipments[equipmentIndex].texture = (void *)&texFile_kevlar_helmet;
    allEquipments[equipmentIndex].team = BOTH;
    allEquipments[equipmentIndex].name = "Kevlar + helmet";
    allEquipments[equipmentIndex].description = "Protects the chest and the head";
    equipmentIndex++;
}
