// hdpack.h -- hdpackdl: the HD Textures page's "Download and install": Panda_Venom's HD texture pack (a PCSX2-format
// replacement pack) downloaded, checked and unpacked by the launcher (no SDL; tests/test_launcher_hdpack.cpp).
//
// The pack is an asset of a GitHub release (u0rhs/burnout3-hd-pack, kUrl). The download asks for kUrl over HTTPS only, each address on the way (GitHub answers a release asset with a redirect to
// its file server) checked by getmods::allowed_host before it is asked (getmods::get_checked, GET MODS' own). It is
// written as it comes into a hidden file in the install folder (<install>/.hd-pack-<hash>.7z.part): a download that
// stops (no connection, Cancel, the launcher closed) is continued from there the next time (HTTP Range), and a
// server that sends the whole file again starts it over. The whole file is then hashed: it must be kSha256, else it is
// deleted and nothing is unpacked. Only then is it unpacked (sevenzip.h: names guarded, no links, sizes capped, each
// file's CRC checked) into a hidden folder beside the pack (<install>/.SLUS-21050.partial); its SLUS-21050 folder is
// then renamed into place (<install>/SLUS-21050; one there already is moved aside first and removed after), and the
// archive deleted. Free space for the rest of the download and the unpacked pack is checked before each step.
#ifndef B3LAUNCHER_HDPACK_H
#define B3LAUNCHER_HDPACK_H

#include "sevenzip.h"
#include "update.h"
#include "update_net.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace b3launcher::hdpack {

namespace fs = std::filesystem;

// The pack's download: release v1 of u0rhs/burnout3-hd-pack (B3LAUNCHER_HDPACK_URL, kUrlEnv, can give another GitHub
// https address: a test)
inline constexpr const char* kUrl = "https://github.com/u0rhs/burnout3-hd-pack/releases/download/v1/SLUS-21050.7z";
inline constexpr const char* kUrlEnv = "B3LAUNCHER_HDPACK_URL";
// The file the port checked (SLUS-21050.7z, 996063167 bytes) and what it unpacks to (7863 items, 2362759552 bytes)
inline constexpr const char* kSha256 = "2492341e4f8a7e973ddf128bc36690f6813387216895301bb91fc3e53ba5ceb1";
inline constexpr std::uint64_t kBytes = 996063167;
inline constexpr std::uint64_t kUnpackedBytes = 2362759552;
inline constexpr const char* kFolderName = "SLUS-21050";   // the pack's folder inside the archive (and installed)
inline constexpr std::uint64_t kSpareBytes = std::uint64_t(256) << 20;   // left free on the disk after the install

// A GitHub https address (GET MODS' allowed hosts)
bool url_ready(std::string_view url);
// kUrl, or B3LAUNCHER_HDPACK_URL when that is set (a GitHub https address; else kUrl)
std::string url_in_use();

fs::path default_install(const fs::path& pref);   // <user data folder>/hd-pack
fs::path pack_dir(const fs::path& install);       // <install>/SLUS-21050
// A folder chosen to install into: the folder itself, or its parent when it is a SLUS-21050 folder (the pack goes in
// a SLUS-21050 folder inside it)
fs::path install_from_choice(const fs::path& chosen);
fs::path part_file(const fs::path& install, std::string_view sha256 = kSha256);   // <install>/.hd-pack-<12 hex>.7z.part
std::uint64_t part_bytes(const fs::path& install, std::string_view sha256 = kSha256);   // 0: none
// Bytes free where `dir` is (or the nearest folder above it that exists); 0 when that cannot be found
std::uint64_t free_bytes(const fs::path& dir);

enum class Step : std::uint8_t { kAsking, kDownloading, kChecking, kUnpacking, kPlacing };
struct Progress {
    Step step = Step::kAsking;
    std::uint64_t done = 0, total = 0;   // bytes: downloaded, hashed, unpacked
    std::size_t files = 0, of = 0;       // kUnpacking: files written
};

// One GET of `url` from byte `from` on (Range), a 200 / 206 answer's body to `write`; redirects not followed
// (update::https_stream; the tests: a made-up server)
using Get = std::function<update::Response(const std::string& url, std::uint64_t from, const update::StreamWrite& write)>;

struct Options {
    std::string url = kUrl;
    std::string sha256 = kSha256;
    std::uint64_t bytes = kBytes;            // the file's size: a download that would grow past it is stopped
    std::uint64_t unpacked = kUnpackedBytes; // for the free space check before the download
    Get get;                                 // empty: update::https_stream with user_agent
    std::string user_agent;
    bool loopback = false;                   // --hdpack-check: http://127.0.0.1 / localhost allowed besides GitHub
    const std::atomic<bool>* cancel = nullptr;
    std::function<void(const Progress&)> progress;
    std::function<std::uint64_t(const fs::path&)> free;   // empty: free_bytes (the tests: a made-up disk)
    sevenzip::Limits limits{std::uint64_t(4) << 30, 50000};
};

struct Result {
    bool ok = false;
    bool cancelled = false;
    std::string why;              // !ok and not cancelled: in a few words
    fs::path dir;                 // ok: the pack's folder (<install>/SLUS-21050)
    std::size_t files = 0;
    std::uint64_t bytes = 0;      // unpacked
    std::uint64_t kept = 0;       // !ok: the part of the download kept to continue from (0: none)
    bool replaced = false;        // an earlier SLUS-21050 folder was replaced
};

// "" when `avail` bytes free hold `need` (and kSpareBytes besides), else the words; `avail` 0: not known (no check)
std::string space_problem(std::uint64_t avail, std::uint64_t need);
// Step 1: the download into part_file (continued from what is there), then its SHA-256 checked (a mismatch: deleted).
// ok: the file is the pack, its path in Result::dir.
Result download(const fs::path& install, const Options& o);
// Step 2: the checked archive unpacked and put in place (see above). Nothing of an earlier pack is touched on failure.
Result unpack(const fs::path& archive, const fs::path& install, const Options& o);
// Both, the archive deleted once the pack is in place (kept when the unpack fails: the next try skips the download)
Result install(const fs::path& install, const Options& o);

}  // namespace b3launcher::hdpack

#endif
