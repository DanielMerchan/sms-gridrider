// GRIDRIDER - PSG sound effects and the music player.
// Part of main.c: included there, not compiled on its own (see main.c).

// ------------------------------------------------------- sound + music ---
// SN76489: three tone channels and one noise channel, written directly.
// Music uses tone 0 (lead), tone 1 (bass), tone 2 (third voice) and noise
// (drums). Sound effects borrow tone 2 and the noise channel for a moment.
static void psg_freq(unsigned char ch, unsigned int period) {
    PSGPort = 0x80 | (ch << 5) | (period & 0x0F);
    PSGPort = (period >> 4) & 0x3F;
}

static void psg_vol(unsigned char ch, unsigned char att) {      // 0 loud .. 15 off
    PSGPort = 0x90 | (ch << 5) | att;
}

static void sfx_init(void) {
    psg_vol(0, 15); psg_vol(1, 15); psg_vol(2, 15); psg_vol(3, 15);
    MusSong = 0xFF;
}

static void sfx_blip(unsigned char period) {        // short tone
    psg_freq(2, period);
    psg_vol(2, 2);
    SfxTone = 6;
}

static void sfx_crash(void) {                       // white noise burst
    PSGPort = 0xE5;
    psg_vol(3, 0);
    SfxNoise = 45;
}

static void sfx_frame(void) {
    if (SfxTone && --SfxTone == 0) {
        psg_vol(2, 15);
        if (Mus && MusNote[2]) psg_freq(2, MusicPeriods[MusNote[2]]);   // hand back
    }
    if (SfxNoise) {
        --SfxNoise;
        psg_vol(3, 15 - (SfxNoise / 3));            // fade out
    }
}

static void music_stop(void) {
    Mus = 0;
    MusSong = 0xFF;
    psg_vol(0, 15);
    psg_vol(1, 15);
    if (!SfxTone) psg_vol(2, 15);
    if (!SfxNoise) psg_vol(3, 15);
}

static void music_play(unsigned char song) {
    unsigned char c;
    if (song == MusSong) return;                    // already playing: keep going
    music_stop();
    Mus = &Songs[song];
    MusSong = song;
    MusTick = 0;
    DrumAtt = 15;
    for (c = 0; c < 4; c++) {
        MusPtr[c] = Mus->track[c];
        MusLen[c] = 0;
        if (c < 3) MusNote[c] = 0;
    }
}

// Call once per frame.
static void music_frame(void) {
    static const unsigned char baseAtt[3] = { 4, 3, 6 };
    static const unsigned char decay[3] = { 2, 3, 3 };          // higher = slower
    static unsigned char c, code, att, alive;
    if (!Mus) return;
    alive = 0;

    if (MusTick == 0) {
        for (c = 0; c < 4; c++) {
            if (!MusPtr[c]) continue;
            if (MusLen[c] == 0) {                               // next note
                code = *MusPtr[c];
                if (code == 0xFF) {
                    if (!Mus->loop) { MusPtr[c] = 0; if (c < 3) MusNote[c] = 0; continue; }
                    MusPtr[c] = Mus->track[c];
                    code = *MusPtr[c];
                }
                MusLen[c] = MusPtr[c][1];
                MusPtr[c] += 2;
                if (c < 3) {
                    MusNote[c] = code;
                    MusAge[c] = 0;
                    if (code && !(c == 2 && SfxTone)) psg_freq(c, MusicPeriods[code]);
                } else if (code && !SfxNoise) {
                    PSGPort = code == 1 ? 0xE4 : 0xE5;          // hat / snare
                    DrumAtt = code == 1 ? 8 : 4;
                }
            }
            MusLen[c]--;
            alive = 1;
        }
        if (!alive) { music_stop(); return; }
    }
    if (++MusTick == Mus->tempo) MusTick = 0;

    for (c = 0; c < 3; c++) {                                   // plucked envelopes
        if (c == 2 && SfxTone) continue;
        att = 15;
        if (MusNote[c]) {
            att = baseAtt[c] + (MusAge[c] >> decay[c]);
            if (att > 15) att = 15;
            if (MusAge[c] < 250) MusAge[c]++;
        }
        psg_vol(c, att);
    }
    if (!SfxNoise) {
        psg_vol(3, DrumAtt);
        if (DrumAtt < 13) DrumAtt += 3; else DrumAtt = 15;
    }
}
