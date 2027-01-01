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

    printf("the kits, one drum at a time\n");
    {
        // Each drum struck by itself and measured: the pitch it settles at (from the
        // spacing of its zero crossings once the start has passed), how long until it's a
        // hundredth of its loudest, and how much of it is up high. The targets are the
        // figures the recipes were written to, so this says the model does what it claims.
        // It does not say the model sounds like the machine: there's no recording of one
        // here to hold it against.
        struct Want
        {
            int kit, drum;
            const char* name;
            float hz, hzSlack; // slack 0: its pitch isn't checked
            float least, most; // seconds to a hundredth
            bool bright;
        };
        const Want wants[] = {
            { kKit808, SeedSynth::kKick, "808 kick", 49.0f, 3.0f, 0.25f, 0.60f, false },
            { kKit808, SeedSynth::kZap, "808 snare", 173.0f, 0.0f, 0.06f, 0.20f, true },
            { kKit808, SeedSynth::kHat, "808 hat", 0.0f, 0.0f, 0.015f, 0.06f, true },
            { kKit808, SeedSynth::kBlip, "808 tom", 100.0f, 6.0f, 0.12f, 0.30f, false },
            { kKit909, SeedSynth::kKick, "909 kick", 52.0f, 4.0f, 0.15f, 0.40f, false },
            { kKit909, SeedSynth::kZap, "909 snare", 185.0f, 0.0f, 0.08f, 0.25f, true },
            { kKit909, SeedSynth::kHat, "909 hat", 0.0f, 0.0f, 0.02f, 0.07f, true },
            { kKit909, SeedSynth::kBlip, "909 tom", 90.0f, 8.0f, 0.12f, 0.30f, false },
            { kKit606, SeedSynth::kKick, "606 kick", 62.0f, 0.0f, 0.06f, 0.16f, false },
            { kKit606, SeedSynth::kZap, "606 snare", 230.0f, 0.0f, 0.04f, 0.13f, true },
            { kKit606, SeedSynth::kHat, "606 hat", 0.0f, 0.0f, 0.012f, 0.05f, true },
            { kKit606, SeedSynth::kBlip, "606 tom", 120.0f, 6.0f, 0.07f, 0.18f, false },
            { kKitCr78, SeedSynth::kKick, "CR-78 kick", 65.0f, 4.0f, 0.05f, 0.14f, false },
            { kKitCr78, SeedSynth::kZap, "CR-78 snare", 210.0f, 0.0f, 0.03f, 0.10f, true },
            { kKitCr78, SeedSynth::kHat, "CR-78 hat", 0.0f, 0.0f, 0.01f, 0.05f, true },
            { kKitCr78, SeedSynth::kBlip, "CR-78 bongo", 250.0f, 12.0f, 0.03f, 0.10f, false },
        };
        for (const Want& w : wants)
        {
            const uint32_t frames = 66150; // a second and a half
            std::vector<int16_t> out(frames * 2);
            SeedSynth synth;
            synth.audition(w.kit, w.drum, 0.1f, 0.1f, out.data(), frames);
            int peak = 0;
            for (uint32_t i = 0; i < frames; i++)
                peak = abs(out[i * 2]) > peak ? abs(out[i * 2]) : peak;
            uint32_t last = 0;
            for (uint32_t i = 0; i < frames; i++)
                if (abs(out[i * 2]) * 100 >= peak)
                    last = i;
            const float seconds = (float)last / 44100.0f;
            // Pitch: upward zero crossings from 60 ms in to where it's died away.
            const uint32_t from = 2646, to = last > from + 2000 ? last : from + 2000;
            int crossings = 0;
            uint32_t first = 0, final = 0;
            for (uint32_t i = from + 1; i < to && i < frames; i++)
            {
                if (out[i * 2 - 2] < 0 && out[i * 2] >= 0)
                {
                    if (crossings == 0)
                        first = i;
                    final = i;
                    crossings++;
                }
            }
            const float hz =
              crossings > 1 ? (float)(crossings - 1) * 44100.0f / (float)(final - first) : 0.0f;
            // Brightness: crossings a second over the first 20 ms.
            int early = 0;
            for (uint32_t i = 1; i < 882; i++)
                early += (out[i * 2 - 2] < 0) != (out[i * 2] < 0);
            const float rate = (float)early * 25.0f;
            printf("  %-12s peak %5d, %3.0f ms to a hundredth, settles at %5.1f Hz, %5.0f "
                   "crossings/s at the start\n",
                   w.name,
                   peak,
                   seconds * 1000.0f,
                   hz,
                   rate);
            CHECK(peak > 4000 && peak <= 30000);
            CHECK(seconds >= w.least && seconds <= w.most);
            if (w.hzSlack > 0.0f)
                CHECK(hz > w.hz - w.hzSlack && hz < w.hz + w.hzSlack);
            CHECK(w.bright ? rate > 1500.0f : rate < 1500.0f);
        }
        // And a kit changes the drums and nothing else: the same steps, the same notes.
        SeedSettings a, b;
        a.idea = b.idea = 77;
        b.kit = kKit808;
        bool same = true;
        for (int lane = 0; lane < SeedSynth::kLanes; lane++)
        {
            for (int step = 0; step < 32; step++)
            {
                const SeedSynth::Hit x = SeedSynth::hit(a, lane, step),
                                     y = SeedSynth::hit(b, lane, step);
                same =
                  same && x.on == y.on && x.tone == y.tone && x.note == y.note && x.drum == y.drum;
            }
        }
        CHECK(same);
        CHECK(loop(a) != loop(b));
    }

    printf("the synths, one note at a time\n");
    {
        // The same note (the C two octaves up) on each, measured the way the drums are.
        float ms[kSeedSynthCount], rate[kSeedSynthCount], pitch[kSeedSynthCount];
        for (int synth = 0; synth < kSeedSynthCount; synth++)
        {
            const uint32_t frames = 88200;
            std::vector<int16_t> out(frames * 2);
            SeedSynth one;
            one.auditionNote(synth, 24, out.data(), frames);
            int peak = 0;
            uint32_t last = 0;
            for (uint32_t i = 0; i < frames; i++)
                peak = abs(out[i * 2]) > peak ? abs(out[i * 2]) : peak;
            for (uint32_t i = 0; i < frames; i++)
                if (abs(out[i * 2]) * 100 >= peak)
                    last = i;
            int all = 0, ups = 0;
            uint32_t first = 0, final = 0;
            for (uint32_t i = 1; i < last; i++)
            {
                all += (out[i * 2 - 2] < 0) != (out[i * 2] < 0);
                if (i > last / 2 && out[i * 2 - 2] < 0 && out[i * 2] >= 0)
                {
                    if (ups++ == 0)
                        first = i;
                    final = i;
                }
            }
            ms[synth] = (float)last / 44.1f;
            rate[synth] = (float)all * 44100.0f / (float)last;
            pitch[synth] = ups > 1 ? (float)(ups - 1) * 44100.0f / (float)(final - first) : 0.0f;
            printf(
              "  %-8s peak %5d, %4.0f ms to a hundredth, ends at %6.1f Hz, %5.0f crossings/s\n",
              kSeedSynthNames[synth],
              peak,
              ms[synth],
              pitch[synth],
              rate[synth]);
            CHECK(peak > 4000 && peak <= 30000);
        }
        // Bass brings the note down to the octave from C2; the others leave it at C4.
        CHECK(pitch[kSynthBass] > 64.0f && pitch[kSynthBass] < 67.0f);
        CHECK(pitch[kSynthAnalog] > 255.0f && pitch[kSynthAnalog] < 268.0f);
        CHECK(pitch[kSynthBell] > 255.0f && pitch[kSynthBell] < 268.0f);
        CHECK(ms[kSynthBell] > ms[kSynthModular] * 1.5f);
        // A synth changes the instrument and not the notes, and all four are different.
        SeedSettings base;
        base.idea = 77;
        base.lean = 100;
        std::vector<int16_t> seen[kSeedSynthCount];
        for (int synth = 0; synth < kSeedSynthCount; synth++)
        {
            SeedSettings s = base;
            s.synth = (uint8_t)synth;
            for (int step = 0; step < 32; step++)
                CHECK(SeedSynth::hit(s, 1, step).note == SeedSynth::hit(base, 1, step).note);
            seen[synth] = loop(s);
            for (int before = 0; before < synth; before++)
                CHECK(seen[synth] != seen[before]);
            // And four voices of it at once stay under the ceiling.
            std::vector<int16_t> out(88200 * 2);
            SeedSynth all;
            all.begin(s, 44100);
            all.render(out.data(), 88200);
            int clipped = 0;
            for (int16_t v : out)
                clipped += v >= 32700 || v <= -32700;
            CHECK(clipped == 0);
        }
    }

    printf("one voice at a time, swing and triplets\n");
    {
        SeedSettings base;
        base.idea = 4127;
        // Another take of a voice changes that voice and no other; take 0 is the idea's own.
        for (int lane = 0; lane < SeedSynth::kLanes; lane++)
        {
            SeedSettings s = base;
            s.take[lane] = 3;
            int moved = 0;
            for (int other = 0; other < SeedSynth::kLanes; other++)
            {
                for (int step = 0; step < 32; step++)
                {
                    const SeedSynth::Hit x = SeedSynth::hit(base, other, step),
                                         y = SeedSynth::hit(s, other, step);
                    const bool same =
                      x.on == y.on && x.tone == y.tone && x.note == y.note && x.drum == y.drum;
                    if (other == lane)
                        moved += !same;
                    else
                        CHECK(same);
                }
            }
            CHECK(moved > 0);
            // Left out, it has no steps at all, and the others still have theirs.
            SeedSettings quiet = base;
            quiet.mute = (uint8_t)(1 << lane);
            for (int step = 0; step < 32; step++)
                CHECK(!SeedSynth::hit(quiet, lane, step).on);
            CHECK(loop(quiet) != loop(base));
        }
        SeedSettings all = base;
        all.mute = 15;
        int loud = 0;
        for (int16_t v : loop(all))
            loud += v != 0;
        CHECK(loud == 0);

        // Swing moves the late sixteenth of each pair and nothing else: the eighths stay put
        // and the loop is the length it was.
        SeedSettings swung = base;
        swung.swing = 66;
        SeedSynth a, b;
        a.begin(base, 88200);
        b.begin(swung, 88200);
        CHECK(a.totalFrames() == b.totalFrames());
        bool evens = true, lates = true, rising = true;
        for (uint32_t t = 0; t < 32 * 12; t++)
        {
            if (t % 24 == 0)
                evens = evens && b.tickFrame(t) == a.tickFrame(t);
            if (t % 24 == 12)
            {
                // 66% of the pair: 0.66 * 2 steps into it.
                const uint32_t want = (t / 24) * 11025 + 11025 * 66 / 100;
                const uint32_t got = b.tickFrame(t);
                lates = lates && got + 2 >= want && got <= want + 2;
            }
            if (t > 0)
                rising = rising && b.tickFrame(t) >= b.tickFrame(t - 1);
        }
        CHECK(evens);
        CHECK(lates);
        CHECK(rising);
        CHECK(loop(swung) != loop(base));
        // And it's the same however it's asked for, as a straight one is.
        CHECK(loop(swung, 2, 1024) == loop(swung, 2, 333));
        printf("  swing 66: the late sixteenth at %u of a %u-frame pair\n",
               (unsigned)b.tickFrame(12),
               11025u);

        // Triplets: twelve steps a bar, the loop no longer or shorter, nothing past the end.
        SeedSettings three = base;
        three.grid = 1;
        three.swing = 70; // ignored on this grid
        CHECK(SeedSynth::stepsPerBar(three) == 12);
        SeedSynth c;
        c.begin(three, 88200);
        CHECK(c.totalFrames() == a.totalFrames() && c.steps() == 24);
        CHECK(c.tickFrame(12) == 88200 / 12);
        int hits = 0;
        for (int lane = 0; lane < SeedSynth::kLanes; lane++)
        {
            for (int at = 0; at < 24; at++)
                hits += SeedSynth::hit(three, lane, at).on;
            CHECK(!SeedSynth::hit(three, lane, 24).on);
        }
        CHECK(hits > 6);
        CHECK(SeedSynth::hit(three, 0, 0).on);
        CHECK(loop(three, 2, 1024) == loop(three, 2, 333));
        printf("  triplets: %d hits in two bars of twelve\n", hits);
    }

    printf("seed: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
