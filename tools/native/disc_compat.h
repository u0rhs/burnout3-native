// disc_compat.h -- eudisc (the eudisc work) with twoplayer: what a two-player session's two copies must agree on
// disc-wise. native_play fills disc_info_now() at its start (the language block); disc_session_part() is compared in the
// pairing (two_player_pair.h text_parts' disc part, a refusal naming "disc") and in the session's identity ("disc"), and
// language_plan.h's plan carries the same part, so a host's language taken stays consistent with it.
//
// eu2p: a US and a European copy play one session. What they would compute differently is the European discs' retuned
// crash damage in the car files (dmgrig.h); in a session both copies use the host's ("dmg=host": every copy of this
// build, so the pairing and the identity agree whatever the two discs are). The program is the same US image on both
// (the "program" field). The release (US / EU) is told apart from the identity ("info.release": not compared): a
// cross-release session compares the game's behaviour (state_digest.h behaviour_hash), a same-release one raw RAM.
#ifndef B3NATIVE_DISC_COMPAT_H
#define B3NATIVE_DISC_COMPAT_H

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "b3asset/discfs.h"
#include "b3port/fileio.h"
#include "platform_disc.h"

namespace b3native {

struct DiscInfo {
    bool eu = false;   // a European disc (its program SLES_525.84 / .85)
    bool kr = false;   // krdisc: the Korean disc (SLKA_252.06: the English game, the US car files)
    bool jp = false;   // jpdisc: the Japanese disc (SLPM_657.19: the US car files; its own text, fonts, DJ and movies)
};

// the program's release, as a session's "info.release" tells it to the other copy (and its messages)
inline std::string disc_release(const DiscInfo& d) { return d.eu ? "EU" : d.kr ? "KR" : d.jp ? "JP" : "US"; }

inline DiscInfo& disc_info_now() {
    static DiscInfo d;
    return d;
}

inline std::string disc_session_part(const DiscInfo&) { return "dmg=host"; }

// eu2p review: what sits in the guest RAM from the disc beyond what the identity compares -- the disc's program (its
// art and data files go with it: the two European discs differ too) and the text tables the game reads (the disc's,
// a European table in the US ids, an imported one): "<program> <GLOBAL's FNV> <HEAD's FNV>" (a translated program's
// name has its own FNV after it: usprogram.h identity_on). Two copies whose values
// differ compare the behaviour (state_digest.h), not raw RAM. Set once the language is decided (native_play).
inline std::string disc_data_identity(const std::string& program) {
    auto fnv_of = [](const std::string& guest) {
        std::vector<std::uint8_t> d;
        const std::string host = platform::disc::resolve(guest);
        std::uint64_t h = 0xCBF29CE484222325ull;
        if (!host.empty() && b3asset::disc::read_file(b3io::u8path(host), d))
            for (const std::uint8_t x : d) h = (h ^ x) * 0x100000001B3ull;
        char b[20];
        std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(h));
        return std::string(b);
    };
    return (program.empty() ? std::string("-") : program) + " " + fnv_of("DATA/GLOBALUS.BIN") + " " + fnv_of("DATA/HEADUS.BIN");
}

}  // namespace b3native

#endif
