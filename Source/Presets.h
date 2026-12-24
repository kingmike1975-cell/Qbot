#pragma once
#include "Master.h"

namespace qbot
{
enum Bank { EqSounds, EqMastering, CompBank, GlueBank, MasterBank, numBanks };

struct Preset
{
    const char *group, *name, *note; std::vector<Band> bands; int bank = EqSounds;
    bool useComp = false, useGlue = false, useLimiter = false;
    // The compressor threshold is stored next to the loudness of the track: +2 means
    // 2 dB above it. So a preset does the same job on a quiet mix and a loud one.
    CompSettings comp; GlueSettings glue; float push = 0, ceiling = -1, target = -14;
};

namespace make
{
    inline Band b (int type, float f, float g, float q) { Band x; x.used = true; x.type = type; x.freq = f; x.gain = g; x.q = q; return x; }
    inline Band bell  (float f, float g, float q = 1.0f)  { return b (Bell, f, g, q); }
    inline Band low   (float f, float g, float q = 0.71f) { return b (LowShelf, f, g, q); }
    inline Band high  (float f, float g, float q = 0.71f) { return b (HighShelf, f, g, q); }
    inline Band notch (float f, float q = 10.0f)          { return b (Notch, f, 0, q); }
    inline Band tilt  (float f, float g)                  { return b (Tilt, f, g, 1); }
    inline Band hpf   (float f, int slope = 2, float q = 0.71f) { auto x = b (LowCut, f, 0, q);  x.slope = slope; return x; }
    inline Band lpf   (float f, int slope = 2, float q = 0.71f) { auto x = b (HighCut, f, 0, q); x.slope = slope; return x; }
    inline Band span  (float lo, float hi, float g, int slope = 2)
    {
        auto x = b (Range, std::sqrt (lo * hi), g, 1); x.width = std::log2 (hi / lo); x.slope = slope; return x;
    }
    inline Band when (Band x, float trigger) { x.dynamic = true; x.trigger = trigger; return x; }   // only when needed
    inline Band on   (Band x, int channel)   { x.channel = channel; return x; }
}

namespace make
{
    // Threshold next to loudness, ratio, attack ms, release ms (0 = automatic), knee, detector low cut, mix, make-up
    inline CompSettings c (float thr, float ratio, float att, float rel, float knee = 6, float cut = 80, float mix = 100, float up = 1)
    {
        CompSettings s; s.threshold = thr; s.ratio = ratio; s.attack = att; s.autoRelease = rel <= 0; s.release = rel <= 0 ? 150 : rel;
        s.knee = knee; s.detectorCut = cut; s.mix = mix; s.makeup = up; return s;
    }
    inline GlueSettings g (float drive, float colour, float mono, float width, float air, float room = 0, float decay = 0.4f, float cut = 300, float tone = 6000)
    {
        return { drive, colour, mono, width, air, room, decay, cut, tone };
    }
    inline Preset comp (const char* gr, const char* n, const char* note, CompSettings s) { Preset p { gr, n, note, {}, CompBank }; p.useComp = true; p.comp = s; return p; }
    inline Preset glue (const char* gr, const char* n, const char* note, GlueSettings s) { Preset p { gr, n, note, {}, GlueBank }; p.useGlue = true; p.glue = s; return p; }
    inline Preset chain (const char* gr, const char* n, const char* note, std::vector<Band> eq, CompSettings s, GlueSettings gl, float push, float target, float ceiling = -1)
    {
        Preset p { gr, n, note, std::move (eq), MasterBank }; p.useComp = p.useGlue = p.useLimiter = true;
        p.comp = s; p.glue = gl; p.push = push; p.target = target; p.ceiling = ceiling; return p;
    }
}

inline const std::vector<Preset>& presets()
{
    using namespace make;
    static const std::vector<Preset> list {
    // Quick fixes
    { "Quick fixes", "Rumble zapper", "A low shelf and cut that clear out rumble, wind and footsteps.", { hpf (35), low (70, -9) } },
    { "Quick fixes", "Tame harsh mids", "Pulls down 2 to 5 kHz only when it bites.", { when (bell (3100, -6, 1.1f), -13), when (bell (4600, -3, 2), -17) } },
    { "Quick fixes", "Clear the mud", "Thins the crowded low mids around 280 Hz.", { bell (280, -4.5f, 1.1f), bell (3500, 1, 0.8f) } },
    { "Quick fixes", "Less boxy", "Removes the cardboard sound around 500 Hz.", { bell (500, -5, 1.4f) } },
    { "Quick fixes", "Less nasal", "Softens honk around 1 kHz.", { bell (1050, -4.5f, 2) } },
    { "Quick fixes", "Tame boom", "Holds back boomy low notes only when they jump out.", { when (bell (120, -6, 1.4f), -8), hpf (30) } },
    { "Quick fixes", "Kill 60 Hz hum", "Notches mains hum and overtones (Americas).", { notch (60, 12), notch (120, 16), notch (180, 20), notch (240, 24) } },
    { "Quick fixes", "Kill 50 Hz hum", "Notches mains hum and overtones (Europe, UK, Asia).", { notch (50, 12), notch (100, 16), notch (150, 20), notch (200, 24) } },
    { "Quick fixes", "Hiss reducer", "Rolls off tape and preamp hiss gently.", { high (9000, -5), lpf (15000, 1) } },
    { "Quick fixes", "Add air", "A light, wide lift at the very top.", { high (11000, 3.5f, 0.6f) } },

    // Voice
    { "Voice", "Vocal clean-up", "Good first stop: cuts rumble, thins mud, adds clarity.", { hpf (85), bell (270, -3, 1.2f), bell (3800, 1.5f, 0.9f), high (10000, 2) } },
    { "Voice", "De-esser", "Ducks sharp esses only when they happen.", { when (bell (6800, -8, 1.6f), -14) } },
    { "Voice", "Vocal presence", "Brings a voice forward in a busy mix.", { hpf (90), bell (2800, 2.5f, 0.9f), bell (5200, 1.5f, 1.2f), when (bell (7500, -4, 2), -14) } },
    { "Voice", "Warm vocal", "Fuller chest, softer top.", { hpf (60), bell (190, 2.5f, 0.9f), bell (3000, -1.5f, 1), high (9000, -1) } },
    { "Voice", "Podcast speech", "Clear, even spoken word.", { hpf (80, 3), bell (230, -2.5f, 1), bell (450, -2, 1.4f), bell (3200, 2.5f, 0.8f), when (bell (6500, -5, 2), -14) } },
    { "Voice", "Backing vocals", "Tucks harmonies behind the lead.", { hpf (160), span (1800, 4500, -3), high (10000, 2.5f) } },

    // Drums
    { "Drums", "Kick: punch and click", "Weight at 60 Hz, less box, more beater.", { hpf (28), bell (60, 3.5f, 1.2f), bell (380, -5, 1.2f), bell (3800, 3, 1.4f) } },
    { "Drums", "Snare: body and crack", "Fuller hit with a sharper attack.", { hpf (90), bell (200, 3, 1.3f), bell (480, -3, 1.6f), bell (4500, 3, 1) } },
    { "Drums", "Snare: ring killer", "Narrow cut on ring. Drag it onto the note you hear.", { hpf (80), bell (820, -9, 9) } },
    { "Drums", "Toms: clear and deep", "Scoops the cardboard, keeps the size.", { hpf (50), bell (100, 2.5f, 1.2f), bell (450, -5, 1), bell (5000, 2.5f, 1) } },
    { "Drums", "Smooth cymbals", "Keeps overheads bright without the sting.", { hpf (250, 1), when (bell (3600, -4, 1.2f), -12), when (bell (7800, -4, 1.6f), -12), high (12000, 1.5f) } },
    { "Drums", "Drum bus glue", "A small smile with a clean middle.", { hpf (26), low (80, 1.5f), bell (350, -2, 0.9f), high (9000, 1.5f) } },

    // Guitar and bass
    { "Guitar and bass", "Acoustic guitar: sparkle", "Removes body boom and adds string shine.", { hpf (80), bell (190, -3, 1.3f), bell (2500, -1, 1), high (8000, 2.5f) } },
    { "Guitar and bass", "Electric guitar: de-fizz", "Tames buzzy distortion.", { hpf (80), lpf (9500), bell (3400, -3, 1.8f), when (bell (5500, -4, 1.6f), -17) } },
    { "Guitar and bass", "Bass: hear it on phones", "Lifts the overtones small speakers can play.", { hpf (30), bell (250, -2, 1.2f), bell (800, 3.5f, 1), bell (2200, 2, 1.2f) } },
    { "Guitar and bass", "Bass: tight and even", "Holds back notes that bloom.", { hpf (32), when (bell (95, -5, 1.4f), -5), bell (60, 1.5f, 1), bell (220, -2, 1.2f) } },

    // Keys and synths
    { "Keys and synths", "Piano: open up", "Less wool in the middle, more hammer detail.", { hpf (35), bell (300, -2.5f, 1), bell (4000, 1.5f, 0.8f), high (10000, 1.5f) } },
    { "Keys and synths", "Pads: make room", "Hollows out the vocal area so a pad sits behind.", { hpf (130), span (700, 4000, -4, 1), high (9000, 1) } },
    { "Keys and synths", "Synth: soften saws", "Rounds off sharp digital edges.", { when (bell (3200, -4, 1.1f), -13), high (8000, -2.5f) } },

    // Effects
    { "Effects", "Telephone", "Narrow and nasal, like a phone call.", { hpf (380, 4), lpf (3200, 4), bell (1500, 6, 1.2f) } },

    // ------------------------------------------------------------ Mastering
    // Clean-up
    { "Clean-up", "Subsonic sweep", "Clears what no speaker plays, to win back headroom.", { hpf (22, 2) }, EqMastering },
    { "Clean-up", "Mud lift", "Half a dB here and there to clear the low mids.", { bell (240, -1.2f, 0.9f), bell (400, -0.7f, 1.2f) }, EqMastering },
    { "Clean-up", "Harshness guard", "Steps in only when the upper mids bite.", { when (bell (3200, -2.5f, 0.9f), -12) }, EqMastering },
    { "Clean-up", "Master de-ess", "Catches splashy esses and hats across the mix.", { when (span (6000, 9500, -2.5f), -15) }, EqMastering },
    { "Clean-up", "Boom control", "Evens out bass notes that leap out.", { when (bell (95, -2.5f, 1.1f), -5) }, EqMastering },

    // Tone
    { "Tone", "Gentle polish", "Tiny, wide moves for a finished sound.", { hpf (22), low (90, 0.8f), bell (320, -0.8f, 0.8f), high (10000, 1.2f, 0.6f) }, EqMastering },
    { "Tone", "Warmer tilt", "Leans the whole sound darker.", { tilt (900, -1) }, EqMastering },
    { "Tone", "Brighter tilt", "Leans the whole sound brighter.", { tilt (900, 1) }, EqMastering },
    { "Tone", "Smile", "A little more bottom and top.", { low (100, 1.2f), bell (700, -0.8f, 0.5f), high (9000, 1.4f) }, EqMastering },
    { "Tone", "Forward mids", "Brings voices and guitars closer.", { bell (1500, 1.1f, 0.6f), low (90, -0.5f) }, EqMastering },
    { "Tone", "Laid-back mids", "Moves the mix a step away from the listener.", { span (1000, 4000, -1.2f, 1), high (11000, 0.6f) }, EqMastering },
    { "Tone", "Silk top", "Very high air with a softened edge underneath.", { high (14000, 2.2f, 0.6f), bell (4500, -0.7f, 0.9f) }, EqMastering },
    { "Tone", "Analog warmth", "Rounded top, fuller low mids.", { bell (160, 0.9f, 0.6f), high (8500, -1), lpf (19000, 1) }, EqMastering },

    // Low end
    { "Low end", "Low-end weight", "Adds size at 60 Hz and clears room above it.", { hpf (24), bell (60, 1.3f, 0.9f), bell (180, -0.8f, 1) }, EqMastering },
    { "Low end", "Tighter lows", "Shorter, firmer bottom.", { hpf (30, 3), bell (110, -1, 1), bell (55, 0.6f, 1.2f) }, EqMastering },
    { "Low end", "Vinyl-safe lows", "Mono bass and no extreme top, for a cutting engineer.", { hpf (28), on (hpf (150), Side), lpf (17000, 1) }, EqMastering },
    { "Low end", "Small-speaker bass", "Helps bass read on phones and laptops.", { bell (130, 1, 0.9f), bell (750, 0.9f, 0.8f), low (45, -1) }, EqMastering },

    // Width (mid and side)
    { "Mid and side", "Mono the lows", "Clears bass from the sides so the low end stays centred.", { on (hpf (120), Side) }, EqMastering },
    { "Mid and side", "Wider top", "Brightens only the sides.", { on (high (7000, 1.8f), Side), on (hpf (100), Side) }, EqMastering },
    { "Mid and side", "Vocal lift", "Raises the centre where the singer sits.", { on (bell (2600, 1.3f, 0.7f), Mid), on (bell (2600, -0.6f, 0.7f), Side) }, EqMastering },
    { "Mid and side", "Clear the centre", "Thins low mids in the middle, leaves the sides alone.", { on (bell (300, -1.4f, 0.8f), Mid) }, EqMastering },
    { "Mid and side", "Calmer sides", "Softens wide cymbals and synths only.", { on (when (bell (6500, -3, 0.9f), -12), Side) }, EqMastering },

    // Style
    { "Style", "Pop", "Bright, clean and close.", { hpf (25), bell (65, 0.8f, 1), bell (280, -1, 0.9f), bell (3500, 0.6f, 0.8f), high (11000, 1.6f, 0.6f) }, EqMastering },
    { "Style", "Hip-hop and trap", "Big sub, clear voice.", { hpf (22), bell (48, 1.4f, 0.9f), bell (250, -1.2f, 1), bell (3000, 0.7f, 0.8f), high (10000, 1) }, EqMastering },
    { "Style", "Electronic", "Solid mono lows and an open top.", { hpf (25, 3), on (hpf (110), Side), bell (55, 0.9f, 1), bell (350, -1, 0.9f), high (12000, 1.4f) }, EqMastering },
    { "Style", "Rock", "Guitars forward, fizz held back.", { hpf (30), bell (90, 0.8f, 1), bell (380, -0.9f, 1), bell (1800, 0.7f, 0.8f), when (bell (4200, -2, 1.1f), -14) }, EqMastering },
    { "Style", "Metal", "Tight bottom, controlled bite.", { hpf (35, 3), bell (75, 1, 1.1f), bell (320, -1.6f, 0.9f), when (bell (3800, -2.5f, 1.2f), -13), high (10000, 1) }, EqMastering },
    { "Style", "Acoustic and folk", "Natural, with a touch of air.", { hpf (28), bell (200, -0.7f, 0.9f), high (12000, 1.2f, 0.6f) }, EqMastering },
    { "Style", "Jazz and classical", "Barely there: subsonics out, a breath of air.", { hpf (20, 1), high (14000, 0.8f, 0.6f) }, EqMastering },
    { "Style", "Lo-fi", "Soft edges and a cosy middle.", { hpf (45, 1), bell (450, 1.2f, 0.6f), high (6000, -3), lpf (12000, 1) }, EqMastering },

    // ------------------------------------------------------------ Compressor
    comp ("Master glue", "Gentle glue", "The classic: a decibel or two that ties it together.", c (3, 2, 30, 0, 6, 80, 100, 1)),
    comp ("Master glue", "Slow and smooth", "Rides the level so gently you barely notice.", c (0, 1.5f, 60, 600, 12, 60, 100, 1)),
    comp ("Master glue", "Punch keeper", "Slow start lets drums through before it grabs.", c (2, 2.5f, 60, 120, 4, 100, 100, 1.5f)),
    comp ("Master glue", "Bass-proof glue", "Ignores the low end so the kick cannot pump the mix.", c (1, 2, 25, 0, 6, 180, 100, 1)),
    comp ("Master glue", "Barely there", "Half a decibel of polish.", c (5, 1.5f, 40, 0, 10, 80, 100, 0.5f)),
    comp ("Master glue", "Firm grip", "Noticeably tighter, for loose mixes.", c (-1, 3, 20, 0, 6, 100, 100, 2.5f)),
    comp ("Parallel", "Parallel lift", "Crushed copy blended underneath. Raises quiet detail.", c (-10, 6, 3, 0, 6, 100, 30, 9)),
    comp ("Parallel", "Parallel punch", "Adds body to drums without flattening them.", c (-6, 4, 30, 90, 4, 80, 35, 6)),
    comp ("Parallel", "Quiet detail", "Brings up tails and breaths, leaves peaks alone.", c (-14, 3, 10, 0, 12, 80, 25, 9)),
    comp ("Style", "Pop glue", "Even and forward.", c (1, 2, 20, 0, 6, 110, 100, 1.5f)),
    comp ("Style", "Hip-hop glue", "Holds the top, leaves the sub free.", c (2, 2, 40, 0, 6, 200, 100, 1)),
    comp ("Style", "Electronic pump", "Breathes with the kick, on purpose.", c (0, 4, 10, 140, 4, 20, 100, 4)),
    comp ("Style", "Rock glue", "Dense, with room for the snare.", c (0, 2.5f, 35, 110, 5, 100, 100, 2)),
    comp ("Style", "Acoustic glue", "Smooths strums and keeps it natural.", c (3, 1.6f, 45, 0, 12, 70, 100, 0.8f)),
    comp ("Style", "Classical and jazz", "Only the loudest moments, very softly.", c (7, 1.4f, 80, 900, 16, 50, 100, 0)),
    comp ("Tracks", "Vocal leveller", "Keeps a singer steady in the mix.", c (-3, 3, 8, 0, 8, 100, 100, 3)),
    comp ("Tracks", "Drum bus snap", "Sharp attack, quick recovery.", c (-1, 4, 25, 80, 3, 90, 100, 2.5f)),
    comp ("Tracks", "Bass anchor", "Evens out every note.", c (-1, 4, 15, 160, 6, 20, 100, 4.5f)),
    comp ("Tracks", "Voice-over", "Close, steady speech.", c (-4, 3, 5, 0, 8, 90, 100, 3.5f)),
    comp ("Tracks", "Peak catcher", "Fast hands for stray spikes.", c (6, 8, 1, 60, 2, 40, 100, 0)),

    // ------------------------------------------------------------ Glue
    glue ("Warmth", "Tape warmth", "Soft, even saturation on everything.", g (18, 40, 0, 100, 0)),
    glue ("Warmth", "Tube glow", "Richer, fuller harmonics.", g (24, 80, 0, 100, 0)),
    glue ("Warmth", "Edge", "Harder harmonics that help a mix cut.", g (32, 5, 0, 100, 0)),
    glue ("Warmth", "Just a touch", "Felt more than heard.", g (8, 40, 0, 100, 0)),
    glue ("Stereo", "Centred bass", "Everything under 120 Hz goes to the middle.", g (0, 30, 120, 100, 0)),
    glue ("Stereo", "Wide top, solid bottom", "Mono lows with airy sides.", g (0, 30, 130, 105, 2.5f)),
    glue ("Stereo", "Wider", "Opens the whole picture. Check it in mono.", g (0, 30, 120, 125, 1)),
    glue ("Stereo", "Narrower", "Pulls in a mix that is too wide.", g (0, 30, 100, 75, 0)),
    glue ("Stereo", "Club-safe", "Tight, mono-friendly low end for big systems.", g (6, 20, 180, 95, 1)),
    glue ("Room", "Glue room", "A very short room, only just there.", g (0, 30, 0, 100, 0, 6, 0.35f, 350, 6000)),
    glue ("Room", "Dry mix rescue", "Puts separate tracks in one place.", g (6, 40, 0, 100, 0, 11, 0.5f, 300, 5500)),
    glue ("Room", "Bright studio", "Short, clear reflections.", g (0, 30, 0, 100, 0, 8, 0.4f, 450, 11000)),
    glue ("Room", "Dark chamber", "Soft and low, behind the music.", g (0, 30, 0, 100, 0, 10, 0.8f, 250, 2800)),
    glue ("All together", "Glue everything", "A touch of warmth, width and room.", g (14, 40, 110, 106, 1, 5, 0.4f, 350, 6000)),
    glue ("All together", "Vintage record", "Warm, narrow lows, small room.", g (28, 65, 150, 92, 0, 7, 0.45f, 350, 4000)),
    glue ("All together", "Big and shiny", "Wide top with clean warmth.", g (12, 25, 120, 115, 2.5f, 4, 0.5f, 400, 9000)),

    // ------------------------------------------------------------ Whole mastering chains
    chain ("All-purpose", "Release ready", "Balanced, gentle, lands around -14 LUFS.", { hpf (22), low (90, 0.6f), bell (300, -0.8f, 0.8f), high (10000, 1, 0.6f) }, c (3, 2, 30, 0, 6, 80, 100, 1), g (10, 40, 100, 100, 0.5f), 3, -14),
    chain ("All-purpose", "Clean and loud", "Pushes level while staying clear.", { hpf (25), bell (280, -1.2f, 0.9f), high (9000, 1) }, c (1, 2, 25, 0, 6, 120, 100, 1.5f), g (12, 20, 120, 100, 0.5f), 6, -10),
    chain ("All-purpose", "Warm and round", "Soft highs, full low mids.", { hpf (22), bell (160, 0.8f, 0.6f), high (8500, -0.8f) }, c (2, 2, 40, 0, 10, 80, 100, 1), g (22, 60, 90, 98, 0, 3, 0.4f, 350, 4500), 3, -14),
    chain ("All-purpose", "Bright and open", "Air on top, width in the highs.", { hpf (24), bell (300, -1, 0.8f), high (11000, 1.8f, 0.6f) }, c (3, 1.8f, 35, 0, 8, 90, 100, 1), g (8, 25, 110, 104, 1.8f), 4, -13),
    chain ("All-purpose", "Light touch", "For a mix that is already good.", { hpf (20, 1) }, c (6, 1.5f, 50, 0, 12, 70, 100, 0.4f), g (5, 40, 0, 100, 0), 2, -14),
    chain ("Rescue", "Harsh mix rescue", "Calms biting mids, softens the top.", { hpf (25), when (bell (3200, -3, 0.9f), -12), high (9000, -0.8f) }, c (2, 2, 20, 0, 8, 100, 100, 1), g (14, 60, 100, 98, 0, 3, 0.4f, 350, 4500), 3, -14),
    chain ("Rescue", "Muddy mix rescue", "Clears the low mids and firms the bottom.", { hpf (30), bell (260, -2, 0.9f), bell (420, -1, 1.2f), high (8000, 1.3f) }, c (1, 2, 30, 0, 6, 150, 100, 1.5f), g (8, 20, 130, 103, 1), 4, -13),
    chain ("Rescue", "Thin mix rescue", "Adds body and warmth.", { bell (120, 1.6f, 0.7f), bell (220, 0.8f, 0.8f), bell (3500, -0.8f, 0.8f) }, c (0, 2, 35, 0, 8, 60, 100, 1.5f), g (26, 65, 90, 98, 0, 3, 0.45f, 300, 4500), 4, -13),
    chain ("Rescue", "Boomy mix rescue", "Holds the low end steady.", { hpf (30, 3), when (bell (95, -3.5f, 1), -6), bell (200, -0.8f, 1) }, c (1, 2, 30, 0, 6, 60, 100, 1.5f), g (10, 30, 140, 102, 0.8f), 4, -13),
    chain ("Rescue", "Dry mix rescue", "Puts separate parts in one room.", { hpf (24), high (10000, 0.8f) }, c (0, 2, 30, 0, 8, 90, 100, 1.5f), g (14, 45, 110, 104, 1, 10, 0.5f, 300, 5500), 3, -14),
    chain ("Rescue", "Lopsided low end", "Mono bass and a steadier centre.", { hpf (28), on (hpf (130), Side), when (bell (90, -2, 1), -6) }, c (2, 2, 30, 0, 6, 120, 100, 1), g (8, 30, 150, 98, 0.8f), 4, -13),
    chain ("Style", "Pop master", "Bright, close and competitive.", { hpf (25), bell (65, 0.7f, 1), bell (280, -1, 0.9f), bell (3500, 0.6f, 0.8f), high (11000, 1.5f, 0.6f) }, c (1, 2, 20, 0, 6, 110, 100, 1.5f), g (12, 30, 120, 104, 1.2f), 6, -10),
    chain ("Style", "Hip-hop master", "Free-moving sub, clear voice on top.", { hpf (22), bell (48, 1.2f, 0.9f), bell (250, -1.2f, 1), bell (3000, 0.6f, 0.8f), high (10000, 0.8f) }, c (2, 2, 40, 0, 6, 200, 100, 1), g (18, 45, 120, 100, 0.8f), 6, -9),
    chain ("Style", "Electronic master", "Solid mono lows and a wide top.", { hpf (26, 3), bell (55, 0.8f, 1), bell (350, -1, 0.9f), high (12000, 1.3f) }, c (0, 2, 15, 100, 4, 150, 100, 2), g (14, 15, 150, 110, 2), 7, -8),
    chain ("Style", "Rock master", "Dense guitars with the snare intact.", { hpf (30), bell (90, 0.7f, 1), bell (380, -0.9f, 1), when (bell (4200, -2, 1.1f), -14) }, c (0, 2.5f, 35, 110, 5, 100, 100, 2), g (22, 35, 100, 102, 0.6f), 6, -10),
    chain ("Style", "Metal master", "Tight, loud and controlled.", { hpf (35, 3), bell (75, 0.9f, 1.1f), bell (320, -1.6f, 0.9f), when (bell (3800, -2.5f, 1.2f), -13), high (10000, 0.8f) }, c (0, 3, 25, 80, 4, 130, 100, 2), g (20, 10, 130, 104, 0.8f), 7, -8),
    chain ("Style", "R&B and soul master", "Smooth top, deep bottom.", { hpf (22), bell (60, 1, 0.8f), bell (3000, -0.5f, 0.8f), high (12000, 1.2f, 0.6f) }, c (2, 2, 35, 0, 10, 130, 100, 1), g (20, 65, 100, 103, 1, 3, 0.5f, 350, 5000), 4, -12),
    chain ("Style", "Acoustic master", "Natural and open, not squeezed.", { hpf (28), bell (200, -0.6f, 0.9f), high (12000, 1, 0.6f) }, c (4, 1.6f, 45, 0, 12, 70, 100, 0.6f), g (8, 55, 0, 102, 0.6f, 5, 0.5f, 300, 7000), 2, -16),
    chain ("Style", "Jazz and classical master", "Keeps the full range from quiet to loud.", { hpf (20, 1), high (14000, 0.6f, 0.6f) }, c (8, 1.3f, 80, 900, 16, 50, 100, 0), g (3, 50, 0, 100, 0), 1, -18),
    chain ("Style", "Lo-fi master", "Soft edges, small room, narrow lows.", { hpf (45, 1), bell (450, 1, 0.6f), high (6000, -2.5f), lpf (12000, 1) }, c (-3, 3, 15, 180, 6, 40, 100, 3), g (38, 70, 160, 88, 0, 8, 0.45f, 350, 3500), 3, -14),
    chain ("Delivery", "Streaming -14", "Level most music services play at.", { hpf (22) }, c (4, 1.8f, 35, 0, 8, 90, 100, 0.8f), g (6, 35, 100, 100, 0), 3, -14),
    chain ("Delivery", "Apple-style -16", "A little quieter, with more punch left in.", { hpf (22) }, c (5, 1.6f, 40, 0, 8, 90, 100, 0.6f), g (6, 35, 100, 100, 0), 2, -16),
    chain ("Delivery", "Club loud", "For DJ sets and big systems.", { hpf (28, 3), bell (55, 0.8f, 1), high (11000, 0.8f) }, c (-1, 2.5f, 15, 90, 4, 150, 100, 2.5f), g (18, 15, 160, 102, 1), 9, -7, -0.5f),
    chain ("Delivery", "Podcast -16", "Speech at the usual podcast loudness.", { hpf (80, 3), bell (230, -2, 1), bell (3200, 2, 0.8f), when (bell (6500, -5, 2), -14) }, c (-4, 3, 6, 0, 8, 90, 100, 3), g (5, 40, 200, 100, 0), 4, -16),
    };
    return list;
}
}
