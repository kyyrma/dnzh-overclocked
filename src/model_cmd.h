#ifndef MODEL_CMD_H
#define MODEL_CMD_H

#include "common.h"

/* The game keeps a model's geometry as a list of commands, each one byte of opcode and then its operands. */

#define MODEL_SLOTS 256 /* point indices addressed by one-byte vertex slots */

enum {
    CMD_VERTICES_8,
    CMD_VERTICES_16,
    CMD_PALETTE,
    CMD_PALETTE_ALT,
    CMD_TEXTURE,
    CMD_TEXTURE_ALT,
    CMD_TRIANGLE,
    CMD_END,
    CMD_COLOUR = 13,
};

/* a model display command's length in bytes with its operands, or 0 for an unknown command */
static inline s32 model_cmd_length(const u8 *cmd)
{
    switch (cmd[0])
    {
    case CMD_VERTICES_8:
        return 3 + (cmd[2] * 3);
    case CMD_VERTICES_16:
        return 3 + (cmd[2] * 4);
    case CMD_PALETTE:
    case CMD_PALETTE_ALT:
    case CMD_TEXTURE:
    case CMD_TEXTURE_ALT:
        return 2;
    case CMD_COLOUR:
        return 3;
    case CMD_TRIANGLE:
        return 4;
    case CMD_END:
        return 1;
    default:
        return 0;
    }
}

/* vertex i of a CMD_VERTICES_8 or CMD_VERTICES_16: a point index of 1 or 2 bytes, then s and t */
static inline const u8 *model_cmd_vertex(const u8 *cmd, s32 i)
{
    return &cmd[3 + (i * ((cmd[0] == CMD_VERTICES_16) ? 4 : 3))];
}

static inline s32 model_cmd_point(const u8 *cmd, s32 i)
{
    const u8 *vertex = model_cmd_vertex(cmd, i);

    return (cmd[0] == CMD_VERTICES_16) ? ((vertex[0] << 8) | vertex[1]) : vertex[0];
}

static inline const u8 *model_cmd_texcoord(const u8 *cmd, s32 i)
{
    return model_cmd_vertex(cmd, i) + ((cmd[0] == CMD_VERTICES_16) ? 2 : 1);
}

static inline void model_cmd_load_points(const u8 *cmd, s32 slots[MODEL_SLOTS])
{
    s32 i;

    for (i = 0; i < cmd[2]; i++)
        slots[(cmd[1] + i) % MODEL_SLOTS] = model_cmd_point(cmd, i);
}

static inline bool model_cmd_triangle(const u8 *cmd, const s32 slots[MODEL_SLOTS], s32 pointCount, s32 indices[3])
{
    s32 i;

    for (i = 0; i < 3; i++)
        indices[i] = slots[cmd[1 + i]];
    return (indices[0] < pointCount) && (indices[1] < pointCount) && (indices[2] < pointCount);
}

#endif
