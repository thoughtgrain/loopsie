// An idea to start from: a short loop of bleeps and blips, made from a number.
//
// Four voices on a grid of sixteenths, each step either a drum-like blip or a note, in the
// manner of a small modular patch left to run. Everything about a loop follows from its
// settings: the same number, lean, density, scale, root and length give the same audio every
// time, which is what lets the page play an idea, let it be turned back to, and write to the
// card exactly what was heard.
//
// It has no table of events. What a voice does on a step is worked out from the settings
// when it's asked for (hit()), by the picture and by the render alike, so an idea costs the
// Tracker's memory nothing but the voices' state.
//
// Main loop only. It isn't part of the engine and never runs in the audio interrupt: the
// page feeds what it renders to the engine's preview queue, or to a file.
#ifndef LOOPER_SEED_SYNTH_H_
#define LOOPER_SEED_SYNTH_H_

#include <cstdint>

namespace looper
{
struct SeedSettings
{
    uint16_t idea = 1;    // the number the loop is made from, 1..9999
    uint8_t lean = 50;    // 0 all drums .. 100 all notes
    uint8_t density = 50; // 0 sparse .. 100 busy
    uint8_t scale = 0;    // kSeedScales
    uint8_t root = 0;     // 0 C .. 11 B
    uint8_t bars = 2;     // 1, 2 or 4
    uint8_t kit = 0;      // what the drums are modelled on: kSeedKitNames
    uint8_t synth = 0;    // what plays the notes: kSeedSynthNames
    // One voice at a time: which take of it this is (0 is the idea's own; another number is
    // another part for that voice with the rest of the idea left as it was), and whether it's
    // left out.
    uint8_t take[4] = {};
    uint8_t mute = 0;   // a bit a voice
    uint8_t swing = 50; // where the off sixteenth falls in its pair: 50 straight .. 75
    uint8_t grid = 0;   // 0 sixteenths, 1 triplets (twelve steps a bar; swing doesn't apply)
};

constexpr int kSeedSynthCount = 4;
enum SeedSynthKind : uint8_t
{
    kSynthModular,
    kSynthBass,
    kSynthAnalog,
    kSynthBell
};
extern const char* const kSeedSynthNames[kSeedSynthCount];
constexpr int kSeedKitCount = 5;
enum SeedKit : uint8_t
{
    kKitModular,
    kKit808,
    kKit909,
    kKit606,
    kKitCr78
};
extern const char* const kSeedKitNames[kSeedKitCount];
extern const char* const kSeedDrumNames[kSeedKitCount][4];
constexpr int kSeedScaleCount = 8;
extern const char* const kSeedScaleNames[kSeedScaleCount];

class SeedSynth
{
  public:
    static constexpr int kLanes = 4;
    static constexpr int kStepsPerBar = 16;
    // A step is twelve ticks, so a hit can come two, three or four times within it.
    static constexpr int kTicks = 12;
    enum Drum : uint8_t
    {
        kKick,
        kHat,
        kBlip,
        kZap
    };

    struct Hit
    {
        bool on = false;
        bool tone = false;   // a note; otherwise a drum
        uint8_t drum = 0;    // which, when it's a drum
        int8_t note = 0;     // semitones above the root's lowest octave, when it's a note
        uint8_t level = 0;   // 0..255
        uint8_t repeats = 1; // 1..4 times within the step
    };

    // `barFrames` is the bar the loop is made to: bars of it is exactly the loop's length.
    void begin(const SeedSettings& settings, uint32_t barFrames);
    uint32_t totalFrames() const { return total_; }
    static int stepsPerBar(const SeedSettings& s) { return s.grid != 0 ? 12 : kStepsPerBar; }
    int steps() const { return settings_.bars * stepsPerBar(settings_); }
    // Where a tick of the loop falls, in frames: even, or with the swing in it.
    uint32_t tickFrame(uint32_t tick) const;
    // What a voice does on a step. The same answer whenever it's asked.
    Hit hit(int lane, int step) const;
    static Hit hit(const SeedSettings& settings, int lane, int step);
    // The next `frames` of the loop, interleaved stereo. It goes round: after the last frame
    // comes the first, with whatever was still ringing carried over, so a loop cut from the
    // second time round has the first's tails at its start and closes without a click.
    void render(int16_t* out, uint32_t frames);
    uint32_t position() const { return at_; }
    // One drum of one kit by itself, mono on both sides: what the test measures.
    void audition(int kit, int drum, float some, float other, int16_t* out, uint32_t frames);
    // And one note of one synth, the same way.
    void auditionNote(int synth, int note, int16_t* out, uint32_t frames);

  private:
    struct Recipe;
    struct Voice
    {
        bool active = false;
        float phase = 0.0f, step = 0.0f; // the sine, in turns a frame
        float sweep = 0.0f, pitchEnv = 0.0f, pitchDecay = 0.0f;
        float modPhase = 0.0f, modRatio = 1.0f, index = 0.0f, indexDecay = 0.0f, second = 0.0f;
        float amp = 0.0f, ampDecay = 0.0f, attack = 1.0f;
        float hissAmp = 0.0f, hissDecay = 0.0f;
        float low = 0.0f, band = 0.0f, tune = 0.0f, damp = 0.7f; // the hiss's filter
        uint32_t hiss = 1;
        bool bright = false; // the filter's top, not its middle
        bool metal = false;  // square waves in place of noise
        bool saw = false;    // two saws through the filter in place of the sine
        float cut = 0.0f, cutDecay = 0.0f; // how far the filter is open above tune, closing
        float metalPhase[6] = {}, metalStep[6] = {};
        float left = 1.0f, right = 1.0f;
    };

    static void recipe(Recipe&, int kit, int drum, float some, float other);
    static void tone(Recipe&, int synth, int root, int note, bool low, uint32_t pick);
    static void strike(Voice&, const Recipe&, float level, uint32_t hiss);
    void fire(int lane, const Hit& hit, int repeat);
    void tick();

    SeedSettings settings_;
    uint32_t bar_ = 0, total_ = 0, at_ = 0;
    uint32_t tick_ = 0, nextTick_ = 0;
    bool solo_ = false; // audition(): nothing fires by itself
    Voice voices_[kLanes];
};

} // namespace looper

#endif
