// Shared helpers and utilities
void clear_sprites(void) {
    SMS_initSprites();
    UNSAFE_SMS_copySpritestoSAT();
}

void clear_VRAM(void) {
    // TODO define the hardcoded tile indexes when we have assets
    // TODO: TILE_MAP_0 used to refer a tile with black background
    // SMS_VRAMmemsetW(0,0, TILE_MAP_0);
    clear_sprites();
}

void clear_screen(unsigned short tileId) {
    SMS_VRAMmemsetW(XYtoADDR(0,0), tileId, 2048);
}

// Reset the game and all global variables to the initial state
void reset_global_variables(void) {
    clear_sprites();
    SMS_setBGScrollX(0);
    SMS_setBGScrollY(0);
    SMS_setLineCounter(0);
    SMS_disableLineInterrupt();
    SubState = 0;
    FrameCounter = 0;
    Timer = 0;
    Paused = 0;
    GameRunning = 0;
    GameOver = 0;
    Zone = 0;
    CameraX = 0;
    CameraY = 0;
    ScrollX = 0;
    ScrollY = 0;
    CameraTarget = 0;
    KeysPressed = 0;
    KeysHeld = 0;
    Track = 0;
    PrevTrack = 0;
    Sfx = 0;
    SfxBank = 0;
    AudioBank = 0;
    Score = 0;
    HighScore = 0;
    Difficulty = 0;
    ScoreDelta = 0;
    ScoreTimer = 0;
    Lives = 0;
    SpeedLevel = 0;

    for (unsigned char i = 0; i < MAX_ENTITIES; i++) {
        EntityType[i] = ENTITY_EMPTY;
        EntityTile[i] = 0;
        EntityPrevTile[i] = 0;
        EntityX[i] = 0;
        EntityY[i] = 0;
        EntityPixelX[i] = 0;
        EntityPixelY[i] = 0;
        EntityDistX[i] = 0;
        EntityDistY[i] = 0;
        EntityDir[i] = DIRECTION_NONE;
        EntityState[i] = ENTITY_STATE_NONE;
        EntitySubState[i] = 0;
        EntitySpeed[i] = 0;
        EntityFrame[i] = 0;
        EntityFrameTime[i] = 0;
        EntityTimer[i] = 0;
        EntityTarget[i] = 0;
        EntityTargetTile[i] = 0;
        EntityVisibility[i] = 0;
        EntityTrailMode[i] = TRAIL_MODE_NONE;
        EntityTrailType[i] = TRAIL_TYPE_SOLID;
        EntityTrailTimer[i] = 0;
        EntityTrailDelay[i] = 0;
    }
}

// Polls current input state
void poll_input(void) {
    KeysPressed = SMS_getKeysPressed();
    KeysHeld = SMS_getKeysHeld();
}

// Increments general use timer to the given threshold, then resets it
// Return true, if the timer hits the threshold
unsigned char increment_timer(unsigned short threshold) {
    Timer++;
    if (Timer >= threshold) {
        Timer = 0;
        return 1;
    }
    return 0;
}
