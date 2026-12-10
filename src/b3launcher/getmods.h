// getmods.h -- the launcher's GET MODS page: the port's list of mods (mods/catalogue.ini in the repository), and a mod
// from it downloaded, checked and installed (no SDL; tests/test_launcher_getmods.cpp).
//
// The list. Only the port's maintainer edits it: each entry is one mod at one version, its download for each system (a
// GitHub release asset) and the SHA-256 of that file as the maintainer checked it. The launcher reads it when the GET
// MODS page opens (never in the background), from the repository's main branch:
//   GET https://raw.githubusercontent.com/u0rhs/burnout3-native/main/mods/catalogue.ini
//   User-Agent: b3port-launcher/<version> (nothing else is sent)
// unless the page's ONLINE LIST switch is off (launcher.ini mod_catalogue = 0), and falls back to the copy shipped
// with the release (mod-catalogue.ini beside the launcher) when it is off or the request fails. The online list is
// used only with a valid signature (review): mods/catalogue.ini.sig beside it, an OpenSSH file signature by the port's
// release key (update_key.h, the one-click update's) in the namespace kSignatureNamespace (not the update's, so neither
// signature can stand for the other), made by tools/release/sign_mod_list.sh (docs/release/RELEASING.md). Without one,
// or with one that does not verify, the shipped copy is used and the page says why.
//
//   [catalogue]
//   format = 1
//   serial = 7                 raised by one at each change: an online list older than the shipped one is not used
//   [mod]                      one section per mod
//   id = shutup-stryker        its mod.ini id (b3mod::valid_id)
//   name = Shutup Stryker
//   author = Zezacle
//   version = 1.1              its mod.ini version: the download must say the same
//   kind = code                data, lua or code (what its mod.ini has: [code], [script] or neither)
//   gameplay = no              yes: it changes gameplay (its records are kept apart)
//   licence = CC0-1.0
//   page = https://github.com/Zezacle/b3native-shutup-stryker   (https on github.com only: else left out)
//   description = One paragraph.
//   windows = https://github.com/<owner>/<repo>/releases/download/<tag>/<file>.zip
//   windows_sha256 = <64 hex digits>
//   linux = ...                (and linux_sha256; macos and macos_sha256): a system without one is left out
//
// Install: the download is asked for over HTTPS only, and each address on the way (GitHub answers a release asset with
// a redirect to its file server) must be on an allowed host (allowed_host) before it is asked; the whole file is then
// hashed and must match the list's SHA-256, else it is refused and nothing is written. Only then is it written and
// unpacked by b3mod::install_archive (no absolute paths, no "..", no links, sizes capped; into a hidden folder first),
// with its mod.ini checked against the list (id, version, kind, gameplay) before anything lands in the mods folder.
#ifndef B3LAUNCHER_GETMODS_H
#define B3LAUNCHER_GETMODS_H

#include "update.h"

#include "b3mod/archive.h"
#include "b3mod/mods.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace b3launcher::getmods {

namespace fs = std::filesystem;

inline constexpr const char* kCatalogueUrl = "https://raw.githubusercontent.com/u0rhs/burnout3-native/main/mods/catalogue.ini";
inline constexpr const char* kCatalogueSigUrl = "https://raw.githubusercontent.com/u0rhs/burnout3-native/main/mods/catalogue.ini.sig";
inline constexpr const char* kSignatureNamespace = "burnout3-native-mods";
inline constexpr std::size_t kSignatureMax = 64 * 1024;
inline constexpr const char* kShippedName = "mod-catalogue.ini";   // the release's copy, beside the launcher
inline constexpr int kFormat = 1;                                   // [catalogue] format this launcher reads
inline constexpr std::size_t kCatalogueMax = 256 * 1024;
inline constexpr std::size_t kDownloadMax = std::size_t(64) << 20;   // one mod's archive (held in memory while it is checked)
inline constexpr int kMaxRedirects = 5;

enum class Kind : std::uint8_t { kData, kLua, kCode };
const char* kind_name(Kind k);   // "data", "lua", "code"

struct Download {
    std::string url, sha256;     // sha256: 64 lower-case hex digits
    bool operator==(const Download&) const = default;
};
struct Entry {
    std::string id, name, author, version, description, licence, page;
    Kind kind = Kind::kData;
    bool gameplay = false;
    Download windows, linux_, macos;   // empty url: none for that system (the macro `linux` of GNU C++ forbids the name)
    // the download for "windows", "linux" or "macos" (b3mod::host_system()); nullptr when there is none
    const Download* for_system(std::string_view system) const;
    bool operator==(const Entry&) const = default;
};
struct Catalogue {
    int format = 0;
    long long serial = 0;             // [catalogue] serial (not given or not a number: 0)
    std::vector<Entry> entries;
    std::vector<std::string> notes;   // entries left out and keys not known, with why
};
// The list's text. False (why) when it is not one (no [catalogue] section, a format this launcher does not read);
// an entry with a problem is left out with a note, the others are kept.
bool parse_catalogue(std::string_view text, Catalogue& c, std::string* why = nullptr);

// The online list's text against its signature (`sig`, armoured): valid, by `key` (an OpenSSH "ssh-ed25519 ..." line;
// the launcher's is update::kReleaseKey), in kSignatureNamespace. False with why: no key in this build, not a key, a
// bad or foreign signature.
bool verify_catalogue(std::string_view text, std::string_view sig, std::string_view key, std::string* why = nullptr);

// Review (rollback): an online list may be used only when its serial is not below the shipped list's (an old signed
// list served again would otherwise bring back what a release took out). "" when it may, else why not.
std::string older_than_shipped(const Catalogue& online, const Catalogue& shipped);

// "https://Host:443/path" -> "host"; "" when it is not an https address
std::string host_of(std::string_view url);
// The hosts the list's downloads may come from, each hop of a redirect included: github.com (the release's address),
// its release file servers (release-assets.githubusercontent.com, objects.githubusercontent.com) and
// raw.githubusercontent.com (the list itself). https only.
bool allowed_host(std::string_view url);
bool valid_sha256(std::string_view hex);   // 64 hex digits (either case)
std::string sha256_hex(const void* data, std::size_t len);

// What the page offers for an entry
enum class Status : std::uint8_t { kNotInstalled, kUpdate, kInstalled, kNoDownload };
// `installed`: the mods folder (b3mod::discover). kUpdate: installed with an older version than the list's
// (b3mod::compare_versions) and the list has a download for `system` (else kInstalled); kNoDownload: not installed and
// no download for `system`.
Status status_of(const Entry& e, const std::vector<b3mod::Mod>& installed, std::string_view system);

// One GET of `url` (https), at most `max_bytes`, redirects not followed (update::https_get with follow = false)
using Fetch = std::function<update::Response(const std::string& url, std::size_t max_bytes)>;
// `url` asked for, following at most kMaxRedirects redirects; every address checked by allowed_host before it is
// asked. !ok (error) when one is not allowed, a redirect has no target, or there are too many. hdpackdl: `allowed`
// in its place (the HD pack's --hdpack-check: a local test server besides GitHub).
update::Response get_checked(const std::string& url, std::size_t max_bytes, const Fetch& fetch,
                             bool (*allowed)(std::string_view url) = allowed_host);

// The manifest against the list's entry: "" when it is the mod the list names (id, version, kind, gameplay), else why
// not (InstallOptions::accept)
std::string check_manifest(const Entry& e, const b3mod::Manifest& m);
// What a manifest is: [code] (or an unsafe [script], asked about as code) -> code, [script] -> lua, else data
Kind kind_of(const b3mod::Manifest& m);
bool changes_gameplay(const b3mod::Manifest& m);

struct Fetched {
    bool ok = false;
    std::string why;              // !ok: in a few words
    std::string bytes;            // ok: the archive, its SHA-256 the list's
};
// Step 1 (a thread of its own; at most kDownloadMax bytes): the entry's download for `system`, asked for through get_checked and checked against
// its SHA-256. Nothing is written.
Fetched download(const Entry& e, std::string_view system, const Fetch& fetch);
// Step 2: the checked bytes written to `work` (a folder of the launcher's; the file is removed afterwards) and installed
// into `mods_root` by b3mod::install_archive with check_manifest; `replace`: an installed copy is replaced (an update).
b3mod::InstallResult install_bytes(const Entry& e, const std::string& bytes, const fs::path& work, const fs::path& mods_root, bool replace);

}  // namespace b3launcher::getmods

#endif
