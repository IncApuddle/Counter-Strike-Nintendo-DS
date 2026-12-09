// SPDX-License-Identifier: MIT
//
// Copyright (c) 2008-2022 Antonio Niño Díaz
// Copyright (c) 2026, Counter-Strike DS contributors
//
// BMP to NE_PAL256 texture loader with texture wrapping. Based on the BMP
// loader of Nitro Engine (NEFormats.c).

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cs_compat.h"
#include "cs_files.h"
#include "main.h"

// Real size (before the padding to a power of 2) of the loaded textures. An
// entry is removed when its material is deleted (CS_TextureForgetSize()), so
// the table only holds the materials that exist.
#define CS_MAX_TEXTURE_SIZES 96

static struct {
    const NE_Material *mat;
    int w, h;
} cs_texture_sizes[CS_MAX_TEXTURE_SIZES];

static int cs_texture_size_next; // Slot replaced when the table is full

static void cs_texture_size_save(const NE_Material *mat, int w, int h)
{
    int free_slot = -1;
    for (int i = 0; i < CS_MAX_TEXTURE_SIZES; i++)
    {
        if (cs_texture_sizes[i].mat == mat)
        {
            free_slot = i;
            break;
        }
        if (free_slot == -1 && cs_texture_sizes[i].mat == NULL)
            free_slot = i;
    }

    if (free_slot == -1)
    {
        // Should not happen: replace one entry only (before, the whole table
        // was cleared, and the textures loaded at the start of the game, like
        // the scope or the grenade icons, were then drawn squeezed)
        NE_DebugPrint("Texture size table full");
        free_slot = cs_texture_size_next;
        cs_texture_size_next = (cs_texture_size_next + 1) % CS_MAX_TEXTURE_SIZES;
    }

    cs_texture_sizes[free_slot].mat = mat;
    cs_texture_sizes[free_slot].w = w;
    cs_texture_sizes[free_slot].h = h;
}

void CS_TextureForgetSize(const NE_Material *mat)
{
    if (mat == NULL)
        return;
    for (int i = 0; i < CS_MAX_TEXTURE_SIZES; i++)
    {
        if (cs_texture_sizes[i].mat == mat)
            cs_texture_sizes[i].mat = NULL;
    }
}

bool CS_TextureIsRaw(const void *pointer)
{
    uintptr_t addr = (uintptr_t)pointer;
    if (addr < 0x02000000 || addr >= 0x03000000)
        return false;
    const u8 *p = pointer;
    return p[0] == 'C' && p[1] == 'S' && p[2] == 'T' && p[3] == 'X';
}

// Ready texture: the buffer and the palette point inside the data
static int cs_texture_prepare_raw(CS_PreparedTexture *out, const void *pointer)
{
    const u16 *header = (const u16 *)((const u8 *)pointer + 4);
    int sizex = header[0];
    int sizey = header[1];
    int texwidth = header[2];
    int bpp = header[3];
    int ncolors = header[4];
    int stride = header[5];
    int rowbytes = (bpp == 4) ? texwidth / 2 : texwidth;
    int minstride = (bpp == 4) ? (sizex + 1) / 2 : sizex;

    if (stride < minstride || stride > rowbytes || (stride & 1) ||
        sizex <= 0 || sizey <= 0 || sizex > 1024 || sizey > 1024 ||
        texwidth < sizex || texwidth < 8 || (texwidth & (texwidth - 1)) ||
        (bpp != 4 && bpp != 8) || ncolors <= 0 || ncolors > (1 << bpp))
    {
        NE_DebugPrint("Invalid CSTX texture");
        return 0;
    }

    out->palette = (u16 *)(header + 6);
    out->buffer = (u8 *)(out->palette + ncolors);
    out->texwidth = texwidth;
    out->width = sizex;
    out->height = sizey;
    out->numcolors = ncolors;
    out->format = (bpp == 4) ? NE_PAL16 : NE_PAL256;
    out->stride = (stride == rowbytes) ? 0 : stride;
    out->owned = false;
    out->owned_buffer = false;
    return 1;
}

static int cs_texture_prepare(CS_PreparedTexture *out, const void *pointer,
                              bool for_vblank);

static bool cs_texture_is_file(const void *pointer)
{
    uintptr_t addr = (uintptr_t)pointer;
    if (addr < 0x02000000 || addr >= 0x03000000)
        return false;
    const u8 *p = pointer;
    return p[0] == 'C' && p[1] == 'S' && p[2] == 'T' && p[3] == 'F';
}

// CSTX texture in a file (nitrofs/data): the header and the palette are read,
// the padded buffer is allocated. Returns the file, positioned at the first
// row (the rows are read directly at their place in the buffer: no other
// buffer), NULL on error.
static FILE *cs_texture_file_begin(CS_PreparedTexture *out, const CS_TextureFile *texFile,
                                   int *stride, int *rowbytes)
{
    FILE *file = CS_FileOpen(texFile->name);
    if (file == NULL)
        return NULL;

    u8 header[16];
    if (fread(header, 1, sizeof(header), file) != sizeof(header) || !CS_TextureIsRaw(header))
    {
        NE_DebugPrint("Invalid texture file");
        fclose(file);
        return NULL;
    }

    // Same checks as cs_texture_prepare_raw()
    const u16 *values = (const u16 *)(header + 4);
    int sizex = values[0];
    int sizey = values[1];
    int texwidth = values[2];
    int bpp = values[3];
    int ncolors = values[4];
    *stride = values[5];
    *rowbytes = (bpp == 4) ? texwidth / 2 : texwidth;
    int minstride = (bpp == 4) ? (sizex + 1) / 2 : sizex;
    if (*stride < minstride || *stride > *rowbytes || (*stride & 1) || sizex <= 0 || sizey <= 0 ||
        sizex > 1024 || sizey > 1024 || texwidth < sizex || texwidth < 8 || (texwidth & (texwidth - 1)) ||
        (bpp != 4 && bpp != 8) || ncolors <= 0 || ncolors > (1 << bpp))
    {
        NE_DebugPrint("Invalid texture file");
        fclose(file);
        return NULL;
    }

    u16 *palette = malloc(ncolors * sizeof(u16));
    u8 *buffer = calloc(*rowbytes * sizey, 1);
    if (palette == NULL || buffer == NULL ||
        fread(palette, sizeof(u16), ncolors, file) != (size_t)ncolors)
    {
        NE_DebugPrint("Texture file: no memory or too short");
        free(palette);
        free(buffer);
        fclose(file);
        return NULL;
    }

    out->buffer = buffer;
    out->palette = palette;
    out->texwidth = texwidth;
    out->width = sizex;
    out->height = sizey;
    out->numcolors = ncolors;
    out->format = (bpp == 4) ? NE_PAL16 : NE_PAL256;
    out->stride = 0;
    out->owned = true; // buffer and palette freed by CS_TextureFreePrepared()
    out->owned_buffer = false;
    return file;
}

// Read rows of a texture file (from the row firstRow), false on error
static bool cs_texture_file_read_rows(FILE *file, CS_PreparedTexture *out, int stride, int rowbytes,
                                      int firstRow, int rowCount)
{
    for (int y = firstRow; y < firstRow + rowCount; y++)
    {
        if (fread(out->buffer + y * rowbytes, 1, stride, file) != (size_t)stride)
            return false;
    }
    return true;
}

// Texture file read at once (textures loaded now)
static int cs_texture_prepare_file(CS_PreparedTexture *out, const CS_TextureFile *texFile)
{
    int stride, rowbytes;
    FILE *file = cs_texture_file_begin(out, texFile, &stride, &rowbytes);
    if (file == NULL)
        return 0;

    bool ok = cs_texture_file_read_rows(file, out, stride, rowbytes, 0, out->height);
    fclose(file);
    if (!ok)
    {
        NE_DebugPrint("Texture file too short");
        CS_TextureFreePrepared(out);
        return 0;
    }
    return 1;
}

// For CS_MaterialTexLoadPrepared() during the vertical blank: everything must
// be ready for a single copy to VRAM (there is only time for one copy before
// the 3D engine starts drawing the next frame), so a CSTX texture with rows
// shorter than the texture is padded here, in main RAM (only a fast copy of
// the rows, no conversion).
int CS_TexturePrepareBMP(CS_PreparedTexture *out, const void *pointer)
{
    return cs_texture_prepare(out, pointer, true);
}

static int cs_texture_pad_rows(CS_PreparedTexture *out)
{
    if (out->stride == 0)
        return 1;

    int rowbytes = (out->format == NE_PAL16) ? out->texwidth / 2 : out->texwidth;
    u8 *buffer = calloc(rowbytes * out->height, 1);
    if (buffer == NULL)
    {
        NE_DebugPrint("Not enough memory");
        return 0;
    }

    const u8 *src = out->buffer;
    for (int y = 0; y < out->height; y++)
        memcpy(buffer + y * rowbytes, src + y * out->stride, out->stride);

    // Only the buffer is allocated, the palette stays inside the data
    out->buffer = buffer;
    out->stride = 0;
    out->owned_buffer = true;
    return 1;
}

static int cs_texture_prepare(CS_PreparedTexture *out, const void *pointer,
                              bool for_vblank)
{
    NE_AssertPointer(out, "NULL prepared texture pointer");
    NE_AssertPointer(pointer, "NULL data pointer");

    if (out == NULL || pointer == NULL)
        return 0;

    out->buffer = NULL;
    out->palette = NULL;
    out->stride = 0;
    out->owned = false;
    out->owned_buffer = false;

    // The data must be in main RAM. A garbage pointer would crash the game
    // with BlocksDS (the old modified engine just failed to load the texture).
    uintptr_t addr = (uintptr_t)pointer;
    if (addr < 0x02000000 || addr >= 0x03000000)
    {
        NE_DebugPrint("Invalid BMP pointer");
        return 0;
    }

    if (cs_texture_is_file(pointer))
        return cs_texture_prepare_file(out, pointer);

    if (CS_TextureIsRaw(pointer))
    {
        if (!cs_texture_prepare_raw(out, pointer))
            return 0;
        return for_vblank ? cs_texture_pad_rows(out) : 1;
    }

    const NE_BMPHeader *header = pointer;
    const NE_BMPInfoHeader *infoheader =
        (const void *)((const u8 *)header + sizeof(NE_BMPHeader));

    if (header->type != 0x4D42)
    {
        NE_DebugPrint("Not a BMP file");
        return 0;
    }

    int sizex = (int32_t)infoheader->width;
    int sizey = (int32_t)infoheader->height;

    // Negative height means that the image is stored from top to bottom
    bool top_down = false;
    if (sizey < 0)
    {
        sizey = -sizey;
        top_down = true;
    }

    if (sizex <= 0 || sizey <= 0 || sizex > 1024 || sizey > 1024)
    {
        NE_DebugPrint("Invalid BMP size (%d, %d)", sizex, sizey);
        return 0;
    }

    if (infoheader->compression != 0)
    {
        NE_DebugPrint("Compressed BMP not supported");
        return 0;
    }

    int bits = infoheader->bits;
    if (bits != 8 && bits != 4)
    {
        NE_DebugPrint("Unsupported depth for NE_PAL256 conversion (%d)", bits);
        return 0;
    }

    // The palette is right after the info header (its size is in the header)
    const u8 *palettedata = (const u8 *)infoheader + infoheader->size;
    const u8 *imagedata = (const u8 *)header + header->offset;

    int maxcolors = (bits == 8) ? 256 : 16;
    int numcolors = infoheader->ncolors;
    if (numcolors <= 0 || numcolors > maxcolors)
        numcolors = maxcolors;

    u16 *palettebuffer = calloc(256, sizeof(u16));
    if (palettebuffer == NULL)
    {
        NE_DebugPrint("Not enough memory");
        return 0;
    }

    for (int i = 0; i < numcolors; i++)
    {
        u8 b = palettedata[(i << 2) + 0];
        u8 g = palettedata[(i << 2) + 1];
        u8 r = palettedata[(i << 2) + 2];
        palettebuffer[i] = RGB15(r >> 3, g >> 3, b >> 3);
    }

    // Since Nitro Engine 0.15 the width of a texture must be a power of 2 (the
    // old modified engine resized textures automatically). The texture is
    // padded with color 0 up to the next power of 2, and the real size is saved
    // so that only the real part of the texture is drawn (see the CS_2D and
    // CS_Sprite functions below).
    int texwidth = 8;
    while (texwidth < sizex)
        texwidth <<= 1;

    u8 *buffer = calloc(texwidth * sizey, 1);
    if (buffer == NULL)
    {
        NE_DebugPrint("Not enough memory");
        free(palettebuffer);
        return 0;
    }

    // Rows are padded to a multiple of 4 bytes
    int stride = ((sizex * bits + 31) / 32) * 4;

    for (int y = 0; y < sizey; y++)
    {
        int srcy = top_down ? y : (sizey - y - 1);
        const u8 *src = imagedata + srcy * stride;
        u8 *dst = buffer + y * texwidth;

        if (bits == 8)
        {
            for (int x = 0; x < sizex; x++)
                dst[x] = src[x];
        }
        else
        {
            for (int x = 0; x < sizex; x++)
            {
                u8 value = src[x >> 1];
                dst[x] = (x & 1) ? (value & 0x0F) : (value >> 4);
            }
        }
    }

    out->buffer = buffer;
    out->palette = palettebuffer;
    out->texwidth = texwidth;
    out->width = sizex;
    out->height = sizey;
    out->numcolors = maxcolors;
    out->format = NE_PAL256;
    out->owned = true;
    return 1;
}

void CS_TextureFreePrepared(CS_PreparedTexture *prepared)
{
    if (prepared == NULL)
        return;
    if (prepared->owned)
    {
        free(prepared->buffer);
        free(prepared->palette);
    }
    else if (prepared->owned_buffer)
    {
        free(prepared->buffer);
    }
    prepared->owned = false;
    prepared->owned_buffer = false;
    prepared->buffer = NULL;
    prepared->palette = NULL;
}

int CS_MaterialTexLoadPrepared(NE_Material *tex, NE_Palette *pal,
                               const CS_PreparedTexture *prepared,
                               bool transpcolor)
{
    NE_AssertPointer(tex, "NULL material pointer");
    NE_AssertPointer(pal, "NULL palette pointer");
    NE_AssertPointer(prepared, "NULL prepared texture pointer");

    if (tex == NULL || pal == NULL || prepared == NULL ||
        prepared->buffer == NULL || prepared->palette == NULL)
        return 0;

    NE_TextureFlags flags = NE_TEXGEN_TEXCOORD | NE_TEXTURE_WRAP_S
                          | NE_TEXTURE_WRAP_T;
    if (transpcolor)
        flags |= NE_TEXTURE_COLOR0_TRANSPARENT;

    // Rows shorter than the texture: the VRAM is reserved with any data (the
    // start of main RAM, always readable) and the rows are copied after that.
    const void *src = prepared->buffer;
    if (prepared->stride != 0)
        src = (const void *)0x02000000;

    int ret = NE_MaterialTexLoad(tex, prepared->format, prepared->texwidth,
                                 prepared->height, flags, (void *)src);
    if (ret == 0)
    {
        NE_DebugPrint("Error while loading texture");
        return 0;
    }

    if (prepared->stride != 0)
    {
        // The VRAM only accepts 16 and 32 bit writes
        int rowbytes = (prepared->format == NE_PAL16) ? prepared->texwidth / 2
                                                      : prepared->texwidth;
        int copy = prepared->stride >> 1;
        int pad = (rowbytes - prepared->stride) >> 1;
        u16 *dst = NE_TextureDrawingStart(tex);
        const u16 *row = (const u16 *)prepared->buffer;
        for (int y = 0; y < prepared->height; y++)
        {
            for (int x = 0; x < copy; x++)
                *dst++ = row[x];
            for (int x = 0; x < pad; x++)
                *dst++ = 0;
            row += copy;
        }
        NE_TextureDrawingEnd();
    }

    // Load the full palette (unused entries are black), like Nitro Engine 0.7.0
    // did, in case some pixel uses an index past the colors stored in the BMP.
    ret = NE_PaletteLoad(pal, prepared->palette, prepared->numcolors,
                         prepared->format);
    if (ret == 0)
    {
        NE_DebugPrint("Error while loading palette");
        return 0;
    }

    NE_MaterialSetPalette(tex, pal);
    cs_texture_size_save(tex, prepared->width, prepared->height);
    return 1;
}

/**
 * @brief Same as CS_MaterialTexLoadBMPtoRGB256(), but an 8 bpp BMP that only
 * uses the 16 first colors is loaded as a 16 colors texture (NE_PAL16): half
 * of the VRAM, and the conversion only needs a buffer of half of the size in
 * RAM (no 8 bpp copy). Used for the big images (map view: 256x177): online,
 * with a big map (Mirage), there wasn't enough free RAM for the 8 bpp copy.
 */
int CS_MaterialTexLoadBMPCompact(NE_Material *tex, NE_Palette *pal,
                                 const void *pointer, bool transpcolor)
{
    if (tex == NULL || pal == NULL || pointer == NULL)
        return 0;

    uintptr_t addr = (uintptr_t)pointer;
    if (addr < 0x02000000 || addr >= 0x03000000)
        return 0;

    // Ready textures are already in the smallest format
    if (CS_TextureIsRaw(pointer) || cs_texture_is_file(pointer))
        return CS_MaterialTexLoadBMPtoRGB256(tex, pal, pointer, transpcolor);

    const NE_BMPHeader *header = pointer;
    const NE_BMPInfoHeader *infoheader =
        (const void *)((const u8 *)header + sizeof(NE_BMPHeader));

    int sizex = (int32_t)infoheader->width;
    int sizey = (int32_t)infoheader->height;
    bool top_down = sizey < 0;
    if (top_down)
        sizey = -sizey;

    // Only uncompressed 8 bpp BMP files, the others use the normal loader
    if (header->type != 0x4D42 || infoheader->compression != 0 || infoheader->bits != 8 ||
        sizex <= 0 || sizey <= 0 || sizex > 1024 || sizey > 1024)
        return CS_MaterialTexLoadBMPtoRGB256(tex, pal, pointer, transpcolor);

    const u8 *palettedata = (const u8 *)infoheader + infoheader->size;
    const u8 *imagedata = (const u8 *)header + header->offset;
    int stride = ((sizex * 8 + 31) / 32) * 4;

    // Only the 16 first colors?
    for (int y = 0; y < sizey; y++)
    {
        const u8 *src = imagedata + y * stride;
        for (int x = 0; x < sizex; x++)
        {
            if (src[x] >= 16)
                return CS_MaterialTexLoadBMPtoRGB256(tex, pal, pointer, transpcolor);
        }
    }

    int texwidth = 8;
    while (texwidth < sizex)
        texwidth <<= 1;

    // 2 pixels per byte, the left pixel in the low 4 bits, padded with color 0
    u8 *buffer = calloc(texwidth / 2 * sizey, 1);
    if (buffer == NULL)
    {
        NE_DebugPrint("Not enough memory");
        return 0;
    }

    for (int y = 0; y < sizey; y++)
    {
        int srcy = top_down ? y : (sizey - y - 1);
        const u8 *src = imagedata + srcy * stride;
        u8 *dst = buffer + y * (texwidth / 2);
        for (int x = 0; x < sizex; x++)
        {
            if (x & 1)
                dst[x >> 1] |= src[x] << 4;
            else
                dst[x >> 1] |= src[x];
        }
    }

    u16 palette[16];
    int numcolors = infoheader->ncolors;
    if (numcolors <= 0 || numcolors > 16)
        numcolors = 16;
    for (int i = 0; i < 16; i++)
    {
        if (i < numcolors)
        {
            u8 b = palettedata[(i << 2) + 0];
            u8 g = palettedata[(i << 2) + 1];
            u8 r = palettedata[(i << 2) + 2];
            palette[i] = RGB15(r >> 3, g >> 3, b >> 3);
        }
        else
        {
            palette[i] = 0;
        }
    }

    NE_TextureFlags flags = NE_TEXGEN_TEXCOORD | NE_TEXTURE_WRAP_S | NE_TEXTURE_WRAP_T;
    if (transpcolor)
        flags |= NE_TEXTURE_COLOR0_TRANSPARENT;

    int ret = NE_MaterialTexLoad(tex, NE_PAL16, texwidth, sizey, flags, buffer);
    free(buffer);
    if (ret == 0)
    {
        NE_DebugPrint("Error while loading 16 colors texture");
        return 0;
    }

    ret = NE_PaletteLoad(pal, palette, 16, NE_PAL16);
    if (ret == 0)
    {
        NE_DebugPrint("Error while loading palette");
        return 0;
    }

    NE_MaterialSetPalette(tex, pal);
    cs_texture_size_save(tex, sizex, sizey);
    return 1;
}

/**
 * @brief Load a raw 16 colors texture (see tools/make_map_ui.py: u16 width,
 * height, texture width, 0, then 16 u16 palette entries, then the pixels, 2
 * per byte). The data is copied to VRAM directly, no buffer in RAM is needed.
 */
int CS_MaterialTexLoadRawPal16(NE_Material *tex, NE_Palette *pal,
                               const void *pointer, bool transpcolor)
{
    if (tex == NULL || pal == NULL || pointer == NULL)
        return 0;

    const u16 *header = pointer;
    int sizex = header[0];
    int sizey = header[1];
    int texwidth = header[2];
    const u16 *palette = header + 4;
    const u8 *pixels = (const u8 *)(palette + 16);

    NE_TextureFlags flags = NE_TEXGEN_TEXCOORD | NE_TEXTURE_WRAP_S | NE_TEXTURE_WRAP_T;
    if (transpcolor)
        flags |= NE_TEXTURE_COLOR0_TRANSPARENT;

    if (NE_MaterialTexLoad(tex, NE_PAL16, texwidth, sizey, flags, pixels) == 0)
    {
        NE_DebugPrint("Error while loading 16 colors texture");
        return 0;
    }
    if (NE_PaletteLoad(pal, palette, 16, NE_PAL16) == 0)
    {
        NE_DebugPrint("Error while loading palette");
        return 0;
    }

    NE_MaterialSetPalette(tex, pal);
    cs_texture_size_save(tex, sizex, sizey);
    return 1;
}

/**
 * @brief Load a raw 256x256 NE_PAL256 texture (see tools/make_map_textures.py:
 * 256 u16 palette entries, then the pixels, top row first). The data is copied
 * to VRAM directly, no buffer in RAM is needed.
 */
int CS_MaterialTexLoadRaw256(NE_Material *tex, NE_Palette *pal,
                             const void *pointer, bool transpcolor)
{
    if (tex == NULL || pal == NULL || pointer == NULL)
        return 0;

    CS_PreparedTexture prepared = { 0 };
    prepared.format = NE_PAL256;
    prepared.palette = (u16 *)pointer;
    prepared.buffer = (u8 *)pointer + 256 * sizeof(u16);
    prepared.texwidth = 256;
    prepared.width = 256;
    prepared.height = 256;
    prepared.numcolors = 256;
    return CS_MaterialTexLoadPrepared(tex, pal, &prepared, transpcolor);
}

int CS_MaterialTexLoadBMPtoRGB256(NE_Material *tex, NE_Palette *pal,
                                  const void *pointer, bool transpcolor)
{
    NE_AssertPointer(tex, "NULL material pointer");
    NE_AssertPointer(pal, "NULL palette pointer");

    if (tex == NULL || pal == NULL)
        return 0;

    // Loaded now (not during the vertical blank): a CSTX texture is copied
    // from the data directly, without any buffer
    CS_PreparedTexture prepared;
    if (!cs_texture_prepare(&prepared, pointer, false))
        return 0;

    int ret = CS_MaterialTexLoadPrepared(tex, pal, &prepared, transpcolor);
    CS_TextureFreePrepared(&prepared);
    return ret;
}

// Deferred loading
// ----------------

#define CS_MAX_DEFERRED_TEXTURES 8

static struct {
    bool used;
    NE_Material **mat;
    NE_Palette **pal;
    bool transpcolor;
    CS_PreparedTexture prepared;
    // Texture file read a bit every frame (reading 10 KB at once from the
    // card took more than a frame: the screens blinked)
    FILE *file;
    // Texture file to open (opened when the files are read, not when the
    // texture is queued: that happens before the screens are swapped)
    const void *fileToOpen;
    // The texture file isn't read completely yet
    bool loading;
    int rowsRead;
    int stride;
    int rowbytes;
    // Texture of the bottom screen (see CS_TextureLoadDeferredBottom())
    bool bottom;
} cs_deferred[CS_MAX_DEFERRED_TEXTURES];

// Set by CS_TextureLoadDeferredBottom() for the next queued texture
static bool cs_next_bottom = false;

// Bytes of texture files read per frame (all the textures)
#define CS_FILE_READ_PER_FRAME 2048

static void cs_deferred_close(int i)
{
    if (cs_deferred[i].file != NULL)
    {
        fclose(cs_deferred[i].file);
        cs_deferred[i].file = NULL;
    }
}

void CS_TextureCancelDeferred(NE_Material **mat)
{
    for (int i = 0; i < CS_MAX_DEFERRED_TEXTURES; i++)
    {
        if (cs_deferred[i].used && cs_deferred[i].mat == mat)
        {
            cs_deferred_close(i);
            CS_TextureFreePrepared(&cs_deferred[i].prepared);
            cs_deferred[i].used = false;
        }
    }
}

static void cs_texture_replace(NE_Material **mat, NE_Palette **pal,
                               const CS_PreparedTexture *prepared,
                               bool transpcolor)
{
    // Don't use CS_MaterialDeleteSafe() here, it cancels deferred loads
    if (*mat != NULL)
    {
        CS_TextureForgetSize(*mat);
        NE_MaterialDelete(*mat);
    }
    if (*pal != NULL)
        NE_PaletteDelete(*pal);

    *mat = NE_MaterialCreate();
    *pal = NE_PaletteCreate();
    CS_MaterialTexLoadPrepared(*mat, *pal, prepared, transpcolor);
}

int CS_TextureLoadDeferred(NE_Material **mat, NE_Palette **pal,
                           const void *bmp, bool transpcolor)
{
    if (mat == NULL || pal == NULL)
        return 0;

    // A newer texture replaces a texture that wasn't loaded yet
    CS_TextureCancelDeferred(mat);

    int slot = -1;
    for (int i = 0; i < CS_MAX_DEFERRED_TEXTURES; i++)
    {
        if (!cs_deferred[i].used)
        {
            slot = i;
            break;
        }
    }

    // Texture file: opened and read a bit every frame by
    // CS_TextureReadFiles(), nothing is read now
    if (cs_texture_is_file(bmp) && slot != -1)
    {
        if (*mat == NULL)
            *mat = NE_MaterialCreate();

        CS_PreparedTexture empty = { 0 };
        cs_deferred[slot].used = true;
        cs_deferred[slot].mat = mat;
        cs_deferred[slot].pal = pal;
        cs_deferred[slot].transpcolor = transpcolor;
        cs_deferred[slot].prepared = empty;
        cs_deferred[slot].file = NULL;
        cs_deferred[slot].fileToOpen = bmp;
        cs_deferred[slot].loading = true;
        cs_deferred[slot].rowsRead = 0;
        cs_deferred[slot].bottom = cs_next_bottom;
        return 1;
    }

    CS_PreparedTexture prepared;
    if (!CS_TexturePrepareBMP(&prepared, bmp))
    {
        // Not enough memory for the padded copy (the RAM is full or cut in
        // small pieces, like on Mirage): a ready texture is loaded now from
        // its data, without buffer (the rows are padded in VRAM). It may
        // blink once, but the right texture is shown (before: the old gun
        // stayed on screen).
        if (!CS_TextureIsRaw(bmp) || !cs_texture_prepare(&prepared, bmp, false))
        {
            NE_DebugPrint("Deferred texture: can't prepare");
            return 0;
        }
        NE_DebugPrint("Deferred texture: no memory, loaded now");
        cs_texture_replace(mat, pal, &prepared, transpcolor);
        CS_TextureFreePrepared(&prepared);
        return 1;
    }

    if (slot == -1)
    {
        // Queue full (shouldn't happen): load now
        cs_texture_replace(mat, pal, &prepared, transpcolor);
        CS_TextureFreePrepared(&prepared);
        return 1;
    }

    // Empty material until the texture is loaded (not drawn)
    if (*mat == NULL)
        *mat = NE_MaterialCreate();

    cs_deferred[slot].used = true;
    cs_deferred[slot].mat = mat;
    cs_deferred[slot].pal = pal;
    cs_deferred[slot].transpcolor = transpcolor;
    cs_deferred[slot].prepared = prepared;
    cs_deferred[slot].file = NULL;
    cs_deferred[slot].fileToOpen = NULL;
    cs_deferred[slot].loading = false;
    cs_deferred[slot].bottom = cs_next_bottom;
    return 1;
}

static void cs_texture_apply_ready(void)
{
    // Frames waited for a good moment to load the textures
    static int waitedFrames = 0;

    for (int i = 0; i < CS_MAX_DEFERRED_TEXTURES; i++)
    {
        // Not used, or file not read yet
        if (!cs_deferred[i].used || cs_deferred[i].loading)
            continue;

        // The 3D engine starts drawing the next frame at line 214. If the frame
        // was late (the wait for the vertical blank was skipped) or there is
        // no time left, load the rest on the next frame. If the game is too
        // slow for too long, load anyway (better a blink than no texture).
        int line = REG_VCOUNT;
        if ((line < 192 || line > 205) && waitedFrames < 30)
        {
            waitedFrames++;
            return;
        }
        waitedFrames = 0;

        CS_PreparedTexture prepared = cs_deferred[i].prepared;
        NE_Material **mat = cs_deferred[i].mat;
        NE_Palette **pal = cs_deferred[i].pal;
        bool transpcolor = cs_deferred[i].transpcolor;
        bool bottom = cs_deferred[i].bottom;
        cs_deferred[i].used = false;

        cs_texture_replace(mat, pal, &prepared, transpcolor);
        CS_TextureFreePrepared(&prepared);

        // Bottom screen texture: draw the bottom screen a few more frames to
        // show it (see CS_TextureApplyDeferred())
        if (bottom && UpdateBottomScreenFrameCount < 4)
            SetUpdateBottomScreenOneFrame(4);
    }
}

// Read the texture files a bit. Called after the scene is sent to the 3D
// engine (see CS_TextureReadFiles() in cs_compat.h).
void CS_TextureReadFiles(void)
{
    int budget = CS_FILE_READ_PER_FRAME;
    for (int i = 0; i < CS_MAX_DEFERRED_TEXTURES && budget > 0; i++)
    {
        if (!cs_deferred[i].used || !cs_deferred[i].loading)
            continue;

        CS_PreparedTexture *prepared = &cs_deferred[i].prepared;

        // Open the file and read the header and the palette
        if (cs_deferred[i].file == NULL)
        {
            int stride, rowbytes;
            FILE *file = cs_texture_file_begin(prepared, cs_deferred[i].fileToOpen, &stride, &rowbytes);
            if (file == NULL)
            {
                cs_deferred[i].used = false;
                continue;
            }
            cs_deferred[i].file = file;
            cs_deferred[i].stride = stride;
            cs_deferred[i].rowbytes = rowbytes;
            cs_deferred[i].rowsRead = 0;
            budget -= 16 + prepared->numcolors * 2;
            if (budget <= 0)
                break;
        }

        int rows = budget / cs_deferred[i].stride;
        if (rows < 1)
            rows = 1;
        if (rows > prepared->height - cs_deferred[i].rowsRead)
            rows = prepared->height - cs_deferred[i].rowsRead;

        if (!cs_texture_file_read_rows(cs_deferred[i].file, prepared, cs_deferred[i].stride,
                                       cs_deferred[i].rowbytes, cs_deferred[i].rowsRead, rows))
        {
            NE_DebugPrint("Texture file too short");
            cs_deferred_close(i);
            CS_TextureFreePrepared(prepared);
            cs_deferred[i].used = false;
            continue;
        }
        cs_deferred[i].rowsRead += rows;
        budget -= rows * cs_deferred[i].stride;

        // Complete: copied to VRAM at the next vertical blank
        if (cs_deferred[i].rowsRead >= prepared->height)
        {
            cs_deferred_close(i);
            cs_deferred[i].loading = false;
        }
    }
}

void CS_TextureApplyDeferred(void)
{
    // Only the copies to VRAM here: they must be done at the start of the
    // vertical blank. The files are read by CS_TextureReadFiles().
    cs_texture_apply_ready();

    // While a bottom screen texture is read, the bottom screen is kept being
    // drawn. Each time the game goes from drawing only the top screen to
    // drawing both screens, a frame of garbage can be seen. Before, the
    // bottom screen stopped being drawn before the image was read, and it was
    // drawn again when it was ready: twice the garbage.
    for (int i = 0; i < CS_MAX_DEFERRED_TEXTURES; i++)
    {
        if (cs_deferred[i].used && cs_deferred[i].bottom)
        {
            if (UpdateBottomScreenFrameCount < 2)
                SetUpdateBottomScreenOneFrame(2);
            break;
        }
    }
}

int CS_TextureLoadDeferredBottom(NE_Material **mat, NE_Palette **pal,
                                 const void *bmp, bool transpcolor)
{
    cs_next_bottom = true;
    int ret = CS_TextureLoadDeferred(mat, pal, bmp, transpcolor);
    cs_next_bottom = false;
    return ret;
}

// Real sizes of textures
// ----------------------

void CS_TextureGetRealSize(const NE_Material *mat, int *w, int *h)
{
    for (int i = 0; i < CS_MAX_TEXTURE_SIZES; i++)
    {
        if (cs_texture_sizes[i].mat == mat)
        {
            *w = cs_texture_sizes[i].w;
            *h = cs_texture_sizes[i].h;
            return;
        }
    }

    *w = NE_TextureGetSizeX(mat);
    *h = NE_TextureGetSizeY(mat);
}

void CS_2DDrawTexturedQuad(s16 x1, s16 y1, s16 x2, s16 y2, s16 z,
                           const NE_Material *mat)
{
    // Texture not loaded yet (deferred loading)
    if (mat == NULL || mat->texindex == NE_NO_TEXTURE)
        return;

    int w, h;
    CS_TextureGetRealSize(mat, &w, &h);
    NE_2DDrawTexturedQuadColorCanvas(x1, y1, x2, y2, z, 0, 0, w, h, mat,
                                     mat->color);
}

void CS_2DDrawTexturedQuadColor(s16 x1, s16 y1, s16 x2, s16 y2, s16 z,
                                const NE_Material *mat, u32 color)
{
    // Texture not loaded yet (deferred loading)
    if (mat == NULL || mat->texindex == NE_NO_TEXTURE)
        return;

    int w, h;
    CS_TextureGetRealSize(mat, &w, &h);
    NE_2DDrawTexturedQuadColorCanvas(x1, y1, x2, y2, z, 0, 0, w, h, mat,
                                     color);
}

void CS_SpriteSetMaterial(NE_Sprite *sprite, NE_Material *mat)
{
    int w, h;
    CS_TextureGetRealSize(mat, &w, &h);
    NE_SpriteSetMaterial(sprite, mat);
    NE_SpriteSetMaterialCanvas(sprite, 0, 0, w, h);
    NE_SpriteSetSize(sprite, w, h);
}

// Raw map textures and minimaps in files (nitrofs/data)
// -----------------------------------------------------

int CS_MaterialTexLoadRaw256File(NE_Material *tex, NE_Palette *pal, const char *name, bool transpcolor)
{
    void *data = CS_FileLoad(name, NULL);
    if (data == NULL)
        return 0;
    int ret = CS_MaterialTexLoadRaw256(tex, pal, data, transpcolor);
    free(data);
    return ret;
}

int CS_MaterialTexLoadRawPal16File(NE_Material *tex, NE_Palette *pal, const char *name, bool transpcolor)
{
    void *data = CS_FileLoad(name, NULL);
    if (data == NULL)
        return 0;
    int ret = CS_MaterialTexLoadRawPal16(tex, pal, data, transpcolor);
    free(data);
    return ret;
}
