// notes.h -- whatsnew: the launcher's WHAT'S NEW page reads release notes written in Markdown (no SDL;
// tests/test_launcher_notes.cpp). Two sources: the running version's notes shipped in the package (WHATS-NEW.md beside
// the launcher, Contents/Resources on macOS: docs/release/notes-<version>.md), and a newer release's notes, the body of
// GitHub's releases/latest answer that the update check already gets (update.h). The second is not ours: it is cleaned
// (clean_text) and shown only as text -- no HTML, no pictures, and each link is listed with its address; only https
// addresses can be opened.
//
// The subset read: headings (# to ######), paragraphs (lines joined), bullets (-, *, +) and numbered items (1. / 1)),
// nested by their indent, rules (---, ***, ___), quotes (> taken off), fenced code (```: each line as code), and inside
// a line **bold** / __bold__, `code`, [text](address), <https://...> and bare https:// addresses; a backslash keeps the
// next mark as it is. Anything else (HTML, tables, pictures) is kept as the text it is.
#ifndef B3LAUNCHER_NOTES_H
#define B3LAUNCHER_NOTES_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace b3launcher::notes {

struct Span {
    std::string text;
    bool bold = false;
    bool code = false;
    std::string url;   // a link: its address as written ("" : not a link)
    bool operator==(const Span&) const = default;
};
enum class Kind : std::uint8_t { kHeading, kParagraph, kItem, kRule, kCode };
struct Block {
    Kind kind = Kind::kParagraph;
    int level = 0;          // kHeading: 1..6; kItem: the nesting depth (0..3)
    std::string marker;     // kItem: "" for a bullet, else its number ("1.")
    std::vector<Span> spans;
    bool operator==(const Block&) const = default;
};

// The blocks of `md` (at most max_blocks; the rest left out)
std::vector<Block> parse(std::string_view md, std::size_t max_blocks = 4000);
// One line's spans (neighbours of one style joined)
std::vector<Span> parse_inline(std::string_view line);
// The spans' text as one string
std::string plain(const std::vector<Span>& spans);
// Every link of the blocks, in order, each address once
std::vector<std::string> links(const std::vector<Block>& blocks);

// The address a link opens: an https address as it is; with `base` (an https folder address ending in '/'), a relative
// one ("notes-1.5.0.md", no scheme, no "..", no leading '/') resolved against it; else "" (not opened: http, mailto,
// javascript, file, ...)
std::string open_address(std::string_view url, std::string_view base = {});

// Text from elsewhere made safe to lay out: CR dropped, tabs as spaces, other control characters and broken UTF-8
// dropped, at most max_bytes (cut at a character, then at a line)
std::string clean_text(std::string_view in, std::size_t max_bytes);

// "1.5.1+3eff5754-dirty" -> "1.5.1" (the build metadata off); the release notes' file is notes-<that>.md
std::string base_version(std::string_view version);
inline constexpr const char* kShippedName = "WHATS-NEW.md";   // the package's copy of docs/release/notes-<version>.md
inline constexpr std::size_t kMaxBytes = 128 * 1024;          // a notes file read (shipped or fetched) at most
// The repository's release notes, for links relative to a shipped notes file
inline constexpr const char* kNotesBase = "https://github.com/u0rhs/burnout3-native/blob/main/docs/release/";

// whatsnew2: the page is not opened by itself; its sidebar entry carries a mark until the page has been shown for the
// running release. launcher.ini's seen_version is the release whose notes were last shown. True (the mark) when an
// earlier launcher.ini exists (`had_config`) and its seen_version is another release (or not there: a launcher from
// before WHAT'S NEW). A fresh install (no launcher.ini) is not marked: the launcher remembers the running release then.
bool mark_after_update(bool had_config, std::string_view seen_version, std::string_view running);

// whatsnew2: the earlier releases' notes, shipped in the folder kShippedFolder (the package's copy of every
// docs/release/notes-<version>.md up to the running one): "notes-1.4.0.md" -> "1.4.0" ("" for any other name)
std::string notes_file_version(std::string_view filename);
// Dotted release numbers compared part by part as numbers ("1.10.0" after "1.9.2"; a missing part is 0, a suffix after
// the numbers ("-rc.1") sorts before the plain release): < 0, 0, > 0
int compare_versions(std::string_view a, std::string_view b);
inline constexpr const char* kShippedFolder = "WHATS-NEW";   // beside WHATS-NEW.md (macOS: in Resources)
inline constexpr std::size_t kMaxOlder = 40;                 // earlier releases' notes read at most

}  // namespace b3launcher::notes

#endif
