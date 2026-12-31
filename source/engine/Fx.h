// The effects in a track's chain after the tape and grains, and the reverb all tracks share.
//
// Everything here runs in the audio interrupt: single-precision floats only, no heap, no
// library calls that could turn into double maths. Delay memory is handed in by the engine
// (it lives in external RAM), so nothing here owns a buffer.
#ifndef LOOPER_FX_H_
#define LOOPER_FX_H_

#include "Tape.h"

#include <cmath>

namespace looper
{
#ifdef LOOPER_SAMPLE_RATE
constexpr float kSampleRate = LOOPER_SAMPLE_RATE;
#else
constexpr float kSampleRate = 44100.0f;
#endif

inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

// Cheap, smooth saturation: exactly x for small x, levels off at +-1.
inline float softClip(float x)
{
    if (x > 1.5f)
        return 1.0f;
    if (x < -1.5f)
        return -1.0f;
    return x - (4.0f / 27.0f) * x * x * x;
}

// The last thing before the converter. Untouched up to 0.8 of full scale, so a loop comes
// out as it went in; above that it bends towards full scale and never passes it. softClip
// was here before and starts bending at once: a loud sample came out audibly squashed.
inline float outputClip(float x)
{
    constexpr float kKnee = 0.8f, kRoom = 1.0f - kKnee;
    const float size = x < 0.0f ? -x : x;
    if (size <= kKnee)
        return x;
    const float over = (size - kKnee) * (1.0f / kRoom);
    const float bent = kKnee + kRoom * over / (1.0f + over);
    return x < 0.0f ? -bent : bent;
}

// 2^(semitones/12) without powf: good to a few cents over +-24 semitones.
float pitchRatio(float semitones);

struct Rng
{
    uint32_t s = 0x2545F491u;
    uint32_t next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    float unit() { return (float)(next() >> 8) * (1.0f / 16777216.0f); } // 0..1
    float bipolar() { return unit() * 2.0f - 1.0f; }
};

// State-variable filter (trapezoidal), stereo. Stable at any cutoff and resonance.
class Filter
{
  public:
    // cutoff and reso 0..1; slope 0 low-pass, 0.5 band-pass, 1 high-pass, and anything between
    void set(float cutoff, float reso, float slope);
    void process(float* left, float* right);
    void reset() { ic1_[0] = ic1_[1] = ic2_[0] = ic2_[1] = 0.0f; }

  private:
    float g_ = 0.0f, k_ = 2.0f;
    float trim_ = 1.0f;
    float a1_ = 0.0f, a2_ = 0.0f, a3_ = 0.0f;
    float ic1_[2] = {}, ic2_[2] = {};
    float low_ = 1.0f, band_ = 0.0f, high_ = 0.0f;
    bool bypass_ = true;
};

// A bank of tuned resonators beside the filter: the loop excites eight two-pole resonators
// tuned to a scale above a root, and they ring on after it. The filter's cutoff and mode decide
// which of them are fed, so sweeping the cutoff walks up the chord instead of up the spectrum.
// Eight bands a loop, not dozens, is what this processor can carry on four loops at once.
class Ring
{
  public:
    static constexpr int kBands = 8;
    static constexpr int kScales = 6; // harmonics, fifths, major, minor, pentatonic, whole tone
    // Call before the filter, with the block the filter is about to change.
    void feed(const float* left, const float* right);
    // amount, decay and cutoff 0..1; pitch in semitones from C2; slope as the filter's;
    // tilt -1..1; waves, noise and rate 0..1
    void set(float amount,
             float decay,
             int pitch,
             int scale,
             float cutoff,
             float slope,
             float tilt,
             float waves,
             float noise,
             float rate);
    // Call after the filter: crossfades the filtered block towards the bank.
    void process(float* left, float* right);
    bool on() const { return on_; }
    // How many of the resonators run, from the root up: the engine takes the top ones away
    // when a block is short of time. One that's taken fades out over a block and then
    // costs nothing; given back, it fades in.
    static constexpr int kFewest = 4;
    void limit(int bands)
    {
        limit_ = bands < kFewest ? kFewest : (bands > kBands ? kBands : bands);
    }

  private:
    int limit_ = kBands;
    // Zeroed, so a feed() that comes before the set() that switches the bank on (feed does
    // nothing while it's off) leaves silence here and not whatever the memory held.
    float in_[kBlock] = {};
    float c1_[kBands] = {}, c2_[kBands] = {}, norm_[kBands] = {}, hz_[kBands] = {};
    float drive_[kBands] = {}, y1_[kBands] = {}, y2_[kBands] = {};
    // Waves and Noise: each resonator's loudness now, and where it's heading this block.
    float level_[kBands], want_[kBands], wander_[kBands], aim_[kBands];
    float phase_ = 0.0f, due_ = 0.0f;
    Rng rng_;
    bool moving_ = false;
    float amount_ = 0.0f, last_ = 0.0f, decay_ = -1.0f, tilt_ = -2.0f;
    int pitch_ = -1000, scale_ = -1;
    bool on_ = false;
};

// Noise that follows the sound, Drive (saturation), Crush (sample-rate reduction), Tilt
// (dark/bright) and a one-knob compressor, in that order.
class Color
{
  public:
    void set(float drive, float crush, float tilt);
    // All 0..1. Leaving both amounts at 0 leaves the sound as set() alone has it.
    void setMore(float compress, float noise, float noiseDecay, float noiseTone);
    void process(float* left, float* right);

  private:
    float pre_ = 1.0f, post_ = 1.0f;
    float hold_ = 1.0f, phase_ = 0.0f;
    float heldL_ = 0.0f, heldR_ = 0.0f;
    float lowGain_ = 1.0f, highGain_ = 1.0f;
    float lpL_ = 0.0f, lpR_ = 0.0f;
    bool drive_ = false, crush_ = false, tilt_ = false;
    // noise
    Rng rng_;
    float noise_ = 0.0f, follow_ = 0.0f, hang_ = 0.0f;
    float wide_ = 0.0f, narrow_ = 0.0f;
    float nA_[2] = {}, nB_[2] = {};
    // compressor
    float threshold_ = 1.0f, ratio_ = 1.0f, makeup_ = 1.0f, gain_ = 1.0f;
    bool compress_ = false;
};

// Stereo delay whose time glides like tape when it changes.
// A stereo frame of 16-bit audio read or written as one word. Loop memory and the echo lines
// live in the SDRAM, where every access costs several times what the arithmetic around it
// does (tools/cost), so a frame is one access instead of two. Frames sit on 4-byte boundaries.
struct __attribute__((may_alias)) FrameWord
{
    uint32_t word;
};
inline void loadFrame(const int16_t* frame, float& left, float& right)
{
    const uint32_t word = ((const FrameWord*)frame)->word;
    left = (float)(int16_t)(word & 0xFFFF);
    right = (float)(int16_t)(word >> 16);
}
inline void storeFrame(int16_t* frame, int16_t left, int16_t right)
{
    ((FrameWord*)frame)->word = (uint32_t)(uint16_t)left | ((uint32_t)(uint16_t)right << 16);
}

// Clears a block of floats a word at a time. The small C library's memset on the device
// writes single bytes, which made clearing buffers a tenth of a quiet block.
inline void clearBlock(float* block, int count = kBlock)
{
    for (int i = 0; i < count; i++)
        block[i] = 0.0f;
}

class Echo
{
  public:
    static constexpr uint32_t kFrames = 65536; // 1.49 s, a power of two
    void init(int16_t* memory) // kFrames * 2 samples, zeroed
    {
        line_ = memory;
    }
    void set(float delayFrames, float feedback, float tone);
    // in: the loops' sends, summed. wet: the repeats alone, written (not added). False when
    // nothing has come in for longer than the repeats last: wet is silence and no work is done.
    bool process(const float* inLeft, const float* inRight, float* wetLeft, float* wetRight);

  private:
    int16_t* line_ = nullptr;
    uint32_t write_ = 0;
    float delay_ = 11025.0f, wantDelay_ = 11025.0f;
    float feedback_ = 0.0f, toneCoef_ = 1.0f;
    float lpL_ = 0.0f, lpR_ = 0.0f;
    uint32_t quiet_ = 0xFFFFFFFFu, tail_ = 0; // blocks since anything came in; blocks it rings for
};

// Delay: a loop's own repeats. As cheap as a delay gets, so four loops can each have one: a
// single line for both sides (the loop's pan places it), whole frames with no interpolation,
// one pole of tone in the feedback. The line is 64 KB of loop memory, not of the Tracker's RAM.
class Delay
{
  public:
    static constexpr uint32_t kFrames = 32768; // 0.74 s, a power of two
    void init(int16_t* memory)                 // kFrames samples
    {
        line_ = memory;
    }
    // delayFrames: any length; one longer than the line is halved until it fits, which keeps
    // it in time. feedback, tone and mix 0..1; mix 0.5 is the loop and its repeats alike.
    void set(float delayFrames, float feedback, float tone, float mix);
    void process(float* left, float* right);
    // Whether repeats are still sounding: a loop that has stopped runs on until they're gone.
    bool ringing() const { return tail_ > 0; }
    // The delay isn't in a slot this block: what's in the line is forgotten, so it doesn't
    // come back when the delay does. Nothing is cleared; the line just counts as empty.
    void rest()
    {
        filled_ = 0;
        tail_ = 0;
        low_ = 0.0f;
    }

  private:
    int16_t* line_ = nullptr;
    uint32_t write_ = 0;
    uint32_t filled_ = 0; // frames written since it was last empty, up to the whole line
    uint32_t delay_ = 11025, want_ = 11025;
    float feedback_ = 0.0f, toneCoef_ = 1.0f, dry_ = 1.0f, wet_ = 0.0f;
    float low_ = 0.0f;
    uint32_t tail_ = 0, tailBlocks_ = 0; // blocks the repeats still ring; how many a note gets
};

// Band: keeps one band of the loop, from Low to High, 12 dB an octave each side. It's what
// makes an effect lane work on the lows, the mids or the highs of the loop it follows.
class Band
{
  public:
    // Both 0..1 over 20 Hz..20 kHz. Low at 0 and High at 1 pass the loop untouched.
    void set(float low, float high);
    void process(float* left, float* right);

  private:
    float lowWas_ = -1.0f, highWas_ = -1.0f;
    float cut_ = 0.0f, top_ = 1.0f; // one-pole coefficients; 0 and 1 are "not in the path"
    float under_[2][2] = {}, over_[2][2] = {};
};

// Gate: the loop let through while a level is over the threshold. Keyed from the loop itself
// it's a gate; keyed from another loop it works the other way, a duck: quiet while that one
// is loud. The level is read once a block (2.9 ms), which is all an attack that fast needs.
class Gate
{
  public:
    // All 0..1. depth 1 closes it completely.
    void set(float threshold, float depth, float release);
    // key: the other loop's level this block, 0..1; below 0, the loop's own.
    void process(float* left, float* right, float key);

  private:
    float threshold_ = 0.1f, floor_ = 0.0f, release_ = 0.001f;
    float gain_ = 1.0f;
};

// Ring mod: the loop multiplied by a sine.
class RingMod
{
  public:
    void set(float freq, float mix); // both 0..1; freq over 20 Hz..5 kHz
    void process(float* left, float* right);

  private:
    float freqWas_ = -1.0f, step_ = 0.0f, phase_ = 0.0f; // phase -1..1, a whole turn
    float mix_ = 0.0f, lastMix_ = 0.0f;
};

// Stutter: while Hold is on, the slice just heard, again and again. Stereo, 16-bit, in loop
// memory: 128 KB a loop.
class Stutter
{
  public:
    static constexpr uint32_t kFrames = 32768; // 0.74 s a side, a power of two
    void init(int16_t* memory)                 // 2 * kFrames samples
    {
        line_ = memory;
    }
    // sliceFrames: one longer than the line can hold is halved until it fits.
    void set(float sliceFrames, bool hold);
    void process(float* left, float* right);
    bool holding() const { return holding_ || blend_ > 0.0f; }
    void rest()
    {
        holding_ = false;
        blend_ = 0.0f;
        filled_ = 0;
    }

  private:
    static constexpr int kEdge = 32; // frames a slice fades in and out over
    int16_t* line_ = nullptr;
    uint32_t write_ = 0, filled_ = 0;
    uint32_t length_ = 4096, start_ = 0, grabbed_ = 0, at_ = 0;
    bool want_ = false, holding_ = false;
    float blend_ = 0.0f; // 0 the loop, 1 the slice
};

// Phaser: four all-pass stages a side, swept by a triangle, the two sides a quarter turn apart.
class Phaser
{
  public:
    void set(float rate, float depth, float feedback, float mix); // all 0..1
    void process(float* left, float* right);

  private:
    float rate_ = 0.0f, depth_ = 0.0f, feedback_ = 0.0f, mix_ = 0.0f, lastMix_ = 0.0f;
    float phase_ = 0.0f;
    float coef_[2] = { 0.9f, 0.9f };
    float state_[2][4] = {}, back_[2] = {};
};

// Width: the difference between the two sides turned up or down, and optionally taken out of
// the bottom of the loop. A mono loop has no difference, so it does nothing to one.
class Width
{
  public:
    void set(float width, float monoBelow); // width 0.5 is as it was
    void process(float* left, float* right);

  private:
    float width_ = 1.0f, lastWidth_ = 1.0f, cut_ = 0.0f, low_ = 0.0f;
};

// Freq shift: every pitch moved by the same number of Hz, so harmonics stop being harmonics.
// The loop is summed to mono, split into two copies a quarter turn apart (two chains of four
// all-pass sections) and those multiplied by a sine and a cosine: one sideband, no ring mod's
// mirror image. The shifted sound is mono; Mix brings it in over the loop as it was.
class Shifter
{
  public:
    void set(float amount, float mix); // amount 0.5 is no shift; either end is 1 kHz
    void process(float* left, float* right);

  private:
    float amountWas_ = -1.0f, turnCos_ = 1.0f, turnSin_ = 0.0f;
    float cos_ = 1.0f, sin_ = 0.0f; // the point on the circle
    float mix_ = 0.0f, lastMix_ = 0.0f;
    float hist_[2][5][2] = {}; // [path][stage, 0 what went in][odd or even sample]
    float late_ = 0.0f;        // the first path's extra sample of delay
};

// Comb: a very short delay fed back on itself, which rings at one pitch. Drums through it
// turn into notes. The line is 2 KB of loop memory, mono.
class Comb
{
  public:
    static constexpr uint32_t kFrames = 1024; // down to 43 Hz, a power of two
    void init(int16_t* memory)                // kFrames samples
    {
        line_ = memory;
    }
    // note: semitones up from 55 Hz, any fraction. The rest 0..1.
    void set(float note, float feedback, float tone, float mix);
    void process(float* left, float* right);
    void rest()
    {
        filled_ = 0;
        low_ = 0.0f;
    }

  private:
    int16_t* line_ = nullptr;
    uint32_t write_ = 0, filled_ = 0;
    float noteWas_ = -1.0f, want_ = 200.0f, delay_ = 200.0f;
    float feedback_ = 0.0f, toneCoef_ = 1.0f, mix_ = 0.0f, lastMix_ = 0.0f, low_ = 0.0f;
};

// Vinyl: crackle, hiss and a rolled-off top. The crackle is a pop now and then on one side
// or the other, from a counter that's cheap and doesn't repeat for hours.
class Vinyl
{
  public:
    void set(float crackle, float hiss, float tone); // all 0..1; tone 1 leaves the top alone
    void process(float* left, float* right);

  private:
    uint32_t seed_ = 0x56494E59u, often_ = 0;
    float loud_ = 0.0f, hiss_ = 0.0f, toneWas_ = -1.0f, top_ = 1.0f;
    float pop_[2] = {}, low_[2] = {};
};

// Auto-pan: the loop moved from side to side in time with the bar.
class AutoPan
{
  public:
    void set(float depth, int shape);
    // phase: where in its turn the block starts, 0..1; below 0, carry on from the last block
    // (nothing is running to keep time with). step: turns a sample.
    void process(float* left, float* right, float phase, float step);

  private:
    float depth_ = 0.0f, phase_ = 0.0f, place_ = 0.0f;
    float gainL_ = 1.0f, gainR_ = 1.0f;
    uint32_t seed_ = 0x50414E21u;
    uint8_t shape_ = 0;
};

// Bit flip: one bit of each 16-bit sample turned over, cleared or set. A high bit is a
// different sound entirely; a low one is grit.
class Bits
{
  public:
    void set(int bit, int mode, float mix); // bit 0 is the sample's second-highest
    void process(float* left, float* right);

  private:
    int32_t mask_ = 0x400;
    uint8_t mode_ = 0;
    float mix_ = 0.0f, lastMix_ = 0.0f;
};

// Octave: the loop turned the right way up (every dip made a peak), which doubles its pitch
// and adds the fuzz an octave pedal has.
class Octave
{
  public:
    void set(float amount, float tone);
    void process(float* left, float* right);

  private:
    float amount_ = 0.0f, lastAmount_ = 0.0f, toneWas_ = -1.0f, top_ = 1.0f;
    float mean_[2] = {}, low_[2] = {};
};

// Tape stop: while Hold is on, the loop slows to a halt as a tape with the motor cut does; let
// go, it spins back up. It plays from a short stereo line it's always writing, 64 KB a loop.
class TapeStop
{
  public:
    static constexpr uint32_t kFrames = 16384; // 0.37 s a side, a power of two
    void init(int16_t* memory)                 // 2 * kFrames samples
    {
        line_ = memory;
    }
    // stopFrames: how long it takes to stop; halved until the line can hold what that needs.
    void set(float stopFrames, bool hold);
    void process(float* left, float* right);
    bool holding() const { return mode_ != kThrough || blend_ > 0.0f; }
    void rest()
    {
        mode_ = kThrough;
        blend_ = 0.0f;
        filled_ = 0;
    }

  private:
    enum Mode : uint8_t
    {
        kThrough,
        kStopping, // and stopped, for as long as it's held
        kStarting
    };
    static constexpr int kEdge = 32;
    int16_t* line_ = nullptr;
    uint32_t write_ = 0, filled_ = 0;
    float slow_ = 1.0f / 8192.0f; // how much speed is lost a sample
    float speed_ = 1.0f, lag_ = 0.0f, blend_ = 0.0f;
    bool want_ = false;
    Mode mode_ = kThrough;
};

// Fold: a wavefolder. The loop is turned up and whatever passes full scale is folded back on
// itself, so loud parts grow overtones where a clipper would flatten them. It holds no audio:
// a few numbers a loop.
class Fold
{
  public:
    // All 0..1. `amount` 0 with `bias` 0 passes the loop untouched.
    void set(float amount, float bias, float tone, float mix);
    void process(float* left, float* right);

  private:
    template<bool kDc, bool kLow, bool kBlend>
    void steady(float* io, int side);
    template<bool kDc, bool kLow>
    void glide(float* io, int side);
    static constexpr float kDcHold = 0.9985f;
    bool dcOn_ = false; // Bias has been used since the effect came on
    float amount_ = -1.0f;
    float gain_ = 1.0f, level_ = 1.0f, bias_ = 0.0f, tone_ = 1.0f, mix_ = 0.0f;
    float lastGain_ = 1.0f, lastLevel_ = 1.0f, lastBias_ = 0.0f, lastMix_ = 0.0f;
    float low_[2] = {}, dcIn_[2] = {}, dcOut_[2] = {};
};

// Chorus: a short delay line a side whose length is swept, in the line of the Polyend Synth's
// MOD effect (delay lines with feedback, a few models of how they're tapped and fed).
// The lines are 16-bit and live in the Tracker's own fast memory: 2 KB a loop.
class Chorus
{
  public:
    static constexpr int kFrames = 512; // 11.6 ms, a power of two
    enum Model : uint8_t
    {
        kChorus,   // one tap a side, the two sides a quarter turn apart
        kEnsemble, // two taps a side at unrelated speeds: thicker, no single wobble to hear
        kFlanger,  // a fifth of the delay, made for feedback
        kCross,    // each side's feedback goes to the other
    };
    // mix, rate, depth and time 0..1; feedback -1..1
    void set(float mix, float rate, float depth, int model, float feedback, float time);
    void process(float* left, float* right);

  private:
    int16_t line_[2][kFrames];
    uint32_t write_ = 0;
    float phase_ = 0.0f, phase2_ = 0.0f;
    float step_ = 0.0f, depth_ = 0.0f, base_ = 200.0f, feedback_ = 0.0f;
    float mix_ = 0.0f, lastMix_ = 0.0f;
    float at_[2][2] = { { 200.0f, 200.0f }, { 200.0f, 200.0f } }; // each side's taps, in frames
    float fbL_ = 0.0f, fbR_ = 0.0f;
    uint8_t model_ = kChorus;
    bool cleared_ = false;
};

// Smear: two all-pass filters a side, one after the other, in the line of the diffuser in
// Mutable Instruments' Clouds. It keeps every frequency as loud as it was and scatters when
// each arrives, so a grain's edge turns from a click into a breath. 1.5 KB a loop.
class Smear
{
  public:
    // Crossfades the block towards its smeared self by `amount` (0..1).
    void process(float* left, float* right, float amount);

  private:
    // (Three was the plan. The third cost as much as the first two and added the least.)
    static constexpr int kStages = 2;
    static constexpr int kLength[2][kStages] = { { 149, 241 }, { 163, 263 } };
    static constexpr int kTotal = 149 + 241 + 163 + 263;
    int16_t line_[kTotal];
    uint16_t at_[2][kStages] = {};
    float last_ = 0.0f;
    bool cleared_ = false;
};

// Slow modulation source: one per track.
class Motion
{
  public:
    // rate 0..1 (0.05 Hz .. 12 Hz), shape 0 sine, 1 triangle, 2 steps, 3 drift, 4 square,
    // 5 ramp. Returns -1..1.
    float next(float rate, int shape);
    // The same, with the phase (0..1) given by the bar clock instead of the rate.
    float at(float phase, int shape);
    float phase() const { return phase_; }
    void seed(uint32_t s) { rng_.s = s; }
    // The shapes that are the same every time round (sine, triangle, square, ramp), for
    // whoever wants to draw one. -1..1.
    static float curve(float phase, int shape);

  private:
    float shape(int shape) const;
    float phase_ = 0.0f;
    float held_ = 0.0f, from_ = 0.0f;
    Rng rng_;
};

// The reverb every track sends to: four delay lines feeding each other, two diffusers in
// front. Small enough for an M4, long enough to sit behind four loops.
class Space
{
  public:
    // The two diffusers and the two shorter delay lines live in the processor's own RAM,
    // the two longer lines in the loop memory, which costs several times as much to reach.
    // Every line is read and written once a frame whatever its length, so this takes two
    // thirds of the reverb's slow accesses away for 28 KB.
    static constexpr uint32_t kShiftFloats = 2048; // the shimmer's window, a power of two: 46 ms
    static constexpr uint32_t kFastFloats = 211 + 337 + 3041 + 3539 + kShiftFloats;
    static constexpr uint32_t kMemoryFloats = 16384;
    void init(float* fast, float* memory); // kFastFloats and kMemoryFloats floats, zeroed
    void set(float size, float damp, float shimmer = 0.0f); // all 0..1
    // in: the summed sends; out: the wet signal, added to left and right
    void process(const float* inLeft, const float* inRight, float* left, float* right, float gain);

  private:
    struct Line
    {
        float* data;
        uint32_t length;
        uint32_t pos;
    };
    Line lines_[4];
    Line diffusers_[2];
    float feedback_ = 0.7f, damp_ = 0.3f;
    // Shimmer: what the lines put out, read back an octave up and fed in again.
    float* shift_ = nullptr;
    uint32_t shiftAt_ = 0;
    float shimmer_ = 0.0f, shimmerLp_ = 0.0f, shimmerOut_ = 0.0f;
    float lp_[4] = {};
    bool silent_ = true;
    uint32_t quiet_ = 0;
    uint32_t faint_ = 0; // blocks in a row with no input and an inaudible tail
};

} // namespace looper

#endif
