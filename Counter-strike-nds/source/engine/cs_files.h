// SPDX-License-Identifier: MIT
//
// This file is part of Counter Strike Nintendo DS Multiplayer Edition (CS:DS)
//
// Files of the game stored in NitroFS (nitrofs/data in the project, inside the
// NDS file) instead of the RAM. Before, all the images, the models and the
// textures of all the maps were in the binary, so always in the RAM (1.2 MB of
// 4 MB): Mirage didn't have 12 KB left for a gun image. Now only what is used
// is loaded: the models of the current map, the image of the gun in the hands,
// the images of the shop page...
//
// If NitroFS can't be used (some loaders), the files are searched in the
// folder cs_data of the SD card (copy nitrofs/data there), like the sound bank.

#ifndef CS_FILES_H__
#define CS_FILES_H__

#include <stdio.h>
#include <stddef.h>

// Open a file of nitrofs/data (NULL: not found)
FILE *CS_FileOpen(const char *name);

// Load a whole file (malloc(), free() it), NULL: not found or no memory
void *CS_FileLoad(const char *name, size_t *size);

// Texture in a file (made by tools/make_textures.py, CSTX format). Used like
// the pointers to the data of the textures: all the texture functions of
// cs_textures.c accept it (the magic "CSTF" says that it is a file).
typedef struct
{
    char magic[4]; // "CSTF"
    const char *name;
} CS_TextureFile;

#define CS_TEXTURE_FILE_INIT(file) {{'C', 'S', 'T', 'F'}, file}

#endif // CS_FILES_H__
