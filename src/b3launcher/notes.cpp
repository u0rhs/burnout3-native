// notes.cpp -- whatsnew: the release notes' Markdown subset (notes.h)
#include "notes.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace b3launcher::notes {

namespace {

std::string_view trim_right(std::string_view s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}
std::size_t indent_of(std::string_view s) {
    std::size_t n = 0;
    while (n < s.size() && s[n] == ' ') ++n;
    return n;
}
bool starts(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }

void add(std::vector<Span>& out, Span s) {
    if (s.text.empty()) return;
    if (!out.empty() && out.back().bold == s.bold && out.back().code == s.code && out.back().url == s.url && s.url.empty()) {
        out.back().text += s.text;
        return;
    }
    out.push_back(std::move(s));
}

// a bare address's end: up to a space, without the sentence's last mark ("see https://x.org/a." -> ".../a")
std::size_t address_end(std::string_view s, std::size_t at) {
    std::size_t e = at;
    while (e < s.size() && s[e] != ' ' && s[e] != '<' && s[e] != '>' && s[e] != '"') ++e;
    while (e > at && std::string_view(".,;:!?)'").find(s[e - 1]) != std::string_view::npos) --e;
    return e;
}

}  // namespace

std::vector<Span> parse_inline(std::string_view s) {
    std::vector<Span> out;
    bool bold = false;
    std::string run;
    auto flush = [&]() {
        add(out, Span{run, bold, false, {}});
        run.clear();
    };
    for (std::size_t k = 0; k < s.size();) {
        const char c = s[k];
        if (c == '\\' && k + 1 < s.size() && std::string_view("\\`*_[]()<>#+-.!|{}").find(s[k + 1]) != std::string_view::npos) {
            run += s[k + 1];
            k += 2;
            continue;
        }
        if ((c == '*' || c == '_') && k + 1 < s.size() && s[k + 1] == c) {   // ** / __ (a __ inside a word stays: snake__case)
            const bool word_before = k > 0 && (std::isalnum(static_cast<unsigned char>(s[k - 1])) != 0);
            const bool word_after = k + 2 < s.size() && (std::isalnum(static_cast<unsigned char>(s[k + 2])) != 0);
            if (c == '*' || !(word_before && word_after)) {
                flush();
                bold = !bold;
                k += 2;
                continue;
            }
        }
        if (c == '`') {
            const std::size_t e = s.find('`', k + 1);
            if (e != std::string_view::npos) {
                flush();
                add(out, Span{std::string(s.substr(k + 1, e - k - 1)), bold, true, {}});
                k = e + 1;
                continue;
            }
        }
        if (c == '[') {   // [text](address)
            const std::size_t close = s.find("](", k + 1);
            std::size_t end = std::string_view::npos;   // the ')' that closes it (parentheses inside kept: a(b))
            if (close != std::string_view::npos)
                for (std::size_t q = close + 2, depth = 0; q < s.size(); ++q) {
                    if (s[q] == '(') ++depth;
                    else if (s[q] == ')' && depth-- == 0) {
                        end = q;
                        break;
                    }
                }
            if (close != std::string_view::npos && end != std::string_view::npos && s.substr(k + 1, close - k - 1).find('[') == std::string_view::npos) {
                std::string_view url = s.substr(close + 2, end - close - 2);
                if (const std::size_t sp = url.find(' '); sp != std::string_view::npos) url = url.substr(0, sp);   // [a](url "title")
                flush();
                std::string label;
                for (const Span& in : parse_inline(s.substr(k + 1, close - k - 1))) label += in.text;
                add(out, Span{label.empty() ? std::string(url) : label, bold, false, std::string(url)});
                k = end + 1;
                continue;
            }
        }
        if (c == '<' && starts(s.substr(k + 1), "https://")) {   // <https://...>
            const std::size_t e = s.find('>', k);
            if (e != std::string_view::npos && s.substr(k, e - k).find(' ') == std::string_view::npos) {
                flush();
                const std::string url(s.substr(k + 1, e - k - 1));
                add(out, Span{url, bold, false, url});
                k = e + 1;
                continue;
            }
        }
        if (c == 'h' && (starts(s.substr(k), "https://") || starts(s.substr(k), "http://")) && (k == 0 || s[k - 1] == ' ' || s[k - 1] == '(')) {
            const std::size_t e = address_end(s, k);
            flush();
            const std::string url(s.substr(k, e - k));
            add(out, Span{url, bold, false, url});
            k = e;
            continue;
        }
        run += c;
        ++k;
    }
    flush();
    return out;
}

std::vector<Block> parse(std::string_view md, std::size_t max_blocks) {
    std::vector<Block> out;
    std::string text;            // the paragraph or item being read (its lines joined)
    Block cur;
    bool open = false, fence = false;
    auto close = [&]() {
        if (open && out.size() < max_blocks) {
            cur.spans = parse_inline(text);
            if (!cur.spans.empty()) out.push_back(cur);
        }
        open = false;
        text.clear();
    };
    auto start = [&](Kind k, int level, std::string marker, std::string_view first) {
        close();
        cur = Block{k, level, std::move(marker), {}};
        open = true;
        text = std::string(first);
    };
    std::size_t at = 0;
    while (at <= md.size() && out.size() < max_blocks) {
        const std::size_t nl = std::min(md.find('\n', at), md.size());
        std::string line(md.substr(at, nl - at));
        at = nl + 1;
        line.erase(std::remove(line.begin(), line.end(), '\r'), line.end());
        for (std::size_t p = 0; (p = line.find('\t', p)) != std::string::npos;) line.replace(p, 1, "    ");
        const std::string_view l = trim_right(line);
        const std::size_t ind = indent_of(l);
        const std::string_view body = l.substr(ind);
        if (starts(body, "```") || starts(body, "~~~")) {
            close();
            fence = !fence;
            if (nl >= md.size()) break;
            continue;
        }
        if (fence) {   // code: each line as it is
            out.push_back(Block{Kind::kCode, 0, {}, {Span{std::string(l), false, true, {}}}});
            if (nl >= md.size()) break;
            continue;
        }
        if (body.empty()) {
            close();
            if (nl >= md.size()) break;
            continue;
        }
        std::size_t hashes = 0;
        while (hashes < body.size() && body[hashes] == '#') ++hashes;
        if (ind < 4 && hashes >= 1 && hashes <= 6 && (hashes == body.size() || body[hashes] == ' ')) {
            std::string_view h = trim_right(body.substr(hashes));
            while (!h.empty() && h.back() == '#') h.remove_suffix(1);   // "## Title ##"
            start(Kind::kHeading, int(hashes), {}, trim_right(h.substr(indent_of(h))));
            close();
        } else if (ind < 4 && body.size() >= 3 && (body.find_first_not_of('-') == std::string_view::npos || body.find_first_not_of('*') == std::string_view::npos ||
                                                    body.find_first_not_of('_') == std::string_view::npos)) {
            close();
            if (out.size() < max_blocks) out.push_back(Block{Kind::kRule, 0, {}, {}});
        } else if (body.size() >= 2 && (body[0] == '-' || body[0] == '*' || body[0] == '+') && body[1] == ' ') {
            start(Kind::kItem, int(std::min<std::size_t>(ind / 2, 3)), {}, body.substr(2 + indent_of(body.substr(2))));
        } else if (std::size_t d = body.find_first_not_of("0123456789");
                   d != std::string_view::npos && d >= 1 && d <= 3 && d + 1 < body.size() && (body[d] == '.' || body[d] == ')') && body[d + 1] == ' ') {
            start(Kind::kItem, int(std::min<std::size_t>(ind / 2, 3)), std::string(body.substr(0, d + 1)), body.substr(d + 2 + indent_of(body.substr(d + 2))));
        } else {
            std::string_view t = body;
            if (starts(t, ">")) {   // a quote: as a paragraph
                t.remove_prefix(1);
                t = t.substr(indent_of(t));
            }
            if (!open) start(Kind::kParagraph, 0, {}, t);
            else text += " " + std::string(t);   // the next line of a paragraph or an item
        }
        if (nl >= md.size()) break;
    }
    close();
    return out;
}

std::string plain(const std::vector<Span>& spans) {
    std::string s;
    for (const Span& p : spans) s += p.text;
    return s;
}

std::vector<std::string> links(const std::vector<Block>& blocks) {
    std::vector<std::string> v;
    std::set<std::string> seen;
    for (const Block& b : blocks)
        for (const Span& s : b.spans)
            if (!s.url.empty() && seen.insert(s.url).second) v.push_back(s.url);
    return v;
}

std::string open_address(std::string_view url, std::string_view base) {
    for (unsigned char c : url)
        if (c <= 0x20 || c == 0x7F || c == '"' || c == '<' || c == '>' || c == '\\') return {};
    if (url.empty()) return {};
    if (starts(url, "https://")) return url.size() > 8 ? std::string(url) : std::string();
    if (base.empty() || !starts(base, "https://") || base.back() != '/') return {};
    if (url.find(':') != std::string_view::npos || url[0] == '/' || url[0] == '#' || url[0] == '?') return {};   // a scheme, a host or the page's own part
    for (std::size_t p = 0; p < url.size();) {   // no "." or ".." part
        const std::size_t e = std::min(url.find('/', p), url.size());
        const std::string_view part = url.substr(p, e - p);
        if (part == ".." || part == ".") return {};
        p = e + 1;
    }
    return std::string(base) + std::string(url);
}

std::string clean_text(std::string_view in, std::size_t max_bytes) {
    std::string out;
    out.reserve(std::min(in.size(), max_bytes));
    for (std::size_t k = 0; k < in.size();) {
        const unsigned char c = static_cast<unsigned char>(in[k]);
        std::size_t n = 1;
        if (c >= 0x80) {   // one UTF-8 character, whole and shortest, else dropped
            n = c >= 0xF0 && c <= 0xF4 ? 4 : c >= 0xE0 ? 3 : c >= 0xC2 && c < 0xE0 ? 2 : 0;
            bool ok = n != 0 && k + n <= in.size();
            for (std::size_t q = 1; ok && q < n; ++q) ok = (static_cast<unsigned char>(in[k + q]) & 0xC0) == 0x80;
            if (ok && n == 3) {
                const unsigned char c1 = static_cast<unsigned char>(in[k + 1]);
                ok = !(c == 0xE0 && c1 < 0xA0) && !(c == 0xED && c1 >= 0xA0);   // overlong, surrogates
            }
            if (ok && n == 4) {
                const unsigned char c1 = static_cast<unsigned char>(in[k + 1]);
                ok = !(c == 0xF0 && c1 < 0x90) && !(c == 0xF4 && c1 >= 0x90);
            }
            if (!ok) {
                ++k;
                continue;
            }
        }
        if (out.size() + n > max_bytes) {   // full: cut at the last line
            const std::size_t nl = out.rfind('\n');
            if (nl != std::string::npos && nl > out.size() / 2) out.resize(nl + 1);
            break;
        }
        if (c == '\t') out += "    ";
        else if (c == '\n' || c >= 0x20) {
            if (c != 0x7F) out.append(in.substr(k, n));
        }
        k += n;
    }
    return out;
}

std::string base_version(std::string_view version) {
    std::string_view v = version.substr(0, version.find('+'));
    if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.remove_prefix(1);
    return std::string(v);
}

bool mark_after_update(bool had_config, std::string_view seen_version, std::string_view running) {
    if (!had_config) return false;
    const std::string run = base_version(running);
    return !run.empty() && base_version(seen_version) != run;
}

std::string notes_file_version(std::string_view name) {
    constexpr std::string_view pre = "notes-", post = ".md";
    if (name.size() <= pre.size() + post.size() || name.substr(0, pre.size()) != pre || name.substr(name.size() - post.size()) != post)
        return {};
    const std::string_view v = name.substr(pre.size(), name.size() - pre.size() - post.size());
    bool digit = false;
    for (std::size_t i = 0; i < v.size(); ++i) {
        const char c = v[i];
        if (c >= '0' && c <= '9') digit = true;
        else if (c == '.' && digit && i + 1 < v.size()) digit = false;
        else return {};
    }
    return digit ? std::string(v) : std::string();
}

int compare_versions(std::string_view a, std::string_view b) {
    auto part = [](std::string_view& s, bool& more) {
        long n = 0;
        std::size_t i = 0;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') n = std::min(n * 10 + (s[i++] - '0'), 1000000000L);
        s.remove_prefix(i);
        more = !s.empty() && s[0] == '.';
        if (more) s.remove_prefix(1);
        return n;
    };
    while (true) {
        bool ma = false, mb = false;
        const long x = part(a, ma), y = part(b, mb);
        if (x != y) return x < y ? -1 : 1;
        if (!ma && !mb) break;
    }
    // the same numbers: a suffix ("-rc.1") before the plain release
    if (a.empty() != b.empty()) return a.empty() ? 1 : -1;
    return a < b ? -1 : a > b ? 1 : 0;
}

}  // namespace b3launcher::notes
