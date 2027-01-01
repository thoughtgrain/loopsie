#include "SeedSynth.h"

#include <cmath>

namespace looper
{
const char* const kSeedSynthNames[kSeedSynthCount] = { "Modular", "Bass", "Analog", "Bell" };
const char* const kSeedKitNames[kSeedKitCount] = { "Modular", "808", "909", "606", "CR-78" };
// The four drums of each kit, in the order of SeedSynth::Drum.
const char* const kSeedDrumNames[kSeedKitCount][4] = {
    { "Kick", "Hat", "Blip", "Zap" },    { "Kick", "Hat", "Tom", "Snare" },
    { "Kick", "Hat", "Tom", "Snare" },   { "Kick", "Hat", "Tom", "Snare" },
    { "Kick", "Hat", "Bongo", "Snare" },
};
const char* const kSeedScaleNames[kSeedScaleCount] = {
    "Min pent", "Maj pent", "Minor", "Major", "Dorian", "Phrygian", "Whole", "Chromatic"
};

namespace
{
constexpr float kRate = 44100.0f;

struct Scale
{
    uint8_t count;
    uint8_t notes[12];
};
const Scale kScales[kSeedScaleCount] = {
    { 5, { 0, 3, 5, 7, 10 } },       { 5, { 0, 2, 4, 7, 9 } },
    { 7, { 0, 2, 3, 5, 7, 8, 10 } }, { 7, { 0, 2, 4, 5, 7, 9, 11 } },
    { 7, { 0, 2, 3, 5, 7, 9, 10 } }, { 7, { 0, 1, 3, 5, 7, 8, 10 } },
    { 6, { 0, 2, 4, 6, 8, 10 } },    { 12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
};

// One number from several, well stirred: every choice an idea makes comes from here, each
// with its own `what`, so changing one dial doesn't reshuffle the choices the others made.
uint32_t stir(uint32_t idea, uint32_t lane, uint32_t step, uint32_t what)
{
    uint32_t h = idea * 0x9E3779B1u + lane * 0x85EBCA77u + step * 0xC2B2AE3Du + what * 0x27D4EB2Fu;
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return h;
}

// 0..1
float chance(uint32_t idea, uint32_t lane, uint32_t step, uint32_t what)
{
    return (float)(stir(idea, lane, step, what) >> 8) * (1.0f / 16777216.0f);
}

// A sine from a phase in turns, any value. Two parabolas and a correction: within a
// thousandth of the real thing, and no library call a sample.
float sine(float turns)
{
    turns -= (float)(int)turns;
    if (turns < 0.0f)
        turns += 1.0f;
    const float x = 2.0f * turns - 1.0f; // -1..1, the sine of which is -sin(pi x)
    const float ax = x < 0.0f ? -x : x;
    const float y = 4.0f * x * (ax - 1.0f);
    const float ay = y < 0.0f ? -y : y;
    return 0.225f * (y * ay - y) + y;
}

// What a level falls to each frame, to be a thousandth of itself after `seconds`.
float decayOver(float seconds)
{
    return expf(-6.9f / (seconds * kRate));
}

// How much each kind of step is worth to each voice: the first is the anchor and likes the
// beat, the second fills in between, the last two are the ones that wander.
const float kWeight[SeedSynth::kLanes][3] = {
    // on the beat, on the eighth, on the sixteenth between
    { 1.00f, 0.35f, 0.12f },
    { 0.45f, 0.95f, 0.50f },
    { 0.55f, 0.50f, 0.40f },
    { 0.30f, 0.40f, 0.45f },
};
// Which drum a voice reaches for, four to pick from.
const uint8_t kDrums[SeedSynth::kLanes][4] = {
    { SeedSynth::kKick, SeedSynth::kKick, SeedSynth::kKick, SeedSynth::kBlip },
    { SeedSynth::kHat, SeedSynth::kHat, SeedSynth::kHat, SeedSynth::kZap },
    { SeedSynth::kBlip, SeedSynth::kBlip, SeedSynth::kZap, SeedSynth::kHat },
    { SeedSynth::kZap, SeedSynth::kBlip, SeedSynth::kHat, SeedSynth::kHat },
};
// Where a voice's notes sit: its lowest octave above the root's own, and how many it roams.
const uint8_t kOctave[SeedSynth::kLanes] = { 0, 1, 1, 2 };
const uint8_t kRoam[SeedSynth::kLanes] = { 1, 1, 2, 2 };
// How far a voice leans by itself: the anchor towards drums, the top towards notes.
const float kLeaning[SeedSynth::kLanes] = { -0.30f, -0.10f, 0.10f, 0.30f };
} // namespace

SeedSynth::Hit SeedSynth::hit(const SeedSettings& s, int lane, int step)
{
    Hit h;
    const int perBar = stepsPerBar(s);
    const int steps = s.bars * perBar;
    if (lane < 0 || lane >= kLanes || step < 0 || step >= steps || (s.mute & 1 << lane) != 0)
        return h;
    // A voice's take is a different number for that voice alone. (An idea is at most 9999,
    // so no take of one idea is the number of another.)
    const uint32_t idea = (uint32_t)s.idea + (uint32_t)s.take[lane] * 10007u;
    const int inBar = step % perBar;
    // What kind of step this is: on the beat, halfway (or the last of a triplet, which
    // leads into the next beat the same way), or between.
    const int kind = s.grid != 0 ? (inBar % 3 == 0 ? 0 : (inBar % 3 == 2 ? 1 : 2))
                                 : (inBar % 4 == 0 ? 0 : (inBar % 2 == 0 ? 1 : 2));
    // Later bars are the first one again, mostly: a loop of unrelated bars is noise, and one
    // that only repeats is a bar. About one step in five goes its own way, and the last
    // quarter-bar of the loop more often, which is where a fill goes.
    int from = inBar;
    if (step >= perBar)
    {
        const bool turnaround = step >= steps - perBar / 4;
        if (chance(idea, lane, step, 1) < (turnaround ? 0.55f : 0.20f))
            from = step;
    }
    const float density = (float)s.density * 0.01f;
    const float weight = kWeight[lane][kind];
    // (Density runs from about five hits a bar, all four voices together, to about 24.)
    const float likely = weight * (0.09f + 0.8f * density);
    h.on = chance(idea, lane, from, 2) < likely;
    // The first step of the loop always has its anchor: something to hear where it turns.
    if (lane == 0 && step == 0)
        h.on = true;
    if (!h.on)
        return h;

    // Drum or note. The dial is the odds; each voice has its own leaning, and the odds drift
    // over the length of the loop, so it shifts from one to the other as it goes round. Both
    // fade out towards the ends of the dial: all the way down is drums and nothing else.
    const float lean = (float)s.lean * 0.01f;
    const float room = 2.0f * (lean < 0.5f ? lean : 1.0f - lean);
    const float where = (float)step / (float)steps + chance(s.idea, 9, 0, 3);
    const float drift = 0.35f * sine(where);
    const float odds = lean + room * (kLeaning[lane] + drift);
    h.tone = s.lean >= 100 || (s.lean > 0 && chance(idea, lane, from, 4) < odds);

    const uint32_t pick = stir(idea, lane, from, 5);
    if (h.tone)
    {
        const Scale& scale = kScales[s.scale % kSeedScaleCount];
        // Two notes in five are the root or the fifth above it (or the nearest the scale has
        // to one): the rest of the scale means more with somewhere to come home to.
        int degree = (int)(pick % scale.count), octave = (int)((pick >> 8) % kRoam[lane]);
        if ((pick >> 16) % 5 < 2)
        {
            degree = 0;
            if ((pick >> 20) % 2 == 1)
            {
                for (int d = 0; d < scale.count; d++)
                    if (scale.notes[d] <= 7)
                        degree = d;
            }
        }
        h.note = (int8_t)(scale.notes[degree] + 12 * (kOctave[lane] + octave));
    }
    else
    {
        h.drum = kDrums[lane][pick % 4];
    }
    const int accent = kind == 0 ? 60 : 0;
    const int level = 120 + accent + (int)((pick >> 24) % 76);
    h.level = (uint8_t)(level > 255 ? 255 : level);
    // Now and then a hit comes as a burst within its step, more often when it's busy.
    const float burst = chance(idea, lane, from, 6);
    if (burst < 0.04f + 0.10f * density)
        h.repeats = (uint8_t)(2 + (stir(idea, lane, from, 7) % 3));
    return h;
}

SeedSynth::Hit SeedSynth::hit(int lane, int step) const
{
    return hit(settings_, lane, step);
}

void SeedSynth::begin(const SeedSettings& settings, uint32_t barFrames)
{
    settings_ = settings;
    settings_.kit = (uint8_t)(settings_.kit % kSeedKitCount);
    settings_.synth = (uint8_t)(settings_.synth % kSeedSynthCount);
    settings_.swing = settings_.swing < 50 ? 50 : (settings_.swing > 75 ? 75 : settings_.swing);
    solo_ = false;
    if (settings_.bars != 1 && settings_.bars != 2 && settings_.bars != 4)
        settings_.bars = 2;
    if (settings_.idea == 0)
        settings_.idea = 1;
    bar_ = barFrames < 1024 ? 1024 : barFrames;
    total_ = bar_ * settings_.bars;
    at_ = 0;
    tick_ = 0;
    nextTick_ = 0;
    for (Voice& v : voices_)
        v = Voice();
}

// One drum of one kit, as numbers. A drum here is up to three things at once: a sine (with
// a second one beside it, or bending it), a source of hiss or of metal through a filter, and
// a fall in pitch at the start. The machines these are named after each made their drums
// out of the same few parts, which is why one voice can stand in for all of them.
struct SeedSynth::Recipe
{
    float hz = 100.0f;       // the sine
    float sweep = 0.0f;      // how far above that it starts, as a multiple
    float sweepTime = 0.02f; // and how long it takes to fall
    float time = 0.1f;       // the sine's decay, seconds to a thousandth
    float level = 1.0f;
    float second = 0.0f; // a second sine beside the first, at this level...
    float ratio = 1.0f;  // ...and this many times its pitch
    float bend = 0.0f;   // or the second bending the first (FM), by this much
    float bendTime = 0.03f;
    float hiss = 0.0f; // noise or metal through the filter, at this level
    float hissTime = 0.05f;
    float tune = 0.5f; // the filter: where, how ringing, and its top or its middle
    float damp = 0.7f;
    bool bright = false;
    const float* metal = nullptr; // six square waves in place of noise, at these pitches
    bool saw = false;             // two saws a little apart through the filter, not the sine...
    float cut = 0.0f;             // ...which starts this far open above tune and closes
    float cutTime = 0.1f;
};

namespace
{
// The 808's cymbal and hats are six square-wave oscillators that are never in tune with
// each other, filtered. These are the pitches given for it (four fixed, two trimmed at the
// factory to 540 and 800 Hz). The 606's bank is the same idea at other pitches; those are
// from memory and I haven't a source for them.
const float kMetal808[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };
const float kMetal606[6] = { 245.0f, 306.0f, 365.0f, 415.0f, 437.0f, 619.0f };
} // namespace

void SeedSynth::recipe(Recipe& r, int kit, int drum, float some, float other)
{
    const bool open = other >= 0.8f; // one hat in five is left open
    // One of three sizes of tom, not anywhere in between: a kit has three.
    const int size = some < 0.34f ? 0 : (some < 0.67f ? 1 : 2);
    switch (kit)
    {
        case kKit808:
            switch (drum)
            {
                case kKick:
                    // A ringing filter, kicked: a low sine that hangs on, with a few
                    // milliseconds of higher pitch at the very start.
                    r.hz = 49.0f;
                    r.sweep = 0.6f;
                    r.sweepTime = 0.012f;
                    r.time = 0.5f + 0.3f * some;
                    break;
                case kHat:
                    r.level = 0.0f;
                    r.metal = kMetal808;
                    r.hiss = 1.0f;
                    r.hissTime = open ? 0.35f : 0.05f;
                    r.tune = 0.95f;
                    r.bright = true;
                    break;
                case kBlip: // a tom
                {
                    static const float kToms[3] = { 100.0f, 130.0f, 165.0f };
                    r.hz = kToms[size];
                    r.sweep = 0.3f;
                    r.sweepTime = 0.03f;
                    r.time = 0.3f;
                    r.level = 0.8f;
                    break;
                }
                default: // the snare: two ringing filters and a snap of noise
                    r.hz = 173.0f;
                    r.second = 0.6f;
                    r.ratio = 336.0f / 173.0f;
                    r.time = 0.12f;
                    r.level = 0.6f;
                    r.hiss = 0.38f;
                    r.hissTime = 0.18f;
                    r.tune = 0.5f;
                    r.bright = true;
                    break;
            }
            break;
        case kKit909:
            switch (drum)
            {
                case kKick:
                    // An oscillator with an envelope on its pitch, and a click on top.
                    r.hz = 52.0f;
                    r.sweep = 4.0f;
                    r.sweepTime = 0.045f;
                    r.time = 0.35f + 0.1f * some;
                    r.hiss = 0.35f;
                    r.hissTime = 0.012f;
                    r.tune = 0.3f;
                    break;
                case kHat:
                    // The 909's hats are recordings of real cymbals. This is noise with
                    // its bottom taken off, which is the nearest thing here and not close.
                    r.level = 0.0f;
                    r.hiss = 0.33f;
                    r.hissTime = open ? 0.4f : 0.06f;
                    r.tune = 1.0f;
                    r.damp = 0.5f;
                    r.bright = true;
                    break;
                case kBlip:
                {
                    static const float kToms[3] = { 90.0f, 130.0f, 190.0f };
                    r.hz = kToms[size];
                    r.sweep = 1.0f;
                    r.sweepTime = 0.05f;
                    r.time = 0.28f;
                    r.level = 0.8f;
                    r.hiss = 0.06f;
                    r.hissTime = 0.03f;
                    r.tune = 0.4f;
                    break;
                }
                default:
                    r.hz = 185.0f;
                    r.sweep = 0.5f;
                    r.sweepTime = 0.02f;
                    r.second = 0.5f;
                    r.ratio = 1.78f;
                    r.time = 0.1f;
                    r.level = 0.6f;
                    r.hiss = 0.42f;
                    r.hissTime = 0.22f;
                    r.tune = 0.45f;
                    r.bright = true;
                    break;
            }
            break;
        case kKit606:
            switch (drum)
            {
                case kKick:
                    // Two ringing filters an octave or so apart, and over quickly.
                    r.hz = 62.0f;
                    r.sweep = 0.3f;
                    r.sweepTime = 0.01f;
                    r.second = 0.35f;
                    r.ratio = 2.1f;
                    r.time = 0.16f;
                    break;
                case kHat:
                    r.level = 0.0f;
                    r.metal = kMetal606;
                    r.hiss = 0.95f;
                    r.hissTime = open ? 0.25f : 0.04f;
                    r.tune = 1.0f;
                    r.bright = true;
                    break;
                case kBlip:
                    r.hz = size == 0 ? 120.0f : 180.0f;
                    r.sweep = 0.25f;
                    r.sweepTime = 0.02f;
                    r.time = 0.18f;
                    r.level = 0.8f;
                    break;
                default:
                    r.hz = 230.0f;
                    r.time = 0.07f;
                    r.level = 0.55f;
                    r.hiss = 0.38f;
                    r.hissTime = 0.11f;
                    r.tune = 0.55f;
                    r.bright = true;
                    break;
            }
            break;
        case kKitCr78:
            switch (drum)
            {
                case kKick:
                    r.hz = 65.0f;
                    r.sweep = 0.2f;
                    r.sweepTime = 0.01f;
                    r.time = 0.14f;
                    r.level = 0.9f;
                    break;
                case kHat:
                    // Noise through a filter that rings, where the later machines used
                    // their bank of square waves.
                    r.level = 0.0f;
                    r.hiss = 0.36f;
                    r.hissTime = open ? 0.3f : 0.035f;
                    r.tune = 0.85f;
                    r.damp = 0.25f;
                    break;
                case kBlip: // a bongo
                    r.hz = size == 0 ? 250.0f : 420.0f;
                    r.sweep = 0.15f;
                    r.sweepTime = 0.01f;
                    r.time = 0.09f;
                    r.level = 0.75f;
                    break;
                default:
                    r.hz = 210.0f;
                    r.time = 0.06f;
                    r.level = 0.5f;
                    r.hiss = 0.45f;
                    r.hissTime = 0.09f;
                    r.tune = 0.5f;
                    r.damp = 0.5f;
                    break;
            }
            break;
        default: // Modular: nothing in particular, and never quite the same twice
            switch (drum)
            {
                case kKick:
                    r.hz = 46.0f + 14.0f * some;
                    r.sweep = 3.5f + 2.0f * other;
                    r.sweepTime = 0.05f;
                    r.time = 0.22f + 0.14f * some;
                    break;
                case kHat:
                    r.level = 0.0f;
                    r.hiss = 0.45f;
                    r.hissTime = open ? 0.14f : 0.03f + 0.03f * some;
                    r.tune = 0.45f + 0.25f * some;
                    r.bright = true;
                    break;
                case kBlip:
                    r.hz = 140.0f + 420.0f * some;
                    r.sweep = 0.6f;
                    r.sweepTime = 0.02f;
                    r.ratio = 1.41f;
                    r.bend = 0.3f * other;
                    r.time = 0.06f + 0.10f * other;
                    r.level = 0.7f;
                    break;
                default: // a zap
                    r.hz = 220.0f + 900.0f * some;
                    r.sweep = 2.5f + 4.0f * other;
                    r.sweepTime = 0.07f + 0.08f * some;
                    r.time = 0.09f + 0.08f * other;
                    r.level = 0.5f;
                    r.hiss = 0.07f;
                    r.hissTime = r.time;
                    r.tune = 0.25f;
                    break;
            }
            break;
    }
}

void SeedSynth::strike(Voice& v, const Recipe& r, float level, uint32_t hiss)
{
    v.step = r.hz * (1.0f / kRate);
    v.sweep = r.sweep;
    v.pitchEnv = 1.0f;
    v.pitchDecay = r.sweep != 0.0f ? decayOver(r.sweepTime) : 0.0f;
    v.second = r.second;
    v.modRatio = r.ratio;
    v.index = r.bend;
    v.indexDecay = r.bend != 0.0f ? decayOver(r.bendTime) : 0.0f;
    v.amp = level * r.level;
    v.ampDecay = decayOver(r.time);
    v.hissAmp = level * r.hiss;
    v.hissDecay = r.hiss != 0.0f ? decayOver(r.hissTime) : 0.0f;
    v.tune = r.tune;
    v.damp = r.damp;
    v.bright = r.bright;
    v.metal = r.metal != nullptr;
    v.saw = r.saw;
    v.cut = r.cut;
    v.cutDecay = r.saw ? decayOver(r.cutTime) : 0.0f;
    for (int n = 0; n < 6; n++)
    {
        v.metalPhase[n] = 0.0f;
        v.metalStep[n] = r.metal != nullptr ? r.metal[n] * (1.0f / kRate) : 0.0f;
    }
    // Every hit starts from the same place, so the loop comes round the same every time:
    // the pass that's kept is the pass that was heard.
    v.phase = 0.0f;
    v.modPhase = 0.0f;
    v.low = 0.0f;
    v.band = 0.0f;
    // (Its hiss is its own as well. One shared by the voices would make each hat depend on
    // what else had been hissing since the loop began.)
    v.hiss = hiss | 1u;
    v.attack = 0.0f; // a millisecond's ramp, or every hit would start with a click
    v.active = true;
}

// What plays a note. The notes themselves are the idea's; this is only the instrument.
void SeedSynth::tone(Recipe& r, int synth, int root, int note, bool low, uint32_t pick)
{
    const float some = (float)(pick & 0xFFFF) * (1.0f / 65536.0f);
    const float other = (float)(pick >> 16) * (1.0f / 65536.0f);
    // C1, and up from there by the root and the note.
    r.hz = 32.703f * powf(2.0f, (float)(root + 12 + note) * (1.0f / 12.0f));
    // Short and plucked for the most part, with the odd one left to ring; the low voice
    // rings longer than the high ones.
    r.time = (some < 0.75f ? 0.07f + 0.25f * some : 0.35f + 0.6f * some) * (low ? 1.6f : 1.0f);
    switch (synth)
    {
        case kSynthBass:
            // Every note brought down into the one octave from C2, round, with a little
            // growl at the front. Four voices of it is a bassline with echoes of itself.
            r.hz = 65.406f * powf(2.0f, (float)(root + ((note % 12) + 12) % 12) * (1.0f / 12.0f));
            r.ratio = 1.0f;
            r.bend = 0.12f + 0.1f * other;
            r.bendTime = 0.08f;
            r.sweep = 0.5f;
            r.sweepTime = 0.006f;
            r.time = 0.2f + 0.35f * some;
            r.level = 0.72f;
            break;
        case kSynthAnalog:
        {
            // Two saws a few cents apart into a lowpass that opens on each note and
            // closes: the oldest synth patch there is. The saws aren't band-limited, so
            // the highest notes carry some aliasing under the filter.
            r.saw = true;
            r.ratio = 1.006f;
            float tune = r.hz * (6.2832f * 1.5f / kRate);
            r.tune = tune > 0.5f ? 0.5f : tune;
            r.cut = 0.25f + 0.45f * other;
            r.cutTime = 0.06f + 0.2f * some;
            r.damp = 0.45f;
            r.level = 0.6f;
            break;
        }
        case kSynthBell:
        {
            // FM at ratios that aren't whole numbers, left to ring.
            static const float kRatios[4] = { 3.5f, 1.41f, 2.76f, 5.4f };
            r.ratio = kRatios[(pick >> 4) % 4];
            r.bend = 0.18f + 0.2f * other;
            r.bendTime = 0.5f;
            r.time = 0.5f + 0.7f * some;
            r.level = 0.42f;
            break;
        }
        default:
        {
            static const float kRatios[6] = { 1.0f, 2.0f, 3.0f, 0.5f, 1.5f, 3.5f };
            r.ratio = kRatios[(pick >> 4) % 6];
            r.bend = other < 0.35f ? 0.0f : 0.35f * other;
            r.bendTime = 0.04f + 0.2f * some;
            r.level = 0.62f;
            break;
        }
    }
}

void SeedSynth::fire(int lane, const Hit& h, int repeat)
{
    Voice& v = voices_[lane];
    const uint32_t idea = settings_.idea;
    const uint32_t step = tick_ / kTicks;
    const uint32_t pick = stir(idea, (uint32_t)lane, step, 8);
    const float some = (float)(pick & 0xFFFF) * (1.0f / 65536.0f);
    const float other = (float)(pick >> 16) * (1.0f / 65536.0f);
    // Each repeat of a burst is quieter than the one before.
    float level = (float)h.level * (1.0f / 255.0f);
    for (int n = 0; n < repeat; n++)
        level *= 0.72f;
    Recipe r;
    if (h.tone)
    {
        tone(r, settings_.synth, settings_.root, h.note, lane == 0, pick);
    }
    else
    {
        recipe(r, settings_.kit, h.drum, some, other);
    }
    strike(v, r, level, stir(idea, (uint32_t)lane, step, 10));
    // The anchor stays in the middle; the others each keep a side for the length of the idea.
    const float pan = lane == 0 ? 0.0f : (chance(idea, (uint32_t)lane, 0, 9) * 1.4f - 0.7f);
    v.left = pan > 0.0f ? 1.0f - pan : 1.0f;
    v.right = pan < 0.0f ? 1.0f + pan : 1.0f;
}

// One drum by itself, from silence: for measuring it, and for nothing else.
void SeedSynth::audition(int kit, int drum, float some, float other, int16_t* out, uint32_t frames)
{
    SeedSettings s;
    s.kit = (uint8_t)kit;
    begin(s, frames);
    solo_ = true;
    Recipe r;
    recipe(r, kit, drum, some, other);
    strike(voices_[0], r, 0.8f, 12345u);
    voices_[0].left = voices_[0].right = 1.0f;
    render(out, frames);
    solo_ = false;
}

void SeedSynth::auditionNote(int synth, int note, int16_t* out, uint32_t frames)
{
    SeedSettings s;
    begin(s, frames);
    solo_ = true;
    Recipe r;
    tone(r, synth, 0, note, false, 0x40001000u);
    strike(voices_[0], r, 0.8f, 12345u);
    voices_[0].left = voices_[0].right = 1.0f;
    render(out, frames);
    solo_ = false;
}

// Whatever starts on this tick, and where the next tick is.
void SeedSynth::tick()
{
    const int step = (int)(tick_ / kTicks), within = (int)(tick_ % kTicks);
    for (int lane = 0; lane < kLanes; lane++)
    {
        const Hit h = hit(lane, step);
        if (!h.on)
            continue;
        const int apart = kTicks / h.repeats;
        if (within % apart == 0 && within / apart < h.repeats)
            fire(lane, h, within / apart);
    }
    const uint32_t ticks = (uint32_t)steps() * kTicks;
    tick_++;
    nextTick_ = tick_ >= ticks ? total_ : tickFrame(tick_);
}

uint32_t SeedSynth::tickFrame(uint32_t tick) const
{
    const uint32_t ticks = (uint32_t)steps() * kTicks;
    // (Each tick from the loop's start, not from the one before: nothing to add up and drift.)
    if (settings_.swing <= 50 || settings_.grid != 0)
        return (uint32_t)((uint64_t)tick * total_ / ticks);
    // Swung: sixteenths go in pairs, and the second of each pair comes late. The pair keeps
    // its length, so the eighths stay where they were and the loop is as long as it was.
    const uint32_t pairTicks = 2 * kTicks, pairs = ticks / pairTicks;
    const uint32_t pair = tick / pairTicks, in = tick % pairTicks;
    const uint32_t from = (uint32_t)((uint64_t)pair * total_ / pairs);
    const uint32_t length = (uint32_t)((uint64_t)(pair + 1) * total_ / pairs) - from;
    const uint32_t first = (uint32_t)((uint64_t)length * settings_.swing / 100);
    if (in < (uint32_t)kTicks)
        return from + (uint32_t)((uint64_t)in * first / kTicks);
    return from + first + (uint32_t)((uint64_t)(in - kTicks) * (length - first) / kTicks);
}

void SeedSynth::render(int16_t* out, uint32_t frames)
{
    if (total_ == 0)
    {
        for (uint32_t i = 0; i < frames * 2; i++)
            out[i] = 0;
        return;
    }
    while (frames != 0)
    {
        if (at_ >= total_)
        {
            at_ = 0;
            tick_ = 0;
            nextTick_ = 0;
        }
        while (!solo_ && at_ == nextTick_ && nextTick_ < total_)
            tick();
        if (solo_)
            nextTick_ = total_;
        // As far as the next tick, a small piece at a time.
        constexpr uint32_t kPiece = 64;
        uint32_t count = nextTick_ - at_;
        count = count > frames ? frames : count;
        count = count > kPiece ? kPiece : count;
        float left[kPiece], right[kPiece];
        for (uint32_t i = 0; i < count; i++)
            left[i] = right[i] = 0.0f;
        for (Voice& v : voices_)
        {
            if (!v.active)
                continue;
            for (uint32_t i = 0; i < count; i++)
            {
                float s = 0.0f;
                if (v.amp > 0.0f)
                {
                    v.pitchEnv *= v.pitchDecay;
                    const float step = v.step * (1.0f + v.sweep * v.pitchEnv);
                    v.phase += step;
                    if (v.phase >= 1.0f)
                        v.phase -= 1.0f;
                    float bend = 0.0f, beside = 0.0f;
                    if (v.saw)
                    {
                        v.modPhase += step * v.modRatio;
                        if (v.modPhase >= 1.0f)
                            v.modPhase -= 1.0f;
                        const float saws = v.phase + v.modPhase - 1.0f;
                        const float f = v.tune + v.cut;
                        v.cut *= v.cutDecay;
                        v.low += f * v.band;
                        v.band += f * (saws - v.low - v.damp * v.band);
                        s = v.low * v.amp;
                        v.amp *= v.ampDecay;
                    }
                    else if (v.index > 0.001f || v.second != 0.0f)
                    {
                        v.modPhase += step * v.modRatio;
                        if (v.modPhase >= 1.0f)
                            v.modPhase -= (float)(int)v.modPhase;
                        const float second = sine(v.modPhase);
                        bend = v.index * second;
                        beside = v.second * second;
                        v.index *= v.indexDecay;
                    }
                    if (!v.saw)
                    {
                        s = (sine(v.phase + bend) + beside) * v.amp;
                        v.amp *= v.ampDecay;
                    }
                }
                if (v.hissAmp > 0.0f)
                {
                    float source;
                    if (v.metal)
                    {
                        // Six square waves, none in tune with another.
                        source = 0.0f;
                        for (int n = 0; n < 6; n++)
                        {
                            v.metalPhase[n] += v.metalStep[n];
                            if (v.metalPhase[n] >= 1.0f)
                                v.metalPhase[n] -= 1.0f;
                            source += v.metalPhase[n] < 0.5f ? 0.25f : -0.25f;
                        }
                    }
                    else
                    {
                        v.hiss = v.hiss * 1664525u + 1013904223u;
                        source = (float)(int32_t)v.hiss * (1.0f / 2147483648.0f);
                    }
                    // A two-pole filter, one sample a pass: its top for a hat or a snare's
                    // snap, its middle for a click or a ringing cymbal.
                    v.low += v.tune * v.band;
                    const float high = source - v.low - v.damp * v.band;
                    v.band += v.tune * high;
                    s += (v.bright ? high : v.band) * v.hissAmp;
                    v.hissAmp *= v.hissDecay;
                }
                if (v.attack < 1.0f)
                    v.attack += 1.0f / 44.0f;
                const float a = s * (v.attack < 1.0f ? v.attack : 1.0f);
                left[i] += a * v.left;
                right[i] += a * v.right;
                // (Checked every frame, not every piece: where a voice falls silent can't
                // depend on how much was asked for at a time, or the same idea would come
                // out differently to the preview and to the file.)
                if (v.amp < 0.0002f && v.hissAmp < 0.0002f)
                {
                    v.active = false;
                    break;
                }
            }
        }
        for (uint32_t i = 0; i < count; i++)
        {
            // Four voices can land together: rounded off at the top, not cut.
            float l = left[i] * 0.7f, r = right[i] * 0.7f;
            l = l > 1.0f ? 1.0f : (l < -1.0f ? -1.0f : l);
            r = r > 1.0f ? 1.0f : (r < -1.0f ? -1.0f : r);
            l = l * (1.5f - 0.5f * l * l);
            r = r * (1.5f - 0.5f * r * r);
            *out++ = (int16_t)(l * 30000.0f);
            *out++ = (int16_t)(r * 30000.0f);
        }
        at_ += count;
        frames -= count;
    }
}

} // namespace looper
