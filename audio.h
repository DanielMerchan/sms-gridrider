// PSG music and SFX handling
void play_track(unsigned char track, unsigned char repeat) {
    const unsigned char *psg;
    PrevTrack = Track;
    Track = track;
    switch (track) {
        // TODO: select the associated audio from the bank (banks not ready yet)
        case AUDIO_BGM: break;
    }
    // Stop any existing audio
    PSGStop();
    // Play the desired audio
    if (repeat == 1) {
        PSGPlay(psg);
    } else {
        PSGPlayNoRepeat(psg);
    }
}

// Plays the given sound effect
void play_sfx(unsigned char sfx, unsigned char channel) {
    const unsigned char *psg = 0;
    switch(sfx) {
        case SFX_CRASH:
            SfxBank = SFX_BANK_CRASH;
            break;
        case SFX_CONFIRM:
            SfxBank = SFX_BANK_CONFIRM;
            break;
        default:
            SfxBank = 0;
            break;
    }
    Sfx = sfx;
    PSGSFXPlay(psg, channel);
}

// Main method to play audio.
void play_audio(void) {
    // Play any SF
    SMS_mapROMBank(SfxBank);
    SMS_mapROMBank(AudioBank);
    PSGFrame();
    // TODO: Add any logic if any track needs to be restarted 
    play_track(Track, 1);
}
