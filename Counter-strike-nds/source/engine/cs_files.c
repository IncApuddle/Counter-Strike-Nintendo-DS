// SPDX-License-Identifier: MIT
//
// This file is part of Counter Strike Nintendo DS Multiplayer Edition (CS:DS)
//
// Files of nitrofs/data, see cs_files.h

#include <stdlib.h>
#include <string.h>

#include "cs_files.h"
#include "debug.h"

// NitroFS first, then the SD card / flashcard (folder cs_data)
static const char *filePaths[] = {
    "nitro:/data/%s",
    "fat:/cs_data/%s",
    "sd:/cs_data/%s",
    "cs_data/%s",
};

// Index of the path that worked last time (tried first)
static int lastPath = 0;

FILE *CS_FileOpen(const char *name)
{
    char path[96];
    int count = (int)(sizeof(filePaths) / sizeof(filePaths[0]));

    for (int n = 0; n < count; n++)
    {
        int i = (lastPath + n) % count;
        snprintf(path, sizeof(path), filePaths[i], name);
        // fopen() instead of access(): access() froze the game on an R4 Gold
        // Pro flashcard (see sounds.c)
        FILE *file = fopen(path, "rb");
        if (file != NULL)
        {
            lastPath = i;
            return file;
        }
    }

    char logText[96];
    snprintf(logText, sizeof(logText), "file: %s not found", name);
    bootLog(logText);
    return NULL;
}

void *CS_FileLoad(const char *name, size_t *size)
{
    if (size != NULL)
        *size = 0;

    FILE *file = CS_FileOpen(name);
    if (file == NULL)
        return NULL;

    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (length <= 0)
    {
        fclose(file);
        return NULL;
    }

    void *data = malloc(length);
    if (data == NULL)
    {
        char logText[96];
        snprintf(logText, sizeof(logText), "file: no memory for %s (%ld)", name, length);
        bootLog(logText);
        fclose(file);
        return NULL;
    }

    if (fread(data, 1, length, file) != (size_t)length)
    {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);

    if (size != NULL)
        *size = length;
    return data;
}
