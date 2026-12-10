// hdpack.cpp -- see hdpack.h
#include "hdpack.h"

#include "getmods.h"         // allowed_host, get_checked: GET MODS' own checks of each address
#include "b3mod/archive.h"   // remove_tree: a folder removed without following a link
#include "b3port/fileio.h"
#include "../native/sha256.h"

#include <cctype>
#include <cstdio>
#include <memory>
#include <system_error>
#include <vector>

namespace b3launcher::hdpack {

namespace {

std::string mb(std::uint64_t b) { return std::to_string((b + (1u << 19)) >> 20) + " MB"; }

bool allowed_or_loopback(std::string_view url) {
    return getmods::allowed_host(url) || update::loopback_http_url(std::string(url));
}

using File = std::unique_ptr<std::FILE, int (*)(std::FILE*)>;

// The file's SHA-256, read a MB at a time (cancel and progress between)
std::string file_sha256(const fs::path& p, const Options& o, bool& cancelled) {
    cancelled = false;
    File f(b3io::fopen(p, "rb"), std::fclose);
    if (!f) return {};
    b3native::Sha256 h;
    std::vector<char> buf(std::size_t(1) << 20);
    Progress pr;
    pr.step = Step::kChecking;
    std::error_code ec;
    pr.total = fs::file_size(p, ec);
    for (;;) {
        if (o.cancel && o.cancel->load()) {
            cancelled = true;
            return {};
        }
        const std::size_t n = std::fread(buf.data(), 1, buf.size(), f.get());
        if (n) h.update(buf.data(), n);
        pr.done += n;
        if (o.progress && (n < buf.size() || (pr.done & ((std::uint64_t(16) << 20) - 1)) == 0)) o.progress(pr);
        if (n < buf.size()) break;
    }
    if (std::ferror(f.get())) return {};
    return b3native::sha256_hex(h.digest());
}

std::string lower(std::string_view s) {
    std::string o(s);
    for (char& c : o) c = char(std::tolower(static_cast<unsigned char>(c)));
    return o;
}

}  // namespace

bool url_ready(std::string_view url) {
    return getmods::allowed_host(url);
}

std::string url_in_use() {
    if (const auto v = b3io::getenv(kUrlEnv); v && getmods::allowed_host(*v)) return *v;
    return kUrl;
}

fs::path default_install(const fs::path& pref) { return pref / "hd-pack"; }
fs::path pack_dir(const fs::path& install) { return install / kFolderName; }

fs::path install_from_choice(const fs::path& chosen) {
    fs::path p = chosen;
    if (!p.empty() && !p.has_filename()) p = p.parent_path();   // (a trailing separator)
    if (lower(b3io::u8string(p.filename())) == lower(kFolderName) && p.has_parent_path()) return p.parent_path();
    return p;
}

fs::path part_file(const fs::path& install, std::string_view sha256) {
    return install / b3io::u8path(".hd-pack-" + lower(sha256.substr(0, 12)) + ".7z.part");
}

std::uint64_t part_bytes(const fs::path& install, std::string_view sha256) {
    std::error_code ec;
    const fs::path p = part_file(install, sha256);
    if (!fs::is_regular_file(p, ec)) return 0;
    const std::uint64_t n = fs::file_size(p, ec);
    return ec ? 0 : n;
}

std::uint64_t free_bytes(const fs::path& dir) {
    std::error_code ec;
    fs::path p = dir;
    while (!p.empty() && !fs::exists(p, ec)) {
        const fs::path up = p.parent_path();
        if (up == p) break;
        p = up;
    }
    const fs::space_info s = fs::space(p.empty() ? fs::path(".") : p, ec);
    return ec ? 0 : std::uint64_t(s.available);
}

std::string space_problem(std::uint64_t avail, std::uint64_t need) {
    if (!avail || avail >= need + kSpareBytes) return {};
    return "not enough free space on that disk (" + mb(need + kSpareBytes) + " needed, " + mb(avail) + " free)";
}

Result download(const fs::path& install, const Options& o) {
    Result r;
    std::error_code ec;
    fs::create_directories(install, ec);
    if (!fs::is_directory(install, ec)) {
        r.why = "cannot create the folder " + b3io::u8string(install);
        return r;
    }
    const fs::path part = part_file(install, o.sha256);
    std::uint64_t have = part_bytes(install, o.sha256);
    if (have > o.bytes) {   // (not this file's: started over)
        fs::remove(part, ec);
        have = 0;
    }
    const auto avail = [&]() { return o.free ? o.free(install) : free_bytes(install); };
    if (const std::string w = space_problem(avail(), o.bytes - have + o.unpacked); !w.empty()) {
        r.why = w;
        r.kept = have;
        return r;
    }
    Progress pr;
    pr.step = Step::kAsking;
    pr.done = have;
    pr.total = o.bytes;
    if (o.progress) o.progress(pr);
    if (have < o.bytes) {
        File f(b3io::fopen(part, have ? "ab" : "wb"), std::fclose);
        if (!f) {
            r.why = "cannot write " + b3io::u8string(part);
            return r;
        }
        bool too_large = false, restarted = false, write_failed = false;
        std::uint64_t shown = have;
        const update::StreamWrite write = [&](int status, const char* p, std::size_t n) {
            if (status == 200 && have && !restarted) {   // the whole file again (the server does not continue one): from its start
                f.reset(b3io::fopen(part, "wb"));
                have = 0;
                if (!f) return write_failed = true, false;
            }
            restarted = true;
            if (n > o.bytes - have) return too_large = true, false;
            if (std::fwrite(p, 1, n, f.get()) != n) return write_failed = true, false;
            have += n;
            pr.step = Step::kDownloading;
            pr.done = have;
            if (o.progress && (have - shown >= (std::uint64_t(1) << 20) || have == o.bytes)) {
                shown = have;
                o.progress(pr);
            }
            return true;
        };
        const Get get = o.get ? o.get : Get([&o](const std::string& url, std::uint64_t from, const update::StreamWrite& w) {
            return update::https_stream(url, o.user_agent, from, w, o.cancel, o.loopback);
        });
        const getmods::Fetch fetch = [&](const std::string& url, std::size_t) { return get(url, have, write); };
        const update::Response resp = getmods::get_checked(o.url, 0, fetch, o.loopback ? allowed_or_loopback : getmods::allowed_host);
        const bool closed = f && std::fclose(f.release()) == 0;
        if (o.cancel && o.cancel->load()) {
            r.cancelled = true;
            r.kept = part_bytes(install, o.sha256);
            return r;
        }
        if (too_large) {
            fs::remove(part, ec);
            r.why = "the download is larger than the pack should be: it was deleted";
            return r;
        }
        if (write_failed || !closed) {
            r.why = "cannot write " + b3io::u8string(part) + " (is the disk full?)";
            r.kept = part_bytes(install, o.sha256);
            return r;
        }
        if (!resp.ok) {
            r.why = "the download stopped (" + (resp.error.empty() ? std::string("no answer") : resp.error) + ")";
            r.kept = part_bytes(install, o.sha256);
            return r;
        }
        if (resp.status == 416) fs::remove(part, ec);   // (a part the server does not know: started over next time)
        if (resp.status != 200 && resp.status != 206) {
            r.why = "the download failed (HTTP " + std::to_string(resp.status) + ")";
            r.kept = part_bytes(install, o.sha256);
            return r;
        }
        if (have != o.bytes) {
            r.why = "the download ended early (" + mb(have) + " of " + mb(o.bytes) + ")";
            r.kept = part_bytes(install, o.sha256);
            return r;
        }
    }
    bool cancelled = false;
    const std::string sum = file_sha256(part, o, cancelled);
    if (cancelled) {
        r.cancelled = true;
        r.kept = part_bytes(install, o.sha256);
        return r;
    }
    if (sum.empty()) {
        r.why = "cannot read " + b3io::u8string(part);
        r.kept = part_bytes(install, o.sha256);
        return r;
    }
    if (sum != lower(o.sha256)) {
        fs::remove(part, ec);
        r.why = "the download does not match the pack the port checked (its SHA-256): it was damaged on the way, or changed. It was deleted";
        return r;
    }
    r.ok = true;
    r.dir = part;
    r.bytes = o.bytes;
    return r;
}

Result unpack(const fs::path& archive, const fs::path& install, const Options& o) {
    Result r;
    std::error_code ec;
    sevenzip::Archive a;
    std::string why;
    if (!sevenzip::read(archive, a, &why, o.limits)) {
        r.why = "the pack cannot be unpacked: " + why;
        return r;
    }
    if (const std::string w = space_problem(o.free ? o.free(install) : free_bytes(install), a.total); !w.empty()) {
        r.why = w;
        return r;
    }
    const fs::path staging = install / b3io::u8path(std::string(".") + kFolderName + ".partial");
    const fs::path old = install / b3io::u8path(std::string(".") + kFolderName + ".old");
    const fs::path target = pack_dir(install);
    b3mod::remove_tree(staging);   // (a stopped earlier try's)
    sevenzip::Options so;
    so.cancel = o.cancel;
    if (o.progress)
        so.progress = [&o](const sevenzip::Progress& p) {
            Progress pr;
            pr.step = Step::kUnpacking;
            pr.done = p.bytes;
            pr.total = p.total;
            pr.files = p.files;
            pr.of = p.of;
            o.progress(pr);
        };
    bool cancelled = false;
    if (!sevenzip::extract(archive, a, staging, so, &why, &cancelled)) {
        b3mod::remove_tree(staging);
        r.cancelled = cancelled;
        if (!cancelled) r.why = "the pack could not be unpacked: " + why;
        return r;
    }
    const fs::path src = staging / kFolderName;
    if (!fs::is_directory(src, ec)) {
        b3mod::remove_tree(staging);
        r.why = std::string("the archive has no ") + kFolderName + " folder";
        return r;
    }
    if (o.progress) {
        Progress pr;
        pr.step = Step::kPlacing;
        o.progress(pr);
    }
    b3mod::remove_tree(old);
    const bool had = fs::exists(fs::symlink_status(target, ec));
    if (had) {
        fs::rename(target, old, ec);
        if (ec) {
            b3mod::remove_tree(staging);
            r.why = "the pack's folder " + b3io::u8string(target) + " could not be replaced (is a file in it open?)";
            return r;
        }
    }
    fs::rename(src, target, ec);
    if (ec) {
        if (had) fs::rename(old, target, ec);
        b3mod::remove_tree(staging);
        r.why = "the pack could not be put in place in " + b3io::u8string(install);
        return r;
    }
    b3mod::remove_tree(old);
    b3mod::remove_tree(staging);
    r.ok = true;
    r.dir = target;
    r.files = a.files;
    r.bytes = a.total;
    r.replaced = had;
    return r;
}

Result install(const fs::path& install, const Options& o) {
    Result d = download(install, o);
    if (!d.ok) return d;
    Result r = unpack(d.dir, install, o);
    std::error_code ec;
    if (r.ok) fs::remove(d.dir, ec);
    else r.kept = part_bytes(install, o.sha256);
    return r;
}

}  // namespace b3launcher::hdpack
