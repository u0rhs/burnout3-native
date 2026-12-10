// whatsnew: the launcher's WHAT'S NEW page without SDL (src/b3launcher/notes.h): the release notes' Markdown subset,
// the addresses a link may open, text from elsewhere cleaned, the first start after an update, and this release's own
// notes file read as the page reads it.
#include "test.h"

#include "../src/b3launcher/notes.h"

#include <fstream>
#include <iterator>
#include <sstream>

using namespace b3launcher::notes;

TEST(inline_marks) {
    auto v = parse_inline("A **bold** word, `code` and [the page](https://github.com/a/b) and <https://x.org/y>.");
    CHECK(v.size() == 9);
    CHECK(v[0] == (Span{"A ", false, false, ""}));
    CHECK(v[1] == (Span{"bold", true, false, ""}));
    CHECK(v[3] == (Span{"code", false, true, ""}));
    CHECK(v[5] == (Span{"the page", false, false, "https://github.com/a/b"}));
    CHECK(v[7] == (Span{"https://x.org/y", false, false, "https://x.org/y"}));
    CHECK(plain(v) == "A bold word, code and the page and https://x.org/y.");
    // __ as bold, but not inside a word; a backslash keeps a mark; an unclosed ` or [ stays as text
    v = parse_inline("__Off__ snake__case \\*not\\* `open [half](");
    CHECK(v.size() == 2 && v[0].bold && v[0].text == "Off" && plain(v) == "Off snake__case *not* `open [half](");
    // a bare address, without the sentence's last mark; http is a link too (not opened: open_address)
    v = parse_inline("See https://example.org/a. Or http://x.org");
    CHECK(v.size() == 4 && v[1].url == "https://example.org/a" && v[2].text == ". Or " && v[3].url == "http://x.org");
    // bold around a link: the link keeps the bold
    v = parse_inline("**[x](notes-1.5.0.md)**");
    CHECK(v.size() == 1 && v[0].bold && v[0].url == "notes-1.5.0.md" && v[0].text == "x");
    // parentheses inside an address
    v = parse_inline("[w](https://en.wikipedia.org/wiki/A_(b)) and [x](javascript:alert(1)).");
    CHECK(v.size() == 4 && v[0].url == "https://en.wikipedia.org/wiki/A_(b)" && v[2].url == "javascript:alert(1)" && v[3].text == ".");
    // HTML stays text
    CHECK(plain(parse_inline("<b>hi</b> <img src=x onerror=alert(1)>")) == "<b>hi</b> <img src=x onerror=alert(1)>");
}

TEST(blocks) {
    const auto b = parse("# Title\n\nOne line\nand the next.\n\n## Fixed ##\n\n- **A fix.** Its words\n  go on here.\n"
                         "  - nested\n* star\n1. first\n12) twelfth\n\n---\n> quoted\n```\ncode **not bold**\n\n```\nend\r\n");
    CHECK(b.size() == 13);
    CHECK(b[0].kind == Kind::kHeading && b[0].level == 1 && plain(b[0].spans) == "Title");
    CHECK(b[1].kind == Kind::kParagraph && plain(b[1].spans) == "One line and the next.");
    CHECK(b[2].kind == Kind::kHeading && b[2].level == 2 && plain(b[2].spans) == "Fixed");
    CHECK(b[3].kind == Kind::kItem && b[3].level == 0 && b[3].marker.empty() && b[3].spans[0].bold && plain(b[3].spans) == "A fix. Its words go on here.");
    CHECK(b[4].kind == Kind::kItem && b[4].level == 1 && plain(b[4].spans) == "nested");
    CHECK(b[5].kind == Kind::kItem && plain(b[5].spans) == "star");
    CHECK(b[6].kind == Kind::kItem && b[6].marker == "1." && plain(b[6].spans) == "first");
    CHECK(b[7].kind == Kind::kItem && b[7].marker == "12)" && plain(b[7].spans) == "twelfth");
    CHECK(b[8].kind == Kind::kRule && b[8].spans.empty());
    CHECK(b[9].kind == Kind::kParagraph && plain(b[9].spans) == "quoted");
    CHECK(b[10].kind == Kind::kCode && b[10].spans.size() == 1 && b[10].spans[0].code && b[10].spans[0].text == "code **not bold**");
    CHECK(b[11].kind == Kind::kCode && b[11].spans.size() == 1 && b[11].spans[0].text.empty());   // (an empty code line kept)
    CHECK(b[12].kind == Kind::kParagraph && plain(b[12].spans) == "end");
    CHECK(parse("").empty() && parse("\n\n   \n").empty());
    CHECK(parse("#nospace").size() == 1 && parse("#nospace")[0].kind == Kind::kParagraph);
    CHECK(parse("a\nb\nc", 2).size() == 1);
    std::string many;
    for (int k = 0; k < 50; ++k) many += "- x\n";
    CHECK(parse(many, 10).size() == 10);
    CHECK(links(parse("[a](https://a.org) [b](https://a.org) https://b.org")) == (std::vector<std::string>{"https://a.org", "https://b.org"}));
}

TEST(addresses) {
    CHECK(open_address("https://github.com/u0rhs/burnout3-native/releases") == "https://github.com/u0rhs/burnout3-native/releases");
    for (const char* bad : {"http://x.org", "javascript:alert(1)", "file:///etc/passwd", "mailto:a@b.c", "https://", "https://a b", "ftp://x", "",
                            "https://x.org/\"onload", "data:text/html,hi"})
        CHECK(open_address(bad).empty() && open_address(bad, kNotesBase).empty());
    CHECK(open_address("notes-1.5.0.md").empty());   // relative: only with a base
    CHECK(open_address("notes-1.5.0.md", kNotesBase) == std::string(kNotesBase) + "notes-1.5.0.md");
    CHECK(open_address("../../etc", kNotesBase).empty() && open_address("/x", kNotesBase).empty() && open_address("#top", kNotesBase).empty() &&
          open_address("a/./b", kNotesBase).empty() && open_address("x.md", "http://a.org/").empty() && open_address("x.md", "https://a.org").empty());
}

TEST(clean_text_from_elsewhere) {
    CHECK(clean_text("a\r\nb\tc\x01\x1b[31md\x7f", 100) == "a\nb    c[31md");
    CHECK(clean_text("caf\xC3\xA9 \xC3 \xE2\x82\xAC \xC0\xAF \xED\xA0\x80 \xF0\x9F\x8F\x81", 100) == "caf\xC3\xA9  \xE2\x82\xAC   \xF0\x9F\x8F\x81");
    CHECK(clean_text("\xC3\xA9\xC3\xA9", 3) == "\xC3\xA9");   // cut at a character
    CHECK(clean_text("line one\nline two\nline three", 22) == "line one\nline two\n");   // then at a line
}

TEST(versions_and_first_start) {
    CHECK(base_version("1.5.1+3eff5754-dirty") == "1.5.1" && base_version("v1.6.0") == "1.6.0" && base_version("1.6.0-rc.1") == "1.6.0-rc.1");
    CHECK(!mark_after_update(false, "", "1.6.0"));            // a fresh install: no mark
    CHECK(mark_after_update(true, "", "1.6.0"));              // a launcher.ini from before WHAT'S NEW: an update
    CHECK(mark_after_update(true, "1.5.1", "1.6.0+abc"));
    CHECK(!mark_after_update(true, "1.6.0", "1.6.0+abc"));    // seen already (a rebuild of the same version too)
    CHECK(!mark_after_update(true, "1.6.0", ""));
}

TEST(earlier_releases_files) {   // whatsnew2
    CHECK(notes_file_version("notes-1.4.0.md") == "1.4.0" && notes_file_version("notes-1.10.2.md") == "1.10.2");
    CHECK(notes_file_version("notes-.md").empty() && notes_file_version("notes-1..2.md").empty() && notes_file_version("notes-1.2.md.bak").empty());
    CHECK(notes_file_version("notes-1.2.").empty() && notes_file_version("notes-1.2-rc.md").empty() && notes_file_version("RELEASING.md").empty());
    CHECK(notes_file_version("notes-1.2..md").empty() && notes_file_version("fact-sheet.md").empty());
    CHECK(compare_versions("1.10.0", "1.9.2") > 0 && compare_versions("1.5.0", "1.5.1") < 0 && compare_versions("1.5", "1.5.0") == 0);
    CHECK(compare_versions("1.6.0-rc.1", "1.6.0") < 0 && compare_versions("1.6.0", "1.6.0") == 0 && compare_versions("2.0.0", "1.99.99") > 0);
}

TEST(earlier_releases_shipped) {   // (run from the repo root, as make test does) every docs/release notes file parses
    for (const char* v : {"1.1.0", "1.2.0", "1.2.1", "1.3.0", "1.4.0", "1.5.0", "1.5.1"}) {
        std::ifstream f(std::string("docs/release/notes-") + v + ".md", std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), {});
        CHECK(!text.empty() && text.size() <= kMaxBytes && parse(clean_text(text, kMaxBytes)).size() >= 3);
    }
}

TEST(this_releases_notes) {   // (run from the repo root, as make test does)
    std::ifstream vf("VERSION");
    std::string ver;
    std::getline(vf, ver);
    std::ifstream f("docs/release/notes-" + base_version(ver) + ".md", std::ios::binary);
    CHECK(f.good());
    std::stringstream ss;
    ss << f.rdbuf();
    const auto b = parse(clean_text(ss.str(), kMaxBytes));
    CHECK(b.size() >= 3 && b[0].kind == Kind::kHeading && plain(b[0].spans).find(base_version(ver)) != std::string::npos);
    for (const std::string& u : links(b)) CHECK(!open_address(u, kNotesBase).empty());   // each link of the shipped notes opens
}

TEST_MAIN("test_launcher_notes: the WHAT'S NEW page's release notes (src/b3launcher/notes.h)")
