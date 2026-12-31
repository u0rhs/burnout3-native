// usprogram.h -- the game program the port runs: the US disc's SLUS_210.50, or the same image made from a European
// disc's program (eudisc, 1.6.0: players who own only a European disc).
//
// The port's code is the US program's, generated from the decomp; it reads the US program's data (tables, strings,
// vtables) at the US addresses, so native_play loads that program's image into the game's RAM. A European disc
// (SLES-52584 En/Es/Nl/Sv, SLES-52585 Fr/De/It) has its own program instead, SLES_525.84 / SLES_525.85: a later build
// of the same game, its data at shifted addresses. This header makes the US image from it:
//   - a generated recipe per European program (gen/usprogram/sles5258x.h, tools/native/pal_recipe.py): runs of "the US
//     word is that PAL word", "... that PAL word through the PAL->US address map" (a pointer) and "... that PAL word
//     minus 1" (a string id: the European programs count the game's strings one further from 2871 on, where their
//     tables have one string more), and the address map. Addresses and operations only: no byte of either program;
//   - kUsOnlyWords: the few words no operation makes because the US program has its own value there (decided
//     2026-12-20: these are written here, each named; nothing else of the US program is in the port);
//   - the code: zero. The release build has no interpreter, so the program's code is never executed, and nothing reads
//     it (proved by a run with the code poisoned: the golden stays byte-identical); switch jump tables likewise.
// The result is checked against the recipe's FNV-1a 64 of the image (made where both programs are at hand and checked
// there word by word against the US program in every word outside the code: pal_recipe.py), so a different
// European program, or a damaged one, is refused instead of run.
//
// A fan-translated disc's program has other text in it, so neither whole-file FNV can match. It is taken when it has the
// retail size and every pointer and string id the recipe reads is the retail one's (Input::links): the text differs, the
// layout the recipe relies on does not. Its made image has the translated text, so there is no FNV to check it against.
//
// Header-only on discfs.h, so every program that reads the disc's program (native_play, the launcher, the viewers,
// native_boot) gets it without another object.
#ifndef B3ASSET_USPROGRAM_H
#define B3ASSET_USPROGRAM_H

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "b3asset/discfs.h"
#include "b3asset/disc_release.h"   // kUsName, release_of, program_on
#include "b3asset/jp_program.h"   // jpdisc: where the Japanese program keeps its fonts
#include "b3asset/usprogram_recipe.h"
#include "b3port/game_program.h"   // the US program and its known variants (ghvariant)
#include "../../gen/usprogram/sles52584.h"
#include "../../gen/usprogram/sles52585.h"
#include "../../gen/usprogram/slka25206.h"
#include "../../gen/usprogram/slpm65719.h"
#include "../../gen/usprogram/code_ranges.h"

namespace b3asset::usprogram {

// The retail US program [C SLUS_210.50: 4,073,816 bytes; its one PT_LOAD: file offset 0x100, 0x3E2680 bytes at
// 0x100000, 0x1DCEA00 in memory (the .bss after it), entry 0x100008]
inline constexpr std::uint64_t kUsSize = 4073816;
inline constexpr std::uint64_t kUsFnv = 0x790a7666929b62eaull;
inline constexpr std::uint32_t kVaddr = 0x100000, kFileBytes = 0x3E2680, kMemBytes = 0x1DCEA00, kEntry = 0x100008;

// The words of the US program no operation makes from a European one: {US address, the US word} (little endian; the
// text in the comments). Named one by one (2026-12-20). pal_recipe.py checks each against the US program and
// that no other word is needed.
struct Word {
    std::uint32_t at, value;
};
inline constexpr Word kUsOnlyWords[] = {
    // the US text tables' names, "Data/GlobalUs.bin" / "Data/HeadUs.bin" (the European programs name their languages'),
    // and the pointers to them in the language table [C func_00133190]
    {0x004B5B98, 0x556C6162}, {0x004B5B9C, 0x69622E73},   // "balU" "s.bi"
    {0x004B5BA8, 0x004B5B90},                             // -> "Data/GlobalUs.bin"
    {0x004B5C18, 0x2E735564}, {0x004B5C1C, 0x006E6962},   // "dUs." "bin"
    {0x004B5C20, 0x004B5C10},                             // -> "Data/HeadUs.bin"
    // the US string table's check string (its last string, id 4005), {696544B6-9CC9-46B6-BA03-7D504B677B28}: twice
    // [C func_00133190, func_00437060: CB3Strings::Prepare(..., 0xFA5)]
    {0x004B5C80, 0x3639367B}, {0x004B5C84, 0x42343435}, {0x004B5C88, 0x43392D36}, {0x004B5C8C, 0x342D3943},
    {0x004B5C90, 0x2D364236}, {0x004B5C94, 0x33304142}, {0x004B5C98, 0x3544372D}, {0x004B5C9C, 0x36423430},
    {0x004B5CA0, 0x32423737}, {0x004B5CA4, 0x00007D38},
    {0x004D1BB0, 0x3639367B}, {0x004D1BB4, 0x42343435}, {0x004D1BB8, 0x43392D36}, {0x004D1BBC, 0x342D3943},
    {0x004D1BC0, 0x2D364236}, {0x004D1BC4, 0x33304142}, {0x004D1BC8, 0x3544372D}, {0x004D1BCC, 0x36423430},
    {0x004D1BD0, 0x32423737}, {0x004D1BD4, 0x00007D38},
    // the loading screen's word, UTF-16 "LOADING" (the Fr/De/It program has its languages') [C func_0019DD00]
    {0x004B72E0, 0x004F004C}, {0x004B72E4, 0x00440041}, {0x004B72E8, 0x004E0049}, {0x004B72EC, 0x00000047},
    // the program's own path for the NFS demo's "exe=" argument, "SLUS_210.50;" [C func_001D3D70]
    {0x004B7F3C, 0x53554C53}, {0x004B7F40, 0x3031325F}, {0x004B7F44, 0x3B30352E},
    // the memory card space line's "60KB" (the European "64KB")
    {0x004B9EF4, 0x424B3036},
    // the network SKU names, "VID_US " / "VIDUSRUN " [C func_0026C190, func_0026C480]
    {0x004BCA54, 0x00205355}, {0x004BCA58, 0x55444956}, {0x004BCA5C, 0x4E555253},
    // and the 8-byte value beside them [C func_0026C0A0: memcpy of D_004E19F0]
    {0x004E19F0, 0x5E710C60}, {0x004E19F4, 0x9629BB29},
    // a format, "%.1f" (the European programs dropped it) [C func_00364300], and six pointers to the name after it
    // ("fxspark", 0x4C7708)
    {0x004C7700, 0x66312E25},
    {0x004C7778, 0x004C7708}, {0x004C77F4, 0x004C7708}, {0x004C7870, 0x004C7708}, {0x004C78EC, 0x004C7708},
    {0x004C7968, 0x004C7708}, {0x004C79E4, 0x004C7708},
    // the save directory, "BASLUS-21050" (as save_formats.h kGameSaveDirectory), and a pointer to it
    {0x004CEB30, 0x4C534142}, {0x004CEB34, 0x322D5355}, {0x004CEB38, 0x30353031},
    {0x004E1F20, 0x004CEB30},
    // two language codes, "ja" / "ko" (the European "jp" / "kr")
    {0x004D37D0, 0x616A0074}, {0x004D37D4, 0x006F6B00},
    // vtable slots: the US addresses of two functions [C 0x3799E0, 0x379990] and of one more [C 0x4376F0]
    {0x004DE918, 0x003799E0}, {0x004DE91C, 0x00379990}, {0x004E01D8, 0x004376F0},
    // a float, 0.9 (the En/Es/Nl/Sv program's differs)
    {0x004E0B74, 0x3F666666},
    // the loading screen's two rules' heights, 205.0 and 260.0 [C func_0019DD00: D_004E157C / D_004E1580]
    {0x004E157C, 0x434D0000}, {0x004E1580, 0x43820000},
    // krdisc (the Korean SLKA_252.06, the English game): the words its program has otherwise.
    // The NFS Underground demo's path, "cdrom0:\NFSUNDER\NFSUNDER.ELF;1", its "exe=" and "language=%d" arguments (the
    // Korean disc has no demo) [C func_001D3D70]
    {0x004B7F18, 0x5553464E}, {0x004B7F1C, 0x5245444E}, {0x004B7F20, 0x53464E5C}, {0x004B7F24, 0x45444E55},   // "NFSU" "NDER" "\NFS" "UNDE"
    {0x004B7F28, 0x4C452E52}, {0x004B7F2C, 0x00313B46}, {0x004B7F30, 0x3D657865},                             // "R.EL" "F;1" "exe="
    {0x004B7F58, 0x676E616C}, {0x004B7F5C, 0x65676175}, {0x004B7F60, 0x0064253D},                             // "lang" "uage" "=%d"
    // the network setup program's names, "NETGUI\NTGUI_EU.ELF;1" / "NETGUI\NTGUI_UC.ELF;1" (the Korean "_KO.")
    {0x004BCE34, 0x2E55455F}, {0x004BCE54, 0x2E43555F},
    // a word of the menu input's table after gaeMenubuttons (0x4B9C08: 1, 1, 1, 3, 1, 0 in the US program) [C the decomp's
    // B3MenuInput unit (0x21A5F0) .rodata]
    {0x004B9C14, 0x00000003},
    // RenderWare Audio's _paramTypeSetup table (0x49D260): an entry's pointer to its variable, 0x4E2AC8 (.sbss) [C the
    // decomp's rwa unit 0x290B10 .data]
    {0x0049D39C, 0x004E2AC8},
    // vtable slots: the US addresses of functions the Korean build changed [C 0x3ED450, 0x420510, 0x420500, 0x436B10,
    // 0x436B00, 0x469BE0]
    {0x004DFDEC, 0x003ED450}, {0x004DFFD8, 0x00420510}, {0x004DFFDC, 0x00420500}, {0x004E0198, 0x00436B10},
    {0x004E019C, 0x00436B00}, {0x004E060C, 0x00469BE0},
    // jpdisc (the Japanese SLPM_657.19: its .data 0x24500 bytes further on, its .bss laid out otherwise): the words its
    // program has otherwise (the US fonts themselves, 0x488270..0x49A0C8, are display-only: kJpFonts below).
    // sbrk's heap_ptr.39, the US program's end [C libkernl sbrk 0x10C520; platform_malloc.cpp kHeapPtr]
    {0x00484154, 0x01ECEA00},
    // RenderWare Audio's _paramFreeLists (five .bss lists) and twenty _paramTypeSetup entries' .bss pointers (+0x18 of
    // each 0x20-byte entry from 0x49D260) and the last entry's .sbss one [C the decomp's rwa unit 0x290B10 .data]
    {0x0049D230, 0x01E7CE80}, {0x0049D238, 0x01E7CE50}, {0x0049D240, 0x01E7CE20}, {0x0049D248, 0x01E7CDF0}, {0x0049D250, 0x01E7CDC0},
    {0x0049D278, 0x01E7CB60}, {0x0049D298, 0x01E7CB88}, {0x0049D2B8, 0x01E7CBB0}, {0x0049D2D8, 0x01E7CBD8}, {0x0049D2F8, 0x01E7CC00},
    {0x0049D318, 0x01E7CC28}, {0x0049D338, 0x01E7CC50}, {0x0049D358, 0x01E7CC78}, {0x0049D378, 0x01E7CCA0}, {0x0049D398, 0x01E7CCC8},
    {0x0049D3B8, 0x01E7CCF0}, {0x0049D3D8, 0x01E7CD18}, {0x0049D3F8, 0x01E7CD40}, {0x0049D418, 0x01E7CD68}, {0x0049D438, 0x01E7CD90},
    {0x0049D43C, 0x004E2AA0},
    // four words of a character table [C func_004617B0's D_004B06F2 + 0xAF6]
    {0x004B11E8, 0x01010E41}, {0x004B11EC, 0x00000E42}, {0x004B11F0, 0x00000E43}, {0x004B11F4, 0x020B0E44},
    // the fonts' texture names, "GlobalFont" / "HeadFont" / "SmallFont" [C B3GraphicsManager 0x19EE40]
    {0x004B72B8, 0x626F6C47}, {0x004B72BC, 0x6F466C61}, {0x004B72C0, 0x0000746E}, {0x004B72C8, 0x64616548}, {0x004B72CC, 0x746E6F46},
    {0x004B7378, 0x6C616D53}, {0x004B737C, 0x6E6F466C}, {0x004B7380, 0x00000074},
    // the network's address search table: three US function addresses [C func_0022F220: kacSearchIPAddress + 0x14]
    {0x004B9FF4, 0x0022F26C}, {0x004B9FF8, 0x0022F258}, {0x004B9FFC, 0x0022F258},
    // a string's tail, "go" [D_004C8CD0 + 4], and a float, 529.0 [C func_003BE040: D_004CA2A4 + 0x14]
    {0x004C8CD4, 0x00006F67}, {0x004CA2B8, 0x44044000},
    // a table of 33 US __sinit function addresses (0x4DC130 .. 0x4DD580) [D_004DDA04]
    {0x004DDA04, 0x004DC130}, {0x004DDA08, 0x004DC2B0}, {0x004DDA0C, 0x004DC2F0}, {0x004DDA10, 0x004DC330}, {0x004DDA14, 0x004DC3A0},
    {0x004DDA18, 0x004DC3E0}, {0x004DDA1C, 0x004DC450}, {0x004DDA20, 0x004DC4D0}, {0x004DDA24, 0x004DC5D0}, {0x004DDA28, 0x004DC610},
    {0x004DDA2C, 0x004DC690}, {0x004DDA30, 0x004DC6F0}, {0x004DDA34, 0x004DC7F0}, {0x004DDA38, 0x004DC940}, {0x004DDA3C, 0x004DC980},
    {0x004DDA40, 0x004DCB10}, {0x004DDA44, 0x004DCB30}, {0x004DDA48, 0x004DCB70}, {0x004DDA4C, 0x004DCBF0}, {0x004DDA50, 0x004DCC30},
    {0x004DDA54, 0x004DCC60}, {0x004DDA58, 0x004DCD10}, {0x004DDA5C, 0x004DCEA0}, {0x004DDA60, 0x004DCF10}, {0x004DDA64, 0x004DCF30},
    {0x004DDA68, 0x004DCF80}, {0x004DDA6C, 0x004DD070}, {0x004DDA70, 0x004DD140}, {0x004DDA74, 0x004DD270}, {0x004DDA78, 0x004DD360},
    {0x004DDA7C, 0x004DD390}, {0x004DDA80, 0x004DD410}, {0x004DDA84, 0x004DD580},
    // floats the US build has its own: 17.34 [C func_003AB540: D_004E07F0]; the menu headings' layout, 597.4, 421.4,
    // 437.4, FLT_MAX [C B3HeadingComponent 0x319490 / 0x319A90 / 0x319C80 / 0x31A9C0: D_004E085C, D_004E0878,
    // D_004E0BF0]; FLT_MAX [C B3HUDScore 0x1A1CD0, B3HUDCrashTimer 0x3B8170: D_004E08A8]; 0.24 [C func_0031ECD0:
    // D_004E0A18]; 28.8 [C unit_003CA2F0: D_004E0AA0]; 2 pi [C unit_001CC900: D_004E0D18]
    {0x004E07F0, 0x418AB852}, {0x004E085C, 0x4415599A}, {0x004E0878, 0x43D2B334}, {0x004E087C, 0x43DAB334}, {0x004E0880, 0x7F7FFFFF},
    {0x004E0884, 0x43D2B334}, {0x004E08A8, 0x7F7FFFFF}, {0x004E0A18, 0x3E75C28F}, {0x004E0AA0, 0x41E66666}, {0x004E0BF0, 0x4415599A},
    {0x004E0BF4, 0x43D2B334}, {0x004E0BF8, 0x43DAB334}, {0x004E0BFC, 0x7F7FFFFF}, {0x004E0C08, 0x43D2B334}, {0x004E0C14, 0x7F7FFFFF},
    {0x004E0C24, 0x3E75C28F}, {0x004E0D18, 0x40C90FDB},
    // the fonts' pointers: the GlobalFont / HeadFont texture names, the definitions and dictionaries [C B3GraphicsManager
    // 0x19EE40: D_004E1574 .. D_004E1598] (kJpFonts aims them at the Japanese fonts at run time)
    {0x004E1574, 0x004B72B8}, {0x004E1578, 0x004B72C8}, {0x004E1584, 0x00488270}, {0x004E158C, 0x00496680}, {0x004E1590, 0x00497D80},
    {0x004E1594, 0x00491D00}, {0x004E1598, 0x00492300},
    // a pointer into the .bss [C func_003FDF90, unit_00132600: D_004E25DC]
    {0x004E25DC, 0x01EBE3B0},
};

inline std::uint64_t fnv1a64(const std::uint8_t* d, std::size_t n) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (std::size_t i = 0; i < n; ++i) { h ^= d[i]; h *= 0x100000001b3ull; }
    return h;
}

struct Recipe {
    Input input;
    std::uint64_t image_fnv;
    const Run* runs;
    std::size_t nruns;
    const Seg* map;
    std::size_t nmap;
};
inline const std::vector<Recipe>& recipes() {
    static const std::vector<Recipe> r = {
        {gen_sles52584::kInput, gen_sles52584::kImageFnv, gen_sles52584::kRuns, std::size(gen_sles52584::kRuns), gen_sles52584::kMap,
         std::size(gen_sles52584::kMap)},
        {gen_sles52585::kInput, gen_sles52585::kImageFnv, gen_sles52585::kRuns, std::size(gen_sles52585::kRuns), gen_sles52585::kMap,
         std::size(gen_sles52585::kMap)},
        // krdisc: the Korean release's program (SLKA-25206: the English game; the same recipe operations)
        {gen_slka25206::kInput, gen_slka25206::kImageFnv, gen_slka25206::kRuns, std::size(gen_slka25206::kRuns), gen_slka25206::kMap,
         std::size(gen_slka25206::kMap)},
        // jpdisc: the Japanese release's program (SLPM-65719; its fonts: kJpFonts, display only)
        {gen_slpm65719::kInput, gen_slpm65719::kImageFnv, gen_slpm65719::kRuns, std::size(gen_slpm65719::kRuns), gen_slpm65719::kMap,
         std::size(gen_slpm65719::kMap)},
    };
    return r;
}

// The European program's load segment (the bytes of its one PT_LOAD), empty when `elf` is not one such ELF
inline std::vector<std::uint8_t> load_segment(const std::vector<std::uint8_t>& elf, std::uint32_t* vaddr = nullptr) {
    auto u32 = [&](std::size_t o) -> std::uint32_t {
        if (o + 4 > elf.size()) return 0;
        std::uint32_t v;
        std::memcpy(&v, elf.data() + o, 4);
        return v;
    };
    if (elf.size() < 0x34 || std::memcmp(elf.data(), "\x7f" "ELF", 4) != 0) return {};
    const std::uint32_t phoff = u32(0x1C);
    const unsigned phnum = elf[0x2C] | (elf[0x2D] << 8);
    for (unsigned i = 0; i < phnum; ++i) {
        const std::size_t p = phoff + 32u * i;
        if (u32(p) != 1 || u32(p + 20) == 0) continue;
        const std::uint32_t off = u32(p + 4), fsz = u32(p + 16);
        if (std::uint64_t(off) + fsz > elf.size()) return {};
        if (vaddr) *vaddr = u32(p + 8);
        return std::vector<std::uint8_t>(elf.begin() + off, elf.begin() + off + fsz);
    }
    return {};
}

// The FNV-1a 64 of the words `r` reads as pointers (kind 1) and string ids (kind 2), in the recipe's order, from a
// program's load segment `pal`; 0 when a run is outside it
inline std::uint64_t links_fnv(const Recipe& r, const std::vector<std::uint8_t>& pal) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (std::size_t k = 0; k < r.nruns; ++k) {
        const Run& run = r.runs[k];
        if (run.kind == 0) continue;
        if (4 * (std::uint64_t(run.pal) + run.n) > pal.size()) return 0;
        for (std::size_t i = 4 * std::size_t(run.pal); i < 4 * (std::size_t(run.pal) + run.n); ++i) { h ^= pal[i]; h *= 0x100000001b3ull; }
    }
    return h;
}

// Whether `pal_elf` is `r`'s program with other text (a fan translation): not the retail file, but its size and links
inline bool translated_copy(const Recipe& r, const std::vector<std::uint8_t>& pal_elf) {
    if (r.input.links == 0 || pal_elf.size() != r.input.size || fnv1a64(pal_elf.data(), pal_elf.size()) == r.input.fnv) return false;
    std::uint32_t va = 0;
    const std::vector<std::uint8_t> pal = load_segment(pal_elf, &va);
    return !pal.empty() && va == kVaddr && links_fnv(r, pal) == r.input.links;
}

// The US image (the load segment's 0x3E2680 bytes) from a European program by `r`. False (why) when the program is not
// the recipe's (the retail file, or a translated copy of it) or the retail file's result is not the image the recipe was
// checked to make.
inline bool rebuild(const Recipe& r, const std::vector<std::uint8_t>& pal_elf, std::vector<std::uint8_t>& image, std::string* why = nullptr) {
    auto fail = [&](const std::string& s) { if (why) *why = s; return false; };
    const bool retail = pal_elf.size() == r.input.size && fnv1a64(pal_elf.data(), pal_elf.size()) == r.input.fnv;
    if (!retail && !translated_copy(r, pal_elf)) return fail(std::string("not the retail ") + r.input.name);
    std::uint32_t pva = 0;
    const std::vector<std::uint8_t> pal = load_segment(pal_elf, &pva);
    if (pal.empty() || pva != kVaddr) return fail(std::string(r.input.name) + ": no load segment at 0x100000");
    const std::size_t pwords = pal.size() / 4, uwords = kFileBytes / 4;
    auto pword = [&](std::size_t i) { std::uint32_t v; std::memcpy(&v, pal.data() + 4 * i, 4); return v; };
    auto to_us = [&](std::uint32_t a, std::uint32_t& out) {   // the map: the segment with the largest start <= a
        std::size_t lo = 0, hi = r.nmap;
        while (lo < hi) {
            const std::size_t mid = (lo + hi) / 2;
            if (r.map[mid].pal <= a) lo = mid + 1;
            else hi = mid;
        }
        if (lo == 0) return false;
        const Seg& s = r.map[lo - 1];
        if (a - s.pal >= s.bytes) return false;
        out = a - s.pal + s.us;
        return true;
    };
    image.assign(kFileBytes, 0);
    for (std::size_t k = 0; k < r.nruns; ++k) {
        const Run& run = r.runs[k];
        if (std::uint64_t(run.us) + run.n > uwords || std::uint64_t(run.pal) + run.n > pwords) return fail("a recipe run outside the programs");
        for (std::uint32_t t = 0; t < run.n; ++t) {
            std::uint32_t v = pword(run.pal + t);
            if (run.kind == 1) {
                std::uint32_t u;
                if (!to_us(v, u)) return fail("a pointer outside the address map");
                v = u;
            } else if (run.kind == 2) {
                v = static_cast<std::uint32_t>(v + static_cast<std::uint32_t>(run.delta));
            }
            std::memcpy(image.data() + 4 * std::size_t(run.us + t), &v, 4);
        }
    }
    for (const Word& w : kUsOnlyWords) std::memcpy(image.data() + (w.at - kVaddr), &w.value, 4);
    if (retail && fnv1a64(image.data(), image.size()) != r.image_fnv) return fail(std::string(r.input.name) + ": the made image is not the checked one");
    return true;
}

// An ELF of the US layout around `image` (what native_play's loader and the readers of the program's data take: one
// PT_LOAD at file offset 0x100)
// jpdisc: `extra` (when not empty) a second PT_LOAD at `extra_at`, after the image's bytes in the file
inline std::vector<std::uint8_t> wrap_elf(const std::vector<std::uint8_t>& image, const std::vector<std::uint8_t>& extra = {},
                                          std::uint32_t extra_at = 0) {
    std::vector<std::uint8_t> e(0x100 + image.size(), 0);
    auto put32 = [&](std::size_t o, std::uint32_t v) { std::memcpy(e.data() + o, &v, 4); };
    auto put16 = [&](std::size_t o, std::uint16_t v) { std::memcpy(e.data() + o, &v, 2); };
    const std::uint8_t ident[] = {0x7f, 'E', 'L', 'F', 1, 1, 1, 0};
    std::memcpy(e.data(), ident, sizeof ident);
    put16(0x10, 2);        // ET_EXEC
    put16(0x12, 8);        // EM_MIPS
    put32(0x14, 1);
    put32(0x18, kEntry);
    put32(0x1C, 0x34);     // phoff
    put16(0x28, 0x34);     // ehsize
    put16(0x2A, 32);       // phentsize
    put16(0x2C, 1);        // phnum
    put16(0x2E, 40);       // shentsize (no sections)
    put32(0x34, 1);        // PT_LOAD
    put32(0x38, 0x100);
    put32(0x3C, kVaddr);
    put32(0x40, kVaddr);
    put32(0x44, static_cast<std::uint32_t>(image.size()));
    put32(0x48, kMemBytes);
    put32(0x4C, 7);        // RWX
    put32(0x50, 0x80);
    std::memcpy(e.data() + 0x100, image.data(), image.size());
    if (!extra.empty()) {   // (the header's room: 0x34 + 2 x 32 bytes, below 0x100)
        put16(0x2C, 2);
        const std::uint32_t off = static_cast<std::uint32_t>(e.size());
        put32(0x54, 1);
        put32(0x58, off);
        put32(0x5C, extra_at);
        put32(0x60, extra_at);
        put32(0x64, static_cast<std::uint32_t>(extra.size()));
        put32(0x68, static_cast<std::uint32_t>(extra.size()));
        put32(0x6C, 6);    // RW
        put32(0x70, 0x80);
        e.insert(e.end(), extra.begin(), extra.end());
    }
    return e;
}

// The program a disc has (a folder or a disc image): "SLUS_210.50", "SLES_525.84", "SLES_525.85" or "SLKA_252.06" (the
// first there), "" when none. `path` gets its path.
// jpdisc: the Japanese program's fonts (SLPM_657.19). Its own CB3GraphicsManager Construct puts a 787-glyph font (its
// texture "JapanFont", 512 x 512, 4 bits) in the menus' slot (+0x10), a 33-glyph heading font ("JapanHeadFont",
// 256 x 256) in the headings' (+0x14), and +0x10 again in the small text's (+0x18) [the Japanese program at 0x19F04C ..
// 0x19F138]. The US code reads the US fonts at 0x488270 .. 0x49A0C8 (display only: the recipe leaves them zero), through
// the pointers at 0x4E1574 .. 0x4E1598 [C func_00228160 fixes up the three dictionaries, then
// CB3GraphicsManagerBase::Construct 0x19EE40 prepares the three fonts]. So the made image gets the Japanese pieces, copied
// from the player's own program at run time (addresses and sizes here, no byte of it), in a second load segment at the US
// program's end, the pointers and names aimed at them, and sbrk's heap starting after them:
//   - the menus' font: the 787-glyph definition, the JapanFont dictionary, the name "JapanFont";
//   - the headings': the 33-glyph definition, the JapanHeadFont dictionary, "JapanHeadFont";
//   - the small text's: a second copy of the 787-glyph definition (Prepare fixes a definition up in place), the name
//     "JapanFont" in the string 0x4B7378 (the code's own reference); its dictionary pointer 0 (func_00228160 then skips
//     its fix-up: a dictionary or texture fixed up twice is broken) -- native_play sets it to the menus' dictionary, fixed
//     up by then, as Construct starts (b3asset::usprogram::kJpSmallDictionary).
inline constexpr const char* kJpName = jp::kName;
using Piece = jp::Piece;   // in the Japanese program (b3asset/jp_program.h)
inline constexpr Piece kJpMenuDef = jp::kMenuDef, kJpHeadDef = jp::kHeadDef, kJpMenuDict = jp::kMenuDict, kJpHeadDict = jp::kHeadDict;
inline constexpr std::uint32_t kJpFontRegion = kVaddr + kMemBytes;   // 0x1ECEA00: the US program's end (sbrk's start)
inline constexpr std::uint32_t kJpSmallDictionary = 0x004E1590;      // mgpSmallFontTexDic (0 in the image)
inline constexpr std::uint32_t kJpMenuDictionary = 0x004E1588;       // the menus' dictionary pointer
// The region (from kJpFontRegion) and the image's words for it, from the Japanese program's load segment `jp`; false
// when a piece is not inside it or is not what it should be (a font's "3rev" tag, a dictionary's TXD magic)
inline bool jp_fonts(const std::vector<std::uint8_t>& jp, std::vector<std::uint8_t>& image, std::vector<std::uint8_t>& region,
                     std::string* why = nullptr) {
    auto fail = [&](const std::string& m) { if (why) *why = m; return false; };
    auto piece_ok = [&](const Piece& p, std::uint32_t tag) {
        if (p.at < kVaddr || std::uint64_t(p.at - kVaddr) + p.bytes > jp.size()) return false;
        std::uint32_t v;
        std::memcpy(&v, jp.data() + (p.at - kVaddr), 4);
        return v == tag;
    };
    if (!piece_ok(kJpMenuDef, 0x76657233u) || !piece_ok(kJpHeadDef, 0x76657233u) || !piece_ok(kJpMenuDict, 0x543C0000u) ||
        !piece_ok(kJpHeadDict, 0x543C0000u))
        return fail(std::string(kJpName) + ": its fonts are not where the port knows them");
    region.clear();
    auto put = [&](const void* d, std::size_t n, std::size_t align) {
        while ((kJpFontRegion + region.size()) % align) region.push_back(0);   // (aligned in guest memory)
        const std::uint32_t at = kJpFontRegion + std::uint32_t(region.size());
        const auto* b = static_cast<const std::uint8_t*>(d);
        region.insert(region.end(), b, b + n);
        return at;
    };
    auto put_piece = [&](const Piece& p, std::size_t align) { return put(jp.data() + (p.at - kVaddr), p.bytes, align); };
    const std::uint32_t menu_name = put("JapanFont\0\0\0\0\0\0", 16, 16), head_name = put("JapanHeadFont\0\0", 16, 16);
    const std::uint32_t menu_def = put_piece(kJpMenuDef, 16), small_def = put_piece(kJpMenuDef, 16), head_def = put_piece(kJpHeadDef, 16);
    const std::uint32_t menu_dict = put_piece(kJpMenuDict, 0x800), head_dict = put_piece(kJpHeadDict, 0x800);
    while ((kJpFontRegion + region.size()) % 0x1000) region.push_back(0);   // (sbrk's start on a page)
    auto set = [&](std::uint32_t at, std::uint32_t v) { std::memcpy(image.data() + (at - kVaddr), &v, 4); };
    set(0x004E1574, menu_name);
    set(0x004E1578, head_name);
    set(0x004E1584, menu_def);
    set(kJpMenuDictionary, menu_dict);
    set(0x004E158C, small_def);
    set(kJpSmallDictionary, 0);
    set(0x004E1594, head_def);
    set(0x004E1598, head_dict);
    std::memcpy(image.data() + (0x004B7378 - kVaddr), "JapanFont\0\0\0", 12);   // the small text's texture name (12 bytes there)
    set(0x00484154, kJpFontRegion + std::uint32_t(region.size()));   // sbrk's heap_ptr.39: the heap after them
    return true;
}

// release_of, program_on: b3asset/disc_release.h

struct Program {
    std::vector<std::uint8_t> elf;   // the US program's ELF (as on the US disc, or made: code zero)
    std::string from;                // the file it came from: "SLUS_210.50", "SLES_525.84", "SLES_525.85", "SLKA_252.06", "SLPM_657.19"
    bool rebuilt = false;            // made from a European (or the Korean, or the Japanese) program
    bool translated = false;         // ... whose text is a fan translation's (translated_copy)
};

// The US program from a program file (the US one, or a European one this header knows). False (why) otherwise.
inline bool load_file(const std::filesystem::path& file, Program& out, std::string* why = nullptr) {
    out = Program{};
    std::vector<std::uint8_t> d;
    if (!disc::read_file(file, d) || d.empty()) {
        if (why) *why = "cannot read " + file.string();
        return false;
    }
    const std::uint64_t h = fnv1a64(d.data(), d.size());
    if (b3port::known_program(d.size(), h)) {   // the retail US program, or a known variant of it (b3port/game_program.h)
        out.elf = std::move(d);
        out.from = kUsName;
        return true;
    }
    for (const Recipe& r : recipes()) {
        const bool translated = h != r.input.fnv && translated_copy(r, d);
        if (d.size() != r.input.size || (h != r.input.fnv && !translated)) continue;
        std::vector<std::uint8_t> image, fonts;
        if (!rebuild(r, d, image, why)) return false;
        if (std::string(r.input.name) == kJpName && !jp_fonts(load_segment(d), image, fonts, why)) return false;   // jpdisc
        out.elf = wrap_elf(image, fonts, kJpFontRegion);
        out.from = r.input.name;
        out.rebuilt = true;
        out.translated = translated;
        return true;
    }
    if (why) *why = file.filename().string() + " is not the retail US program (SLUS-21050), a European one (SLES-52584, SLES-52585), the Korean one (SLKA-25206) nor "
                                                 "the Japanese one (SLPM-65719)";
    return false;
}

// The US program's code and jump tables in a loaded image `seg` (the load segment, from kVaddr) filled with `fill`: what a
// made image has there is zero; the checks fill the US program's with zero or a poison (native_play
// B3NATIVE_PROGRAM_CODE) to show nothing reads them
inline void fill_code(std::uint8_t* seg, std::size_t bytes, std::uint8_t fill) {
    for (const CodeRange& r : kCodeRanges) {
        if (r.begin < kVaddr || r.end - kVaddr > bytes) continue;
        std::memset(seg + (r.begin - kVaddr), fill, r.end - r.begin);
    }
}

// The program's name for comparing two copies' discs: program_on, and for a translated copy its FNV-1a 64 too, as its
// text is in the guest RAM (native_play's online state checks, disc_compat.h)
inline std::string identity_on(const std::filesystem::path& disc) {
    std::filesystem::path p;
    std::string name = program_on(disc, &p);
    std::vector<std::uint8_t> d;
    if (name.empty() || !disc::read_file(p, d)) return name;
    for (const Recipe& r : recipes()) {
        if (!translated_copy(r, d)) continue;
        char b[20];
        std::snprintf(b, sizeof b, "#%016llx", static_cast<unsigned long long>(fnv1a64(d.data(), d.size())));
        return name + b;
    }
    return name;
}

// The disc's program (program_on, then load_file)
inline bool load(const std::filesystem::path& disc, Program& out, std::string* why = nullptr) {
    std::filesystem::path p;
    if (program_on(disc, &p).empty()) {
        out = Program{};
        if (why) *why = "no game program (SLUS_210.50, SLES_525.84, SLES_525.85, SLKA_252.06 or SLPM_657.19) in " + disc.string();
        return false;
    }
    return load_file(p, out, why);
}

}  // namespace b3asset::usprogram

#endif
