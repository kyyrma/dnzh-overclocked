#ifndef ASSET_DATA_H
#define ASSET_DATA_H

#include <stddef.h>
#include <stdint.h>

/* Zeroed, 16-byte aligned storage for the lifetime of the game */
void *asset_alloc(size_t bytes);

static inline uint16_t read_be16(const void *src)
{
    const uint8_t *p = src;
    return (uint16_t)((p[0] << 8) | p[1]);
}

static inline uint32_t read_be32(const void *src)
{
    const uint8_t *p = src;
    return ((uint32_t)read_be16(p) << 16) | read_be16(p + 2);
}

#endif
