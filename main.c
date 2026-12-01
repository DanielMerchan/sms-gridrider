/* devsmskit libraries */
#include "lib/SMSlib.h"
#include "lib/PSGlib.h"

/* Bank includes (placeholders) */

/* Standard */
#include <string.h>

/* Project headers */
#include "defines.h"
#include "globals.h"
#include "audio.h"
#include "game.h"
#include "common.h"
#include "entity.h"

// Entry point for the game
void main(void) {
    for (;;) {
        poll_input(); // Read the controllers
        SMS_waitForVBlank(); // Sync to VBlank
        // play_audio(); // Play audio
        // FrameCounter++; // Increase the frame counter
        handle_game_state(); // Handle game state
    }
}

/* -------------------------------------------------
   ROM header
------------------------------------------------- */
SMS_EMBED_SEGA_ROM_HEADER(777, 0);
SMS_EMBED_SDSC_HEADER(1, 0, 2026, 02, 21, "Daniel Merchan", "Gridrider", "Action");
