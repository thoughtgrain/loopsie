// Generate: a loop to start from, made by the Tracker.
//
// Sample Load twice. It plays a short loop of bleeps and blips made from a number (SeedSynth),
// round and round, while the dials change what kind of loop it is. Nothing is put in a loop
// until Keep is pressed: turn to another idea, or back to one that went past, as often as it
// takes. Keep writes what's playing to /Loopsie/Generated as a WAV and loads it into the chosen
// loop, the way the sample browser loads any other file.
#ifndef LOOPER_SEED_PAGE_H_
#define LOOPER_SEED_PAGE_H_

#include "Project.h"
#include "Ui.h"
#include "seed/SeedSynth.h"

class FileSystem;

namespace looper
{
class SeedPage final : public Page
{
  public:
    static constexpr uint32_t kSliceFrames = 1024;
    static constexpr uint32_t kWorkBytes = kSliceFrames * 4;

    // `work` is kWorkBytes, 4-byte aligned (the card is much slower into anything else), and
    // stays valid.
    void init(Project* project, FileSystem* fs, uint8_t* work);
    // Main loop, every pass: keeps the preview fed, and carries a Keep through.
    void update(Ui&);
    bool busy() const { return state_ != kPlaying; }

    const char* title() const override { return "Generate"; }
    void enter(Ui&) override;
    void leave(Ui&) override;
    bool key(Ui&, int index, bool down) override;
    bool button(Ui&, Button, bool down) override;
    bool encoder(Ui&, int delta) override;
    void draw(Ui&) override;
    void labels(Ui&, char text[8][14], bool lit[8]) override;
    bool values(Ui&, char value[8][14]) override;
    void leds(Ui&, uint8_t level[kTracks][8]) override;

  private:
    enum State : uint8_t
    {
        kPlaying, // the idea goes round in the preview
        kRunIn,   // Keep: once round unheard, so the loop that's written starts with its tails
        kWriting, // the loop, to the card
        kLoading  // into its loop
    };
    enum Dial : uint8_t
    {
        kLean,
        kDensity,
        kKit,
        kScale, // and the root: a second press of the key puts the encoder on that
        kBars,
        kInto,
        kIdea,
        kKeep
    };
    // The second page of keys, Left and Right between them: the four voices one at a time,
    // and how the steps fall. Idea and Keep are on both.
    enum More : uint8_t
    {
        kVoice1,
        kVoice4 = 3,
        kSwing,
        kGrid
    };

    uint32_t bar(Ui&) const;
    void restart(Ui&); // the idea from its top, as it's now set
    void changed(Ui&); // a dial moved: restart once it's been still a moment
    void another(Ui&); // a number nobody chose
    bool keep(Ui&);
    void fail(Ui&, const char* why);

    Project* project_ = nullptr;
    FileSystem* fs_ = nullptr;
    int16_t* slice_ = nullptr;
    SeedSynth synth_;
    SeedSettings settings_;
    State state_ = kPlaying;
    uint8_t dial_ = kIdea;
    uint8_t page_ = 0;
    bool playing_ = false;
    bool held_ = false;    // a slice the preview had no room for yet
    bool pending_ = false; // a dial has moved since the idea was last started
    bool onSynth_ = false; // the Kit key's encoder is on the synth
    bool root_ = false;    // the Scale key's encoder is on the root
    bool armed_ = false;   // asked once to replace a loop
    uint32_t pendingMs_ = 0, armedMs_ = 0;
    uint32_t barFrames_ = 0;
    uint32_t done_ = 0; // frames, of the pass a Keep is on
    uint32_t stir_ = 0; // where the numbers nobody chose come from
    void* out_ = nullptr;
    char path_[48] = "";
};

} // namespace looper

#endif
