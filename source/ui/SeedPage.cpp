#include "SeedPage.h"

#include "Pages.h"
#include "Platform.h"

#include <cstdio>
#include <cstring>

namespace looper
{
namespace
{
constexpr char kFolder[] = "/Loopsie/Generated";
constexpr uint32_t kStillMs = 200; // a dial has stopped: start the idea again as it's now set
constexpr int kPicLeft = 76, kPicWidth = 700; // the picture
constexpr int kNotesTop = 78, kNotesHeight = 212;
constexpr int kDrumsTop = 304, kDrumRow = 17;
constexpr int kTopNote = 12 * 4 + 11; // the highest a voice can reach

void copyLabel(char dest[14], const char* text)
{
    strncpy(dest, text, 13);
    dest[13] = 0;
}

const char* const kRoots[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const uint8_t kBarChoices[3] = { 1, 2, 4 };
// The scales again, short enough to sit beside a root in one key's width.
const char* const kScaleShort[kSeedScaleCount] = { "m pent", "M pent", "Minor", "Major",
                                                   "Dorian", "Phryg",  "Whole", "Chrom" };

int clampInt(int v, int low, int high)
{
    return v < low ? low : (v > high ? high : v);
}
} // namespace

void SeedPage::init(Project* project, FileSystem* fs, uint8_t* work)
{
    project_ = project;
    fs_ = fs;
    slice_ = reinterpret_cast<int16_t*>(work);
}

// The bar an idea is made to: the one the loops are on, or with none yet, the tempo's.
uint32_t SeedPage::bar(Ui& ui) const
{
    const uint32_t running = ui.engine->view().barFrames.load();
    if (running != 0)
        return running;
    const int tempo = ui.globals[kTempo] < 40 ? 120 : ui.globals[kTempo];
    return (uint32_t)(kSampleRate * 240.0f / (float)tempo + 0.5f);
}

void SeedPage::restart(Ui& ui)
{
    barFrames_ = bar(ui);
    synth_.begin(settings_, barFrames_);
    if (ui.engine->previewPlaying())
        ui.engine->previewStop();
    playing_ = true;
    held_ = false;
    pending_ = false;
}

void SeedPage::changed(Ui& ui)
{
    pending_ = true;
    pendingMs_ = ui.nowMs;
    armed_ = false;
}

void SeedPage::another(Ui& ui)
{
    // Nothing here needs to be random in any strict sense: only not the number from last
    // time. The clock at the moment of the press is as good as dice.
    Timer* timer = ui.platform != nullptr ? ui.platform->getTimer() : nullptr;
    stir_ =
      stir_ * 1664525u + 1013904223u + ui.nowMs * 7919u + (timer != nullptr ? timer->micros() : 0);
    const uint16_t was = settings_.idea;
    settings_.idea = (uint16_t)(1 + (stir_ >> 8) % 9999);
    if (settings_.idea == was)
        settings_.idea = (uint16_t)(was % 9999 + 1);
}

void SeedPage::enter(Ui& ui)
{
    if (state_ != kPlaying)
        return; // back on the page while a Keep is still going through
    if (stir_ == 0)
        another(ui);
    armed_ = false;
    restart(ui);
}

void SeedPage::leave(Ui& ui)
{
    if (state_ != kPlaying)
        return;
    playing_ = false;
    pending_ = false;
    if (ui.engine->previewPlaying())
        ui.engine->previewStop();
}

void SeedPage::fail(Ui& ui, const char* why)
{
    if (out_ != nullptr)
        fs_->closeFile(out_);
    out_ = nullptr;
    state_ = kPlaying;
    ui.say(why);
}

bool SeedPage::keep(Ui& ui)
{
    if (!fs_->isSdCardInserted())
    {
        ui.say("No SD card: an idea is kept as a file");
        return true;
    }
    if (project_->busy())
    {
        ui.say("The card is busy: try again in a moment");
        return true;
    }
    // A loop that's there is only replaced on a second press.
    if (ui.engine->track(ui.track).length.load() != 0 && !(armed_ && ui.nowMs - armedMs_ < 2500))
    {
        static char text[64];
        snprintf(text, sizeof(text), "Loop %d has a loop. Keep again replaces it", ui.track + 1);
        ui.say(text);
        armed_ = true;
        armedMs_ = ui.nowMs;
        return true;
    }
    armed_ = false;
    playing_ = false;
    pending_ = false;
    if (ui.engine->previewPlaying())
        ui.engine->previewStop();
    barFrames_ = bar(ui);
    synth_.begin(settings_, barFrames_);
    done_ = 0;
    state_ = kRunIn;
    return true;
}

void SeedPage::update(Ui& ui)
{
    const uint32_t total = synth_.totalFrames();
    switch (state_)
    {
        case kPlaying:
            if (pending_ && ui.nowMs - pendingMs_ >= kStillMs)
                restart(ui);
            if (!playing_)
                return;
            // A few slices a pass: enough to stay ahead of the output without holding up
            // the screen. A slice the preview has no room for waits, made, for the next
            // pass: making it again would skip the idea on by that much.
            for (int n = 0; n < 4; n++)
            {
                if (!held_)
                {
                    synth_.render(slice_, kSliceFrames);
                    held_ = true;
                }
                if (ui.engine->previewRoom() < kSliceFrames ||
                    ui.engine->previewWrite(slice_, kSliceFrames) != kSliceFrames)
                    break;
                held_ = false;
            }
            return;
        case kRunIn:
            // Once round with nobody listening. What's still ringing at the end of that is
            // what the loop that gets written starts with, which is why it closes.
            for (int n = 0; n < 8 && done_ < total; n++)
            {
                const uint32_t count = total - done_ < kSliceFrames ? total - done_ : kSliceFrames;
                synth_.render(slice_, count);
                done_ += count;
            }
            if (done_ >= total)
            {
                fs_->mkdir(0, "/Loopsie");
                fs_->mkdir(0, kFolder);
                // The number alone names the first one kept. The same idea kept again,
                // with another kit or leaning another way, is a different loop and gets
                // the next free name: nothing already on the card is written over.
                snprintf(
                  path_, sizeof(path_), "%s/Idea %04u.wav", kFolder, (unsigned)settings_.idea);
                for (int again = 2; again < 100 && fs_->exists(path_); again++)
                    snprintf(path_,
                             sizeof(path_),
                             "%s/Idea %04u %d.wav",
                             kFolder,
                             (unsigned)settings_.idea,
                             again);
                auto [ok, handle] = fs_->openFile(path_, FileSystem::kWriteCreateNew);
                if (!ok || handle == nullptr)
                {
                    fail(ui, "Can't write to the card");
                    return;
                }
                out_ = handle;
                const uint32_t bytes = total * 4;
                alignas(4) uint8_t h[44];
                const auto put32 = [&h](int at, uint32_t v) { memcpy(h + at, &v, 4); };
                const auto put16 = [&h](int at, uint16_t v) { memcpy(h + at, &v, 2); };
                memcpy(h, "RIFF", 4);
                put32(4, 36 + bytes);
                memcpy(h + 8, "WAVEfmt ", 8);
                put32(16, 16);
                put16(20, 1);
                put16(22, 2);
                put32(24, 44100);
                put32(28, 44100 * 4);
                put16(32, 4);
                put16(34, 16);
                memcpy(h + 36, "data", 4);
                put32(40, bytes);
                fs_->writeFile(h, 44, out_);
                done_ = 0;
                state_ = kWriting;
            }
            return;
        case kWriting:
            for (int n = 0; n < 4 && done_ < total; n++)
            {
                const uint32_t count = total - done_ < kSliceFrames ? total - done_ : kSliceFrames;
                synth_.render(slice_, count);
                if (fs_->writeFile(slice_, count * 4, out_) != (int32_t)(count * 4))
                {
                    fail(ui, "The card is full, or was taken out");
                    return;
                }
                done_ += count;
            }
            if (done_ >= total)
            {
                fs_->closeFile(out_);
                out_ = nullptr;
                state_ = kLoading;
            }
            return;
        case kLoading:
            if (project_->busy())
                return;
            state_ = kPlaying;
            // Made to the bar, so it's told the bar: nothing for the engine to guess at.
            if (project_->importSample(path_, ui.track, true, barFrames_))
            {
                static char text[64];
                snprintf(
                  text, sizeof(text), "Idea %u is loop %d", (unsigned)settings_.idea, ui.track + 1);
                ui.say(text);
                ui.go = Ui::kGoHome;
            }
            else
            {
                ui.say("Kept on the card, but it wouldn't load");
            }
            return;
    }
}

bool SeedPage::key(Ui& ui, int index, bool down)
{
    if (!down)
        return true;
    if (state_ != kPlaying)
    {
        ui.say("Keeping the idea: a moment");
        return true;
    }
    if (page_ == 1 && index < kIdea)
    {
        // A voice's key pressed again leaves that voice out, and again brings it back.
        if (index <= kVoice4 && dial_ == index)
        {
            settings_.mute = (uint8_t)(settings_.mute ^ 1 << index);
            changed(ui);
        }
        dial_ = (uint8_t)index;
        return true;
    }
    switch (index)
    {
        case kKit:
            // Kit and synth share a key the same way as scale and root, below.
            onSynth_ = dial_ == kKit ? !onSynth_ : false;
            break;
        case kScale:
            // Scale and root share a key, there being eight keys and nine things to set:
            // a second press moves the encoder from one to the other.
            root_ = dial_ == kScale ? !root_ : false;
            break;
        case kInto:
            // A second press steps on to the next loop, as on the sample browser.
            if (dial_ == kInto)
                ui.track = (ui.track + 1) % ui.trackCount();
            armed_ = false;
            break;
        case kIdea:
            another(ui);
            armed_ = false;
            restart(ui);
            break;
        case kKeep: return keep(ui);
        default: break;
    }
    dial_ = (uint8_t)index;
    return true;
}

// Left and Right are the two pages of keys.
bool SeedPage::button(Ui& ui, Button button, bool down)
{
    if (button != kBtnLeft && button != kBtnRight)
        return false;
    if (down && state_ == kPlaying)
    {
        const uint8_t to = button == kBtnRight ? 1 : 0;
        if (to != page_)
            dial_ = kIdea; // on both pages, so the encoder is never on a key that's gone
        page_ = to;
        armed_ = false;
    }
    (void)ui;
    return true;
}

bool SeedPage::encoder(Ui& ui, int delta)
{
    if (state_ != kPlaying)
        return true;
    if (page_ == 1 && dial_ < kIdea)
    {
        if (dial_ <= kVoice4)
        {
            // Another part for this voice, the rest of the idea left alone. Take 0 is the
            // one the idea came with, and turning back gets to it.
            settings_.take[dial_] = (uint8_t)clampInt(settings_.take[dial_] + delta, 0, 99);
            settings_.mute = (uint8_t)(settings_.mute & ~(1 << dial_));
        }
        else if (dial_ == kSwing)
            settings_.swing = (uint8_t)clampInt(settings_.swing + delta, 50, 75);
        else if (dial_ == kGrid)
            settings_.grid = delta > 0 ? 1 : 0;
        else
            return false;
        changed(ui);
        return true;
    }
    switch (dial_)
    {
        case kLean: settings_.lean = (uint8_t)clampInt(settings_.lean + delta, 0, 100); break;
        case kDensity:
            settings_.density = (uint8_t)clampInt(settings_.density + delta, 0, 100);
            break;
        case kKit:
            if (onSynth_)
                settings_.synth =
                  (uint8_t)clampInt(settings_.synth + (delta > 0 ? 1 : -1), 0, kSeedSynthCount - 1);
            else
                settings_.kit =
                  (uint8_t)clampInt(settings_.kit + (delta > 0 ? 1 : -1), 0, kSeedKitCount - 1);
            break;
        case kScale:
            if (root_)
                settings_.root = (uint8_t)clampInt(settings_.root + delta, 0, 11);
            else
                settings_.scale =
                  (uint8_t)clampInt(settings_.scale + delta, 0, kSeedScaleCount - 1);
            break;
        case kBars:
        {
            int at = settings_.bars == 1 ? 0 : (settings_.bars == 2 ? 1 : 2);
            at = clampInt(at + (delta > 0 ? 1 : -1), 0, 2);
            settings_.bars = kBarChoices[at];
            break;
        }
        case kInto:
            ui.track = clampInt(ui.track + (delta > 0 ? 1 : -1), 0, ui.trackCount() - 1);
            armed_ = false;
            return true;
        case kIdea:
        {
            // Turning goes to the idea next door and back again: the one that went past
            // two turns ago is two turns behind.
            int idea = (int)settings_.idea + delta;
            while (idea < 1)
                idea += 9999;
            while (idea > 9999)
                idea -= 9999;
            settings_.idea = (uint16_t)idea;
            break;
        }
        default: return false;
    }
    changed(ui);
    return true;
}

void SeedPage::draw(Ui& ui)
{
    Gfx& g = *ui.gfx;
    char text[64];
    snprintf(text, sizeof(text), "Idea %u", (unsigned)settings_.idea);
    g.colour(colour::kWhite);
    g.text(kFontBold17, 24, 42, text);
    // Two pages of keys, marked the way an effect's two pages are.
    const int dots = 24 + g.textWidth(kFontBold17, text) + 12;
    for (int dot = 0; dot < 2; dot++)
    {
        g.colour(page_ == dot ? colour::kWhite : colour::kMid);
        g.rect(dots + dot * 9, 50, 5, 5);
    }
    g.colour(colour::kLabel);
    g.text(kFontRegular12, dots + 26, 46, page_ == 0 ? "Right: voices, swing" : "Left: the idea");
    const uint32_t bar = barFrames_ != 0 ? barFrames_ : this->bar(ui);
    snprintf(text,
             sizeof(text),
             "%d bar%s at %u bpm",
             settings_.bars,
             settings_.bars == 1 ? "" : "s",
             (unsigned)((kSampleRate * 240.0f) / (float)bar + 0.5f));
    g.colour(colour::kLabel);
    g.text(kFontRegular14, kPicLeft + kPicWidth, 46, text, kRight);

    // The idea, drawn from the same question the sound is made from: what each voice does
    // on each step. Notes above, by pitch; the four drums below, a row each.
    const int steps = settings_.bars * SeedSynth::stepsPerBar(settings_);
    const int beats = settings_.bars * 4;
    // The late sixteenth of a swung pair is drawn late, by as much as it sounds.
    const bool swung = settings_.swing > 50 && settings_.grid == 0;
    // With a voice's key under the encoder, that voice is the one drawn bright.
    const int solo = page_ == 1 && dial_ <= kVoice4 ? (int)dial_ : -1;
    g.colour(colour::kPanel);
    g.rect(kPicLeft, kNotesTop, kPicWidth, kNotesHeight);
    g.rect(kPicLeft, kDrumsTop, kPicWidth, kDrumRow * 4);
    g.colour(colour::kDim);
    for (int beat = 0; beat <= beats; beat++)
    {
        const int x = kPicLeft + beat * kPicWidth / beats;
        if (beat % 4 == 0)
            g.rect(x, kNotesTop, 1, kDrumsTop + kDrumRow * 4 - kNotesTop);
        else
            g.rect(x, kDrumsTop + kDrumRow * 4 - 4, 1, 4);
    }
    g.colour(colour::kLabel);
    g.text(kFontRegular12, 24, kNotesTop + 2, kSeedSynthNames[settings_.synth % kSeedSynthCount]);
    // (The kit's own names for its four drums, the kick at the bottom.)
    for (int row = 0; row < 4; row++)
        g.text(kFontRegular12,
               24,
               kDrumsTop + row * kDrumRow + 1,
               kSeedDrumNames[settings_.kit % kSeedKitCount][3 - row]);
    for (int step = 0; step < steps; step++)
    {
        const int cell = kPicWidth / steps;
        const int x = kPicLeft + step * kPicWidth / steps +
                      (swung && step % 2 == 1 ? cell * 2 * (settings_.swing - 50) / 100 : 0);
        for (int lane = 0; lane < SeedSynth::kLanes; lane++)
        {
            const SeedSynth::Hit h = SeedSynth::hit(settings_, lane, step);
            if (!h.on)
                continue;
            // A burst is that many marks side by side in the step.
            const int each = cell / h.repeats;
            const int wide = each > 3 ? each - 2 : (each > 1 ? each - 1 : 1);
            int y, tall;
            if (h.tone)
            {
                y = kNotesTop + kNotesHeight - 6 - (int)h.note * (kNotesHeight - 8) / kTopNote;
                tall = 5;
                g.colour(solo >= 0 && lane != solo
                           ? colour::kMid
                           : (h.level > 180 ? colour::kWhite : colour::kText));
            }
            else
            {
                y = kDrumsTop + (3 - (int)h.drum) * kDrumRow + 3;
                tall = kDrumRow - 6;
                g.colour(solo >= 0 && lane != solo ? colour::kMid : colour::kAmber);
            }
            for (int r = 0; r < h.repeats; r++)
                g.rect(x + 1 + r * each, y, wide, tall);
        }
    }

    // Which dial the encoder is on: a line over its key, in the red the Tracker frames what
    // the encoder turns with.
    if (dial_ < kKeep && state_ == kPlaying)
    {
        g.colour(colour::kFrame);
        g.rect(dial_ * 100 + 4, 420, 92, 2);
    }

    const int below = kDrumsTop + kDrumRow * 4 + 14;
    if (state_ == kPlaying)
    {
        if (playing_ && !pending_)
        {
            // Where it's playing: what's been made, less what's still waiting to be heard.
            const uint32_t total = synth_.totalFrames();
            const uint32_t waiting =
              Engine::kPreviewFrames - ui.engine->previewRoom() + (held_ ? kSliceFrames : 0);
            const uint32_t at =
              total != 0 ? (synth_.position() + total - waiting % total) % total : 0;
            g.colour(colour::kWhite);
            g.rect(kPicLeft + (int)((uint64_t)at * kPicWidth / (total ? total : 1)),
                   kNotesTop - 4,
                   2,
                   kDrumsTop + kDrumRow * 4 - kNotesTop + 8);
        }
        const bool full = ui.engine->track(ui.track).length.load() != 0;
        snprintf(text,
                 sizeof(text),
                 full ? "Keep replaces what's in loop %d" : "Keep puts it in loop %d",
                 ui.track + 1);
        g.colour(full ? colour::kAmber : colour::kLabel);
        g.text(kFontRegular14, kPicLeft, below, text);
        g.colour(colour::kLabel);
        g.text(kFontRegular14,
               kPicLeft + kPicWidth,
               below,
               page_ == 0 ? "Idea: another. Turn it: the one next door"
                          : "Voice: turn for another take. Again: leave it out",
               kRight);
    }
    else
    {
        const uint32_t total = synth_.totalFrames();
        // The run-in is the first half of the bar, the writing the second.
        const uint32_t done =
          state_ == kRunIn ? done_ / 2 : (state_ == kWriting ? total / 2 + done_ / 2 : total);
        g.colour(colour::kDim);
        g.rect(kPicLeft, below + 6, kPicWidth, 6);
        g.colour(colour::kWhite);
        g.rect(kPicLeft, below + 6, total != 0 ? (int)((uint64_t)done * kPicWidth / total) : 0, 6);
        g.colour(colour::kLabel);
        g.text(kFontRegular12, 24, below + 2, "Keeping");
    }
}

void SeedPage::labels(Ui& ui, char text[8][14], bool lit[8])
{
    if (page_ == 1)
    {
        for (int v = 0; v <= kVoice4; v++)
            snprintf(text[v], 14, "Voice %d", v + 1);
        copyLabel(text[kSwing], "Swing");
        copyLabel(text[kGrid], "Grid");
    }
    else
    {
        copyLabel(text[kLean], "Lean");
        copyLabel(text[kDensity], "Density");
        copyLabel(text[kKit], onSynth_ ? "Synth" : "Kit");
        copyLabel(text[kScale], root_ ? "Root" : "Scale");
        copyLabel(text[kBars], "Length");
        copyLabel(text[kInto], "Into");
    }
    copyLabel(text[kIdea], "Idea");
    copyLabel(text[kKeep], armed_ && ui.nowMs - armedMs_ < 2500 ? "Sure?" : "Keep");
    if (dial_ < kKeep)
        lit[dial_] = true;
}

bool SeedPage::values(Ui& ui, char value[8][14])
{
    snprintf(value[kIdea], 14, "%u", (unsigned)settings_.idea);
    copyLabel(value[kKeep], state_ == kPlaying ? "" : "...");
    if (page_ == 1)
    {
        for (int v = 0; v <= kVoice4; v++)
        {
            if ((settings_.mute & 1 << v) != 0)
                copyLabel(value[v], "Left out");
            else if (settings_.take[v] == 0)
                copyLabel(value[v], "Its own");
            else
                snprintf(value[v], 14, "Take %d", settings_.take[v]);
        }
        if (settings_.grid != 0)
            copyLabel(value[kSwing], "-");
        else if (settings_.swing <= 50)
            copyLabel(value[kSwing], "Straight");
        else
            snprintf(value[kSwing], 14, "%d%%", settings_.swing);
        copyLabel(value[kGrid], settings_.grid != 0 ? "Triplets" : "16ths");
        return true;
    }
    if (settings_.lean == 0)
        copyLabel(value[kLean], "Drums");
    else if (settings_.lean == 100)
        copyLabel(value[kLean], "Synth");
    else
        snprintf(value[kLean], 14, "%d%% synth", settings_.lean);
    snprintf(value[kDensity], 14, "%d", settings_.density);
    copyLabel(value[kKit],
              onSynth_ ? kSeedSynthNames[settings_.synth % kSeedSynthCount]
                       : kSeedKitNames[settings_.kit % kSeedKitCount]);
    snprintf(value[kScale],
             14,
             "%s %s",
             kRoots[settings_.root % 12],
             kScaleShort[settings_.scale % kSeedScaleCount]);
    snprintf(value[kBars], 14, "%d bar%s", settings_.bars, settings_.bars == 1 ? "" : "s");
    snprintf(value[kInto], 14, "Loop %d", (ui.track & 3) + 1);
    return true;
}

void SeedPage::leds(Ui& ui, uint8_t level[kTracks][8])
{
    loopLeds(ui, level);
}

} // namespace looper
