// Handle game dispatcher
void handle_game_state(void) {
    switch (GameState) {
        case GAME_STATE_NONE:
            SMS_displayOff();
            clear_VRAM();
            // TODO: Load black bg ROM pallet
            // SMS_mapROMBank(TBA when banks generated from assets);
            // SMS_loadBGPalette(TBA when banks generated);
            // SMS_displayOn();
            GameState = GAME_STATE_INTRO;
            break;
        case GAME_STATE_INTRO: 
            if (PrevGameState != GameState) {
                set_intro();
            } else {
                unsigned char hasAnim = (unsigned char)EntityFrameTime[0]
                    | (unsigned char)EntityFrameTime[1]
                    | (unsigned char)EntityFrameTime[2]
                    | (unsigned char)EntityFrameTime[3]
                    | (unsigned char)EntityFrameTime[4]
                    | (unsigned char)EntityFrameTime[5];
                if (hasAnim) {
                    update_intro();
                }
            }
            break;
        case GAME_STATE_MENU

    }
}
