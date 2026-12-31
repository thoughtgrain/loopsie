// Host test for the idea generator (source/seed/SeedSynth.cpp): the real code, measured.
#include "seed/SeedSynth.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace looper;

static int checks = 0, failed = 0;
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        checks++;                                                                                  \
        if (!(x))                                                                                  \
        {                                                                                          \
            failed++;                                                                              \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);                                    \
        }                                                                                          \
    } while (0)

static const uint32_t kBar = 88200; // a bar at 120 bpm

static std::vector<int16_t> loop(const SeedSettings& s, int passes = 2, uint32_t piece = 1024)
{
    SeedSynth synth;
    synth.begin(s, kBar);
    std::vector<int16_t> out(synth.totalFrames() * 2), slice(piece * 2);
    for (int pass = 0; pass < passes; pass++)
    {
        for (uint32_t at = 0; at < synth.totalFrames();)
        {
            const uint32_t n = synth.totalFrames() - at < piece ? synth.totalFrames() - at : piece;
            synth.render(slice.data(), n);
            memcpy(&out[at * 2], slice.data(), n * 4);
            at += n;
        }
    }
    return out;
}

static void writeWav(const char* path, const std::vector<int16_t>& audio)
{
    FILE* f = fopen(path, "wb");
    if (f == nullptr)
        return;
    const uint32_t bytes = (uint32_t)audio.size() * 2, rate = 44100, byteRate = rate * 4,
                   riff = 36 + bytes, fmt = 16;
    const uint16_t pcm = 1, channels = 2, align = 4, bits = 16;
    fwrite("RIFF", 1, 4, f), fwrite(&riff, 4, 1, f), fwrite("WAVEfmt ", 1, 8, f),
      fwrite(&fmt, 4, 1, f);
    fwrite(&pcm, 2, 1, f), fwrite(&channels, 2, 1, f), fwrite(&rate, 4, 1, f),
      fwrite(&byteRate, 4, 1, f);
    fwrite(&align, 2, 1, f), fwrite(&bits, 2, 1, f), fwrite("data", 1, 4, f),
      fwrite(&bytes, 4, 1, f);
    fwrite(audio.data(), 2, audio.size(), f);
    fclose(f);
}

int main(int argc, char** argv)
{
    // seed_test --wav folder: writes a few ideas there to listen to, and tests nothing.
    if (argc == 3 && strcmp(argv[1], "--wav") == 0)
    {
        for (int idea = 1; idea <= 6; idea++)
        {
            for (int lean = 0; lean <= 100; lean += 50)
            {
                SeedSettings s;
                s.idea = (uint16_t)(idea * 617);
                s.lean = (uint8_t)lean;
                char path[300];
                snprintf(path, sizeof(path), "%s/idea-%d-lean-%d.wav", argv[2], s.idea, lean);
                writeWav(path, loop(s));
            }
        }
        return 0;
    }

    printf("an idea is its settings, and nothing else\n");
    {
        SeedSettings s;
        s.idea = 4127;
        const std::vector<int16_t> a = loop(s), b = loop(s), small = loop(s, 2, 37);
        CHECK(a.size() == (size_t)kBar * 2 * 2);
        CHECK(a == b);
        CHECK(a == small); // however it's asked for
        SeedSettings other = s;
        other.idea = 4128;
        CHECK(loop(other) != a);
        // Loud enough to be a loop, and not flat against the ceiling.
        double sum = 0.0;
        int peak = 0, flat = 0;
        for (int16_t v : a)
        {
            sum += (double)v * v;
            peak = abs(v) > peak ? abs(v) : peak;
            flat += abs(v) >= 29990 ? 1 : 0;
        }
        const double rms = sqrt(sum / (double)a.size());
        printf("  idea 4127: rms %.0f, peak %d, %d samples at the ceiling\n", rms, peak, flat);
        CHECK(rms > 800.0 && peak > 8000 && peak <= 30000 && flat < (int)a.size() / 200);
    }

    printf("the ends of the Lean dial, and Density\n");
    {
        int drumsAtZero = 0, tonesAtZero = 0, drumsAtFull = 0, tonesAtFull = 0, middleTones = 0,
            middle = 0;
        int sparse = 0, busy = 0, outOfScale = 0, firsts = 0;
        for (int idea = 1; idea <= 200; idea++)
        {
            SeedSettings s;
            s.idea = (uint16_t)idea;
            s.scale = 0; // minor pentatonic
            for (int lane = 0; lane < SeedSynth::kLanes; lane++)
            {
                for (int step = 0; step < 32; step++)
                {
                    s.lean = 0;
                    s.density = 50;
                    SeedSynth::Hit h = SeedSynth::hit(s, lane, step);
                    drumsAtZero += h.on && !h.tone;
                    tonesAtZero += h.on && h.tone;
                    s.lean = 100;
                    h = SeedSynth::hit(s, lane, step);
                    drumsAtFull += h.on && !h.tone;
                    tonesAtFull += h.on && h.tone;
                    if (h.on)
                    {
                        const int pitch = h.note % 12;
                        outOfScale +=
                          !(pitch == 0 || pitch == 3 || pitch == 5 || pitch == 7 || pitch == 10);
                        CHECK(h.repeats >= 1 && h.repeats <= 4);
                    }
                    s.lean = 50;
                    h = SeedSynth::hit(s, lane, step);
                    middle += h.on;
                    middleTones += h.on && h.tone;
                    s.density = 10;
                    sparse += SeedSynth::hit(s, lane, step).on;
                    s.density = 90;
                    busy += SeedSynth::hit(s, lane, step).on;
                }
            }
            firsts += SeedSynth::hit(s, 0, 0).on;
        }
        printf("  lean 0: %d drums, %d notes; lean 100: %d drums, %d notes; lean 50: %d of %d are "
               "notes\n",
               drumsAtZero,
               tonesAtZero,
               drumsAtFull,
               tonesAtFull,
               middleTones,
               middle);
        printf("  hits a bar: %.1f sparse, %.1f in the middle, %.1f busy\n",
               sparse / 400.0,
               middle / 400.0,
               busy / 400.0);
        CHECK(tonesAtZero == 0 && drumsAtZero > 0);
        CHECK(drumsAtFull == 0 && tonesAtFull > 0);
        CHECK(middleTones > middle * 3 / 10 && middleTones < middle * 7 / 10);
        CHECK(sparse < middle && middle < busy);
        CHECK(sparse / 400.0 > 2.0 && busy / 400.0 < 48.0);
        CHECK(outOfScale == 0);
        CHECK(firsts == 200); // every idea has something on its first step
    }

    printf("the loop closes\n");
    {
        // The second time round carries the first's tails, so it's the one that loops: going
        // from its last frame to its first is no bigger a step than any inside it.
        int worst = 0;
        for (int idea = 1; idea <= 40; idea++)
        {
            SeedSettings s;
            s.idea = (uint16_t)(idea * 31);
            s.bars = 1;
            s.density = 80;
            const std::vector<int16_t> a = loop(s);
            const size_t frames = a.size() / 2;
            int inside = 0;
            for (size_t i = 1; i < frames; i++)
                inside =
                  abs(a[i * 2] - a[i * 2 - 2]) > inside ? abs(a[i * 2] - a[i * 2 - 2]) : inside;
            const int across = abs(a[0] - a[(frames - 1) * 2]);
            worst = across * 100 / (inside ? inside : 1) > worst
                      ? across * 100 / (inside ? inside : 1)
                      : worst;
            CHECK(across <= inside);
            // And a third time round is the second again: it has settled.
            CHECK(loop(s, 3) == a);
        }
        printf("  the step across the join is at most %d%% of the biggest inside\n", worst);
    }

    printf("seed: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
