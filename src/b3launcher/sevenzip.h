// sevenzip.h -- hdpackdl: a .7z archive read and unpacked with the port's own code (no SDL, no external tool;
// tests/test_launcher_hdpack.cpp). The launcher's HD Textures page unpacks the HD texture pack it downloads with it.
//
// What it reads (7-Zip's 7zFormat.txt): the signature header and its CRC, the header (plain, or packed: "encoded"
// with LZMA / LZMA2, its CRC checked), every folder with one coder: Copy, LZMA or LZMA2 (the LZMA SDK's LzmaDec, the
// copy libchdr bundles; LZMA2's chunks on top of it here), each file's CRC-32 checked as it is written. A folder is
// unpacked as a stream (one solid folder of gigabytes needs only its dictionary in memory, not the folder).
// What it refuses, before anything is written: other methods (BCJ, BCJ2, PPMd, ...: named), encryption, more than
// one coder in a folder, "anti" items, a link (a Unix symbolic link's mode, a Windows reparse point), a name that is
// absolute, has a drive, "..", ".", an empty part, a control character or a ':' (no file outside the folder it is
// unpacked into, no alternate data streams), a name given twice (letter case ignored, as Windows and macOS do),
// more than Limits::max_items items or Limits::max_total bytes, a dictionary over Limits::max_dict.
#ifndef B3LAUNCHER_SEVENZIP_H
#define B3LAUNCHER_SEVENZIP_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace b3launcher::sevenzip {

namespace fs = std::filesystem;

struct Limits {
    std::uint64_t max_total = std::uint64_t(8) << 30;   // the items' sizes together
    std::size_t max_items = 200000;
    std::uint64_t max_header = std::uint64_t(64) << 20;   // the header, packed and unpacked
    std::uint32_t max_dict = std::uint32_t(1) << 28;      // an LZMA / LZMA2 dictionary (256 MB)
};

struct Item {
    std::string name;            // UTF-8, '/' between its parts (as checked by check_name)
    std::uint64_t size = 0;
    bool dir = false;
    bool has_crc = false;
    std::uint32_t crc = 0;
    int folder = -1;             // the folder its bytes are in (-1: none: a folder or an empty file)
};
struct Folder {
    std::string method;          // the coder's id bytes
    std::string props;
    std::uint64_t pack_pos = 0;  // from the file's start
    std::uint64_t pack_size = 0;
    std::uint64_t unpack_size = 0;
    bool has_crc = false;
    std::uint32_t crc = 0;
};
struct Archive {
    std::vector<Item> items;     // in the archive's order (a folder's files in the order its stream holds them)
    std::vector<Folder> folders;
    std::uint64_t total = 0;     // the items' sizes together
    std::size_t files = 0;       // items that are files (empty ones included)
};

// The header of `file`, checked as above. False (why, in a few words) when it is not a 7z archive, is damaged, or has
// something refused.
bool read(const fs::path& file, Archive& a, std::string* why = nullptr, const Limits& limits = {});

// "" when `name` (UTF-8, '/' or '\' between parts) may be unpacked inside a folder, else why not
std::string check_name(std::string_view name);

struct Progress {
    std::uint64_t bytes = 0, total = 0;   // bytes written of the items' total
    std::size_t files = 0, of = 0;        // files written of Archive::files
};
struct Options {
    const std::atomic<bool>* cancel = nullptr;           // checked between pieces of at most 1 MB
    std::function<void(const Progress&)> progress;       // after each file, and every few MB
};
// Every item of `a` (read from `file`) written into `out` (created; it must hold none of the names yet). False (why)
// at the first problem: a CRC that does not match, the data cut short or damaged, a file that cannot be written,
// cancelled (*cancelled set). What was written stays: the caller unpacks into a folder of its own and removes it.
bool extract(const fs::path& file, const Archive& a, const fs::path& out, const Options& o = {}, std::string* why = nullptr,
             bool* cancelled = nullptr);

// CRC-32 (the zip / 7z one), continued from `crc` (0 to start)
std::uint32_t crc32(std::uint32_t crc, const void* data, std::size_t len);

}  // namespace b3launcher::sevenzip

#endif
