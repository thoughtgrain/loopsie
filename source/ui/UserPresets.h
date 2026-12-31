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

// /Loopsie/presets.txt, read once at start and written whole whenever a preset changes. It's
// a line a preset and a line a knob, so it can be edited or shared as text:
//   u <effect> <slot> <name>
//   v <effect> <slot> <knob> <value>
// Only the main loop comes here: it's card access.
class UserPresets
{
  public:
    static constexpr int kSlots = 8;
    // The table lives in the loop memory, not the Tracker's own: it grows with every kind of
    // effect (280 bytes each), and the Tracker's 256 KB is the scarce kind.
    static constexpr uint32_t kBytes = kFxKindCount * kSlots * sizeof(UserPreset);
    void init(FileSystem* fs, uint8_t* memory)
    {
        fs_ = fs;
        slot_ = reinterpret_cast<UserPreset(*)[kSlots]>(memory);
    }
    void load();
    bool save();
    UserPreset& at(int kind, int slot) { return slot_[kind % kFxKindCount][slot % kSlots]; }

  private:
    FileSystem* fs_ = nullptr;
    UserPreset (*slot_)[kSlots] = nullptr; // [kFxKindCount][kSlots]
};
} // namespace looper
