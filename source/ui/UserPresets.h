// Effect presets of your own: eight a kind of effect, kept in one text file on the card.
#pragma once

#include "../engine/Params.h"

class FileSystem;

namespace looper
{
struct UserPreset
{
    static constexpr int kName = 8, kKnobs = 12;
    char name[kName + 1];
    uint8_t used;
    uint8_t count;
    uint8_t param[kKnobs], value[kKnobs];
};

// A chain: a loop's whole effect setup, to put on another loop or in another project. Both
// slots, what's in them, every knob those two effects own, and the Source (which is what
// makes an empty loop an effect lane).
struct ChainPreset
{
    static constexpr int kName = 8, kKnobs = 32;
    char name[kName + 1];
    uint8_t used;
    uint8_t count;
    uint8_t param[kKnobs], value[kKnobs];
};

// /Loopsie/presets.txt, read once at start and written whole whenever a preset changes. It's
// a line a preset and a line a knob, so it can be edited or shared as text:
//   u <effect> <slot> <name>
//   v <effect> <slot> <knob> <value>
// and the same for a chain, with a 0 where the effect would be (which is what makes a
// build from before chains skip the lines, not misread them):
//   c 0 <slot> <name>
//   k 0 <slot> <knob> <value>
// Only the main loop comes here: it's card access.
class UserPresets
{
  public:
    static constexpr int kSlots = 8;
    // The table lives in the loop memory, not the Tracker's own: it grows with every kind of
    // effect (280 bytes each), and the Tracker's 256 KB is the scarce kind.
    static constexpr uint32_t kBytes =
      kFxKindCount * kSlots * sizeof(UserPreset) + kSlots * sizeof(ChainPreset);
    void init(FileSystem* fs, uint8_t* memory)
    {
        fs_ = fs;
        slot_ = reinterpret_cast<UserPreset(*)[kSlots]>(memory);
        chain_ =
          reinterpret_cast<ChainPreset*>(memory + kFxKindCount * kSlots * sizeof(UserPreset));
    }
    ChainPreset& chain(int slot) { return chain_[slot % kSlots]; }
    void load();
    bool save();
    UserPreset& at(int kind, int slot) { return slot_[kind % kFxKindCount][slot % kSlots]; }

  private:
    FileSystem* fs_ = nullptr;
    UserPreset (*slot_)[kSlots] = nullptr; // [kFxKindCount][kSlots]
    ChainPreset* chain_ = nullptr;         // [kSlots]
};
} // namespace looper
