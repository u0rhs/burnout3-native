// usprogram_recipe.h -- the types of a generated recipe (gen/usprogram/*.h, tools/native/pal_recipe.py): how the US
// program's image is made from a European program (include/b3asset/usprogram.h). Addresses and operations only.
#ifndef B3ASSET_USPROGRAM_RECIPE_H
#define B3ASSET_USPROGRAM_RECIPE_H

#include <cstdint>

namespace b3asset::usprogram {

// The European program a recipe reads: its name on the disc, size and FNV-1a 64 (the retail file, nothing else).
// `links`: the FNV-1a 64 of only the words the recipe reads as pointers and string ids (usprogram.h links_fnv), which a
// fan translation keeps: a program of this size with these links is the retail one with other text. 0: not known, only
// the retail file is taken.
struct Input {
    const char* name;
    std::uint32_t size;
    std::uint64_t fnv;
    std::uint64_t links = 0;
};

// A run of US words (word indexes in the load segment, from 0x100000): word us + k is made from the PAL segment's word
// pal + k, k < n: kind 0 as it is, 1 through the address map (a pointer), 2 plus delta (a string id the PAL program
// counts one further: -1, or -0x10000 for the upper half)
struct Run {
    std::uint32_t us, pal, n;
    std::uint8_t kind;
    std::int32_t delta;
};

// The PAL -> US address map: PAL addresses [pal, pal + bytes) are US addresses [us, us + bytes)
struct Seg {
    std::uint32_t pal, us, bytes;
};

}  // namespace b3asset::usprogram

#endif
