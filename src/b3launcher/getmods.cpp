// getmods.cpp -- see getmods.h
#include "getmods.h"

#include "sign.h"            // review: the online list's signature (the one-click update's checker)
#include "b3port/fileio.h"   // fsrobust: UTF-8 paths, the download written wide
#include "../native/sha256.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <system_error>

namespace b3launcher::getmods {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}
std::string lower(std::string_view s) {
    std::string o(s);
    for (char& c : o) c = char(std::tolower(static_cast<unsigned char>(c)));
    return o;
}
// A value shown in the launcher: control characters dropped, capped at `max` bytes (not inside a UTF-8 sequence)
std::string clean(std::string_view s, std::size_t max) {
    std::string o;
    for (const char c : s)
        if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7F) o += c;
    if (o.size() > max) {
        std::size_t n = max;
        while (n > 0 && (static_cast<unsigned char>(o[n]) & 0xC0) == 0x80) --n;
        o.resize(n);
        o += "...";
    }
    return o;
}
bool yes_no(std::string_view v, bool& out) {
    const std::string l = lower(v);
    if (l == "yes" || l == "true" || l == "1" || l == "on") return out = true, true;
    if (l == "no" || l == "false" || l == "0" || l == "off") return out = false, true;
    return false;
}

struct Raw {   // one [mod] section as written
    int line = 0;
    std::vector<std::pair<std::string, std::string>> kv;
    const std::string* get(std::string_view k) const {
        for (const auto& [key, val] : kv)
            if (key == k) return &val;
        return nullptr;
    }
};

// One [mod] section -> an entry (false: left out, with the note why)
bool make_entry(const Raw& raw, Entry& e, std::vector<std::string>& notes) {
    static const char* const kKeys[] = {"id", "name", "author", "version", "description", "licence", "license", "page", "kind", "gameplay",
                                        "windows", "windows_sha256", "linux", "linux_sha256", "macos", "macos_sha256"};
    const std::string at = "line " + std::to_string(raw.line);
    const std::string* id = raw.get("id");
    if (!id || !b3mod::valid_id(*id)) {
        notes.push_back("the entry at " + at + " has no valid id: left out");
        return false;
    }
    e.id = *id;
    const std::string who = e.id + " (" + at + ")";
    for (const auto& [k, v] : raw.kv)
        if (std::find_if(std::begin(kKeys), std::end(kKeys), [&k](const char* n) { return k == n; }) == std::end(kKeys))
            notes.push_back(who + ": unknown key " + k + " (ignored)");
    // the characters b3mod::compare_versions reads: dot-separated numbers or words ("1.2", "0.23", "2.0-beta")
    const std::string* version = raw.get("version");
    const bool version_ok = version && !version->empty() && version->size() <= 40 &&
                            std::all_of(version->begin(), version->end(), [](char ch) {
                                return std::isalnum(static_cast<unsigned char>(ch)) || ch == '.' || ch == '-' || ch == '_' || ch == '+';
                            });
    if (!version_ok) {
        notes.push_back(who + ": no version, or one with characters other than letters, digits and . - _ +: left out");
        return false;
    }
    e.version = clean(*version, 40);
    const std::string* kind = raw.get("kind");
    const std::string k = kind ? lower(*kind) : std::string();
    if (k == "data") e.kind = Kind::kData;
    else if (k == "lua") e.kind = Kind::kLua;
    else if (k == "code") e.kind = Kind::kCode;
    else {
        notes.push_back(who + ": kind must be data, lua or code: left out");
        return false;
    }
    const std::string* gp = raw.get("gameplay");
    if (!gp || !yes_no(*gp, e.gameplay)) {
        notes.push_back(who + ": gameplay must be yes or no: left out");
        return false;
    }
    const std::string* name = raw.get("name");
    e.name = clean(name && !name->empty() ? *name : e.id, 80);
    if (const std::string* v = raw.get("author")) e.author = clean(*v, 80);
    if (const std::string* v = raw.get("description")) e.description = clean(*v, 1000);
    if (const std::string* v = raw.get("licence")) e.licence = clean(*v, 40);
    else if (const std::string* v2 = raw.get("license")) e.licence = clean(*v2, 40);
    if (const std::string* v = raw.get("page"); v && !v->empty()) {
        if (host_of(*v) == "github.com" && v->size() <= 2000) e.page = clean(*v, 2000);   // the Open page button: GitHub only
        else notes.push_back(who + ": its page is not an https address on github.com (left out)");
    }
    struct Sys { const char* name; Download* d; };
    for (const Sys s : {Sys{"windows", &e.windows}, Sys{"linux", &e.linux_}, Sys{"macos", &e.macos}}) {
        const std::string* url = raw.get(s.name);
        const std::string* sum = raw.get(std::string(s.name) + "_sha256");
        if (!url || url->empty()) {
            if (sum && !sum->empty()) notes.push_back(who + ": " + s.name + "_sha256 without " + s.name + " (ignored)");
            continue;
        }
        if (!allowed_host(*url) || url->size() > 2000) {
            notes.push_back(who + ": its " + s.name + " download is not on GitHub over https: that system left out");
            continue;
        }
        if (!sum || !valid_sha256(*sum)) {
            notes.push_back(who + ": its " + s.name + " download has no valid " + s.name + "_sha256: that system left out");
            continue;
        }
        s.d->url = *url;
        s.d->sha256 = lower(*sum);
    }
    return true;
}

}  // namespace

const char* kind_name(Kind k) { return k == Kind::kCode ? "code" : k == Kind::kLua ? "lua" : "data"; }

const Download* Entry::for_system(std::string_view system) const {
    const Download* d = system == "windows" ? &windows : system == "linux" ? &linux_ : system == "macos" ? &macos : nullptr;
    return d && !d->url.empty() ? d : nullptr;
}

bool parse_catalogue(std::string_view text, Catalogue& c, std::string* why) {
    c = Catalogue{};
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
        text.remove_prefix(3);   // a UTF-8 byte order mark
    enum class Sec { kNone, kCatalogue, kMod, kOther } sec = Sec::kNone;
    bool seen = false, format_given = false;
    std::vector<Raw> raws;
    int line_no = 0;
    std::size_t at = 0;
    while (at < text.size()) {
        std::size_t end = text.find('\n', at);
        if (end == std::string_view::npos) end = text.size();
        const std::string_view line = trim(text.substr(at, end - at));
        at = end + 1;
        ++line_no;
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[') {
            const std::string name = lower(trim(line.substr(1, line.find(']') == std::string_view::npos ? line.size() - 1 : line.find(']') - 1)));
            if (name == "catalogue" || name == "catalog") {
                sec = Sec::kCatalogue;
                seen = true;
            } else if (name == "mod") {
                sec = Sec::kMod;
                raws.push_back(Raw{line_no, {}});
            } else {
                sec = Sec::kOther;
                c.notes.push_back("line " + std::to_string(line_no) + ": unknown section [" + name + "] (ignored)");
            }
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) {
            c.notes.push_back("line " + std::to_string(line_no) + ": not a key = value line (ignored)");
            continue;
        }
        const std::string key = lower(trim(line.substr(0, eq)));
        const std::string_view val = trim(line.substr(eq + 1));
        if (sec == Sec::kCatalogue) {
            if (key == "format") {
                c.format = std::atoi(std::string(val).c_str());
                format_given = true;
            } else if (key == "serial") {   // digits only (else 0: the oldest)
                const bool digits = !val.empty() && val.size() <= 15 &&
                                    std::all_of(val.begin(), val.end(), [](char ch) { return ch >= '0' && ch <= '9'; });
                c.serial = digits ? std::atoll(std::string(val).c_str()) : 0;
                if (!digits) c.notes.push_back("line " + std::to_string(line_no) + ": serial is not a number (read as 0)");
            }
        } else if (sec == Sec::kMod) {
            raws.back().kv.emplace_back(key, std::string(val));
        }
    }
    if (!seen) {
        if (why) *why = "not the port's mod list (no [catalogue] section)";
        return false;
    }
    if (!format_given || c.format < 1) {
        if (why) *why = "the mod list gives no format";
        return false;
    }
    if (c.format > kFormat) {
        if (why) *why = "the mod list is format " + std::to_string(c.format) + ", newer than this launcher reads (" + std::to_string(kFormat) + "): update the port";
        return false;
    }
    for (const Raw& r : raws) {
        Entry e;
        if (!make_entry(r, e, c.notes)) continue;
        if (std::any_of(c.entries.begin(), c.entries.end(), [&e](const Entry& x) { return x.id == e.id; })) {
            c.notes.push_back(e.id + " (line " + std::to_string(r.line) + "): listed twice: the first one kept");
            continue;
        }
        c.entries.push_back(std::move(e));
    }
    return true;
}

bool verify_catalogue(std::string_view text, std::string_view sig, std::string_view key, std::string* why) {
    auto no = [why](const char* w) {
        if (why) *why = w;
        return false;
    };
    if (key.empty()) return no("this build has no key to check it with");
    std::array<std::uint8_t, 32> k{};
    if (!sign::parse_ssh_ed25519(key, k)) return no("the key to check it with is not an Ed25519 key");
    if (sig.empty()) return no("it is not signed");
    std::string w;
    if (!sign::verify_sshsig(sig, text, kSignatureNamespace, k, &w)) {
        if (why) *why = "its signature is not valid (" + w + ")";
        return false;
    }
    return true;
}

std::string older_than_shipped(const Catalogue& online, const Catalogue& shipped) {
    if (online.serial >= shipped.serial) return {};
    return "it is older than the list that came with this version (serial " + std::to_string(online.serial) + ", this version's " +
           std::to_string(shipped.serial) + ")";
}

std::string host_of(std::string_view url) {
    if (url.size() < 9 || lower(url.substr(0, 8)) != "https://") return {};
    std::string_view rest = url.substr(8);
    const std::size_t end = rest.find_first_of("/?#");
    std::string_view auth = rest.substr(0, end);
    if (auth.find('@') != std::string_view::npos || auth.find('\\') != std::string_view::npos) return {};   // no user info, no tricks
    if (const std::size_t colon = auth.find(':'); colon != std::string_view::npos) {
        if (auth.substr(colon + 1) != "443") return {};
        auth = auth.substr(0, colon);
    }
    if (auth.empty()) return {};
    for (const char ch : auth)
        if (!(std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '.')) return {};
    return lower(auth);
}

bool allowed_host(std::string_view url) {
    const std::string h = host_of(url);
    return h == "github.com" || h == "release-assets.githubusercontent.com" || h == "objects.githubusercontent.com" ||
           h == "raw.githubusercontent.com";
}

bool valid_sha256(std::string_view hex) {
    if (hex.size() != 64) return false;
    for (const char ch : hex)
        if (!std::isxdigit(static_cast<unsigned char>(ch))) return false;
    return true;
}

std::string sha256_hex(const void* data, std::size_t len) { return b3native::sha256_hex(b3native::sha256(data, len)); }

Status status_of(const Entry& e, const std::vector<b3mod::Mod>& installed, std::string_view system) {
    if (const b3mod::Mod* m = b3mod::find_mod(installed, e.id))   // (no download here: nothing to update with)
        return b3mod::compare_versions(m->manifest.version, e.version) < 0 && e.for_system(system) ? Status::kUpdate : Status::kInstalled;
    return e.for_system(system) ? Status::kNotInstalled : Status::kNoDownload;
}

update::Response get_checked(const std::string& url, std::size_t max_bytes, const Fetch& fetch, bool (*allowed)(std::string_view url)) {
    std::string u = url;
    for (int hop = 0; hop <= kMaxRedirects; ++hop) {
        update::Response r;
        if (!allowed(u)) {
            const std::string h = host_of(u);
            r.error = h.empty() ? "not an https address" : "the address leads to " + h + ", which is not GitHub";
            return r;
        }
        r = fetch(u, max_bytes);
        if (!r.ok) return r;
        if (r.status != 301 && r.status != 302 && r.status != 303 && r.status != 307 && r.status != 308) return r;
        const std::string loc(trim(r.location));
        if (loc.empty()) {
            update::Response bad;
            bad.error = "a redirect without an address";
            return bad;
        }
        if (loc.size() > 1 && loc[0] == '/' && loc[1] != '/') u = "https://" + host_of(u) + loc;   // on the same host
        else u = loc;
    }
    update::Response r;
    r.error = "too many redirects";
    return r;
}

Kind kind_of(const b3mod::Manifest& m) {
    if (m.code.present || (m.script.present && m.script.unsafe)) return Kind::kCode;
    return m.script.present ? Kind::kLua : Kind::kData;
}

bool changes_gameplay(const b3mod::Manifest& m) {
    return (m.code.present && m.code.gameplay) || (m.script.present && m.script.gameplay) || !m.tuning_preset.empty();
}

std::string check_manifest(const Entry& e, const b3mod::Manifest& m) {
    if (m.id != e.id) return "the download is the mod " + m.id + ", not " + e.id + " as the mod list says";
    if (b3mod::compare_versions(m.version, e.version) != 0)
        return "the download is version " + m.version + " of " + e.id + ", the mod list names version " + e.version;
    if (kind_of(m) != e.kind)
        return std::string("the download is a ") + kind_name(kind_of(m)) + " mod, the mod list says " + kind_name(e.kind);
    if (changes_gameplay(m) && !e.gameplay) return "the download changes gameplay, the mod list says it does not";
    return {};
}

Fetched download(const Entry& e, std::string_view system, const Fetch& fetch) {
    Fetched f;
    const Download* d = e.for_system(system);
    if (!d) {
        f.why = "the mod list has no download of it for this system";
        return f;
    }
    update::Response r = get_checked(d->url, kDownloadMax, fetch);
    if (!r.ok) {
        f.why = "could not download it (" + (r.error.empty() ? std::string("no answer") : r.error) + ")";
        return f;
    }
    if (r.status != 200) {
        f.why = "could not download it (HTTP " + std::to_string(r.status) + ")";
        return f;
    }
    if (sha256_hex(r.body.data(), r.body.size()) != d->sha256) {
        f.why = "the download does not match the SHA-256 in the mod list: it was damaged on the way, or changed since the port's maintainer checked it";
        return f;
    }
    f.ok = true;
    f.bytes = std::move(r.body);
    return f;
}

b3mod::InstallResult install_bytes(const Entry& e, const std::string& bytes, const fs::path& work, const fs::path& mods_root, bool replace) {
    b3mod::InstallResult r;
    if (!b3mod::valid_id(e.id)) {   // (the file's name below is the id)
        r.errors.push_back("not a valid mod id: " + e.id);
        return r;
    }
    std::error_code ec;
    fs::create_directories(work, ec);
    const fs::path file = work / b3io::u8path(e.id + ".zip");
    std::string why;
    if (!b3io::write_synced(file, bytes, &why, false)) {
        r.errors.push_back("could not write the download: " + why);
        return r;
    }
    b3mod::InstallOptions opt;
    opt.replace = replace;
    opt.accept = [&e](const b3mod::Manifest& m) { return check_manifest(e, m); };
    r = b3mod::install_archive(file, mods_root, opt);
    fs::remove(file, ec);
    return r;
}

}  // namespace b3launcher::getmods
