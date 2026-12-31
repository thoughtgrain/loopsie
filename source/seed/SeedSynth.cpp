#include "SeedSynth.h"

#include <cmath>

namespace looper
{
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
    const int steps = s.bars * kStepsPerBar;
    if (lane < 0 || lane >= kLanes || step < 0 || step >= steps)
        return h;
    const uint32_t idea = s.idea;
    const int inBar = step % kStepsPerBar;
    // Later bars are the first one again, mostly: a loop of unrelated bars is noise, and one
    // that only repeats is a bar. About one step in five goes its own way, and the last
    // quarter-bar of the loop more often, which is where a fill goes.
    int from = inBar;
    if (step >= kStepsPerBar)
    {
        const bool turnaround = step >= steps - 4;
        if (chance(idea, lane, step, 1) < (turnaround ? 0.55f : 0.20f))
            from = step;
    }
    const float density = (float)s.density * 0.01f;
    const float weight = kWeight[lane][inBar % 4 == 0 ? 0 : (inBar % 2 == 0 ? 1 : 2)];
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
    const float where = (float)step / (float)steps + chance(idea, 9, 0, 3);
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
    const int accent = inBar % 4 == 0 ? 60 : 0;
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
    float hz = 100.0f, seconds = 0.1f;
    v.sweep = 0.0f;
    v.pitchEnv = 1.0f;
    v.pitchDecay = 0.0f;
    v.index = 0.0f;
    v.indexDecay = 0.0f;
    v.modRatio = 1.0f;
    v.noise = 0.0f;
    v.bright = false;
    if (h.tone)
    {
        // C1, and up from there by the root and the note.
        hz = 32.703f * powf(2.0f, (float)(settings_.root + 12 + h.note) * (1.0f / 12.0f));
        // Short and plucked for the most part, with the odd one left to ring; the low voice
        // rings longer than the high ones.
        seconds =
          (some < 0.75f ? 0.07f + 0.25f * some : 0.35f + 0.6f * some) * (lane == 0 ? 1.6f : 1.0f);
        static const float kRatios[6] = { 1.0f, 2.0f, 3.0f, 0.5f, 1.5f, 3.5f };
        v.modRatio = kRatios[(pick >> 4) % 6];
        v.index = other < 0.35f ? 0.0f : 0.35f * other;
        v.indexDecay = decayOver(0.04f + 0.2f * some);
        level *= 0.62f;
    }
    else
    {
        switch (h.drum)
        {
            case kKick:
                hz = 46.0f + 14.0f * some;
                v.sweep = 3.5f + 2.0f * other;
                v.pitchDecay = decayOver(0.05f);
                seconds = 0.22f + 0.14f * some;
                break;
            case kHat:
                v.noise = 1.0f;
                v.bright = true;
                v.tune = 0.45f + 0.25f * some;
                seconds = other < 0.8f ? 0.03f + 0.03f * some : 0.14f;
                level *= 0.45f;
                break;
            case kBlip:
                hz = 140.0f + 420.0f * some;
                v.sweep = 0.6f;
                v.pitchDecay = decayOver(0.02f);
                v.modRatio = 1.41f;
                v.index = 0.3f * other;
                v.indexDecay = decayOver(0.03f);
                seconds = 0.06f + 0.10f * other;
                level *= 0.7f;
                break;
            default: // kZap
                hz = 220.0f + 900.0f * some;
                v.sweep = 2.5f + 4.0f * other;
                v.pitchDecay = decayOver(0.07f + 0.08f * some);
                v.noise = 0.12f;
                v.tune = 0.25f;
                seconds = 0.09f + 0.08f * other;
                level *= 0.55f;
                break;
        }
    }
    v.step = hz * (1.0f / kRate);
    // Every hit starts from the same place, so the loop comes round the same every time:
    // the pass that's kept is the pass that was heard.
    v.phase = 0.0f;
    v.modPhase = 0.0f;
    v.low = 0.0f;
    v.band = 0.0f;
    // (Its hiss is its own as well. One shared by the voices would make each hat depend on
    // what else had been hissing since the loop began.)
    v.hiss = stir(idea, (uint32_t)lane, step, 10) | 1u;
    v.amp = level;
    v.ampDecay = decayOver(seconds);
    v.attack = 0.0f; // a millisecond's ramp, or every hit would start with a click
    // The anchor stays in the middle; the others each keep a side for the length of the idea.
    const float pan = lane == 0 ? 0.0f : (chance(idea, (uint32_t)lane, 0, 9) * 1.4f - 0.7f);
    v.left = pan > 0.0f ? 1.0f - pan : 1.0f;
    v.right = pan < 0.0f ? 1.0f + pan : 1.0f;
    v.active = true;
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
    // (Each tick from the loop's start, not from the one before: nothing to add up and drift.)
    nextTick_ = tick_ >= ticks ? total_ : (uint32_t)((uint64_t)tick_ * total_ / ticks);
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
        while (at_ == nextTick_ && nextTick_ < total_)
            tick();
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
                v.pitchEnv *= v.pitchDecay;
                const float step = v.step * (1.0f + v.sweep * v.pitchEnv);
                v.phase += step;
                if (v.phase >= 1.0f)
                    v.phase -= 1.0f;
                float s;
                if (v.noise < 1.0f)
                {
                    float bend = 0.0f;
                    if (v.index > 0.001f)
                    {
                        v.modPhase += step * v.modRatio;
                        if (v.modPhase >= 1.0f)
                            v.modPhase -= (float)(int)v.modPhase;
                        bend = v.index * sine(v.modPhase);
                        v.index *= v.indexDecay;
                    }
                    s = sine(v.phase + bend);
                }
                else
                {
                    s = 0.0f;
                }
                if (v.noise > 0.0f)
                {
                    v.hiss = v.hiss * 1664525u + 1013904223u;
                    const float white = (float)(int32_t)v.hiss * (1.0f / 2147483648.0f);
                    // A two-pole filter, one sample a pass: its top for a hat, its middle
                    // for the hiss in a zap.
                    v.low += v.tune * v.band;
                    const float high = white - v.low - 0.7f * v.band;
                    v.band += v.tune * high;
                    s += v.noise * ((v.bright ? high : v.band) - s);
                }
                if (v.attack < 1.0f)
                    v.attack += 1.0f / 44.0f;
                const float a = s * v.amp * (v.attack < 1.0f ? v.attack : 1.0f);
                v.amp *= v.ampDecay;
                left[i] += a * v.left;
                right[i] += a * v.right;
                // (Checked every frame, not every piece: where a voice falls silent can't
                // depend on how much was asked for at a time, or the same idea would come
                // out differently to the preview and to the file.)
                if (v.amp < 0.0002f)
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
