// Generic entity container

static inline void update_entity_dist_y(unsigned char index) {
    EntityDistY[index] = TileMidDistLut[((unsigned char)EntityPixelY[index]) & 7];
}

// Converts isometric tile coords to screen pixel coords.
// Uses ISO_TILE_W/H and ISO_ORIGIN_X/Y from defines.h
static inline void iso_tile_to_screen(unsigned char tileX, unsigned char tileY, signed short *outX, signed short *outY) {
    signed short dx = ((signed short)tileX - (signed short)tileY) << 3; // (ISO_TILE_W / 2)
    signed short dy = ((signed short)tileX + (signed short)tileY) << 2; // (ISO_TILE_H / 2)
    *outX = (signed short)ISO_ORIGIN_X + dx;
    *outY = (signed short)ISO_ORIGIN_Y + dy;
}

// Converts map tile coords to a linear index.
static inline unsigned short tile_to_index(unsigned char tileX, unsigned char tileY) {
    return ((unsigned short)tileY * WORLD_MAP_WIDTH) + tileX;
}

// Converts a linear index into map tile coords.
static inline void index_to_tile(unsigned short index, unsigned char *tileX, unsigned char *tileY) {
    *tileY = (unsigned char)(index / WORLD_MAP_WIDTH);
    *tileX = (unsigned char)(index - ((unsigned short)(*tileY) * WORLD_MAP_WIDTH));
}

// Sets the entity tile and screen position from a map tile index.
static inline void set_entity_position_by_tile_index(unsigned char index, unsigned short tileIndex) {
    unsigned char tileX;
    unsigned char tileY;
    signed short screenX;
    signed short screenY;

    index_to_tile(tileIndex, &tileX, &tileY);
    iso_tile_to_screen(tileX, tileY, &screenX, &screenY);

    EntityTile[index] = tileIndex;
    EntityX[index] = (unsigned short)screenX;
    EntityY[index] = (unsigned short)screenY;
}
