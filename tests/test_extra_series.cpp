// customseries (tools/native/extra_series.h): players' car mods as extra cars and the CUSTOM series -- what a car file
// must be, the folder's names and car.ini, the slots and their GtIDs / disc paths, the disc names, the tuning files, the
// steps after the series to its left, the record word and its folder.
#include "test.h"

#include "extra_series.h"
#include "../src/native/disc_alias.h"
#include "../src/b3replay/records.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace b3native;

std::vector<std::uint8_t> bank_file(std::size_t size = 0x9000) {   // the header every bank on the disc has
    std::vector<std::uint8_t> b(size, 0);
    b[0] = 0x09, b[1] = 0x08, b[9] = 0x08, b[12] = 0x2C;
    return b;
}
std::vector<std::uint8_t> car_file(std::uint32_t version, std::uint32_t lods, std::size_t size, bool sound) {
    std::vector<std::uint8_t> b(size, 0);
    auto put = [&](std::size_t o, std::uint32_t v) { for (int k = 0; k < 4; ++k) b[o + std::size_t(k)] = std::uint8_t(v >> (8 * k)); };
    put(0, version);
    put(8, std::uint32_t(size));
    put(0x4C, lods);
    if (sound) put(0x16DC, std::uint32_t(size - 0x200)), put(0x16E0, std::uint32_t(size - 0x100));
    return b;
}

TEST(car_files_the_game_can_load) {
    CHECK(extra_car_file_problem(car_file(0x17, 0x16F0, 0x6E000, true)).empty());
    CHECK(extra_car_file_problem(car_file(0x15, 0x16F0, 0x6E000, true)).empty());   // a mod of an earlier build: the same layout
    CHECK(extra_car_file_problem(car_file(0x15, 0x16E0, 0x6E000, false)).find("prototype") != std::string::npos);
    CHECK(!extra_car_file_problem(car_file(0x18, 0x16F0, 0x6E000, true)).empty());
    CHECK(!extra_car_file_problem(car_file(0x17, 0x1234, 0x6E000, true)).empty());
    CHECK(!extra_car_file_problem(car_file(0x17, 0x16F0, 0x73000, true)).empty());  // past the game's room for a car
    std::vector<std::uint8_t> cut = car_file(0x17, 0x16F0, 0x6E000, true);
    cut.resize(0x6D000);
    CHECK(extra_car_file_problem(cut).find("cut") != std::string::npos);
    std::vector<std::uint8_t> padded = car_file(0x17, 0x16F0, 0x6E000, true);
    padded.resize(0x6E800);   // (a pack's: trailing bytes past the header's size)
    CHECK(extra_car_file_problem(padded).empty());
    CHECK(!extra_car_file_problem(std::vector<std::uint8_t>(0x100, 0)).empty());
    CHECK(extra_car_file_problem(car_file(0x17, 0x17E0, 0x6E000, true)).empty());   // BETA's import: its meshes kept 256-aligned
    CHECK(extra_car_has_sound(car_file(0x17, 0x16F0, 0x6E000, true)));
    CHECK(!extra_car_has_sound(car_file(0x17, 0x16F0, 0x6E000, false)));
}

// carsound (issue #38): a car file with engine sound models at `hi` / `lo` naming the given waves (high: {id, type})
std::vector<std::uint8_t> sound_car(std::size_t size, std::uint32_t hi, const std::vector<std::pair<std::uint64_t, int>>& high,
                                    std::uint32_t lo, const std::vector<std::uint64_t>& low, std::uint8_t fill) {
    std::vector<std::uint8_t> b = car_file(0x17, 0x16F0, size, false);
    for (std::size_t i = 0x1700; i < std::min<std::size_t>(hi, lo); ++i) b[i] = fill;   // the model's own bytes
    auto put = [&](std::size_t o, std::uint32_t v) { for (int k = 0; k < 4; ++k) b[o + std::size_t(k)] = std::uint8_t(v >> (8 * k)); };
    auto model = [&](std::uint32_t m, const std::vector<std::pair<std::uint64_t, int>>& e) {
        put(m + 0x3C, 0x50);   // the entries' offset from the model
        b[m + 0x40] = std::uint8_t(e.size());
        for (std::size_t i = 0; i < e.size(); ++i) {
            for (int k = 0; k < 8; ++k) b[m + 0x50 + 16 * i + std::size_t(k)] = std::uint8_t(e[i].first >> (8 * k));
            b[m + 0x50 + 16 * i + 0xD] = std::uint8_t(e[i].second);
        }
    };
    std::vector<std::pair<std::uint64_t, int>> l;
    for (std::uint64_t id : low) l.push_back({id, 0});
    model(hi, high);
    model(lo, l);
    put(0x16DC, hi);
    put(0x16E0, lo);
    return b;
}

TEST(an_engine_sound_its_donors_banks_hold) {
    const std::uint64_t eng = gtid_compress("eng_5585"), ex = gtid_compress("ex_2441"), turbo = gtid_compress("turbine");
    const std::uint64_t other = gtid_compress("eng_3085"), other_low = gtid_compress("ex_2410");
    // the donor: high {none, turbo, eng, ex}, low {eng, ex}
    const auto donor = sound_car(0x6E000, 0x6BDE0, {{0, 1}, {turbo, 2}, {eng, 0}, {ex, 0}}, 0x6D9F0, {eng, ex}, 0xDD);
    CHECK((extra_sound_waves(donor, true) == std::vector<std::uint64_t>{eng, ex}));   // real voices only
    CHECK((extra_sound_waves(donor, false) == std::vector<std::uint64_t>{eng, ex}));
    CHECK(extra_sound_waves(car_file(0x17, 0x16F0, 0x6E000, false), true).empty());
    // the donor's own models, or some of their waves: they fit; a turbo the donor lacks has the game's fallback
    CHECK(extra_sound_fits_donor(donor, donor));
    CHECK(extra_sound_fits_donor(sound_car(0x6C000, 0x6A000, {{eng, 0}, {gtid_compress("turbo2"), 2}}, 0x6B000, {ex}, 0xCC), donor));
    // another car's models (#38: a prototype's SUPR/CAR4 with SUPR/CAR10's banks): high or low alone is enough
    CHECK(!extra_sound_fits_donor(sound_car(0x6C000, 0x6A000, {{other, 0}, {eng, 0}}, 0x6B000, {eng}, 0xCC), donor));
    CHECK(!extra_sound_fits_donor(sound_car(0x6C000, 0x6A000, {{eng, 0}}, 0x6B000, {other_low}, 0xCC), donor));
    CHECK(extra_sound_fits_donor(car_file(0x17, 0x16F0, 0x6E000, false), donor));   // none: the donor's are added
    // a model past the file: no waves read, and it does not fit (the review's: an unreadable model is not "fits")
    auto cut = donor;
    cut[0x6BDE0 + 0x3C] = 0xF0, cut[0x6BDE0 + 0x3D] = 0xFF;
    bool readable = true;
    CHECK(extra_sound_waves(cut, true, &readable).empty() && !readable && !extra_sound_fits_donor(cut, donor));
    auto back = donor;   // the entries' offset negative (signed, as extra_sound_block reads it): before the model
    for (int k = 0, v = -0x40; k < 4; ++k) back[0x6BDE0 + 0x3C + std::size_t(k)] = std::uint8_t(unsigned(v) >> (8 * k));
    CHECK(extra_sound_waves(back, true, &readable).empty() && !readable && !extra_sound_fits_donor(back, donor));
    auto low_past = donor;   // a model offset past the file
    for (int k = 0, v = 0x7F000; k < 4; ++k) low_past[0x16E0 + std::size_t(k)] = std::uint8_t(v >> (8 * k));
    CHECK(!extra_sound_fits_donor(low_past, donor));
    CHECK(extra_sound_waves(donor, false, &readable).size() == 2 && readable);

    // the car with the donor's models in their place: the whole car kept, the donor's block appended (moved: every
    // pointer in it is relative), the two offsets pointing there
    const auto car = sound_car(0x6C000, 0x6A000, {{other, 0}}, 0x6B000, {other_low}, 0xCC);
    std::size_t from = 0;
    CHECK(extra_sound_block(donor, &from) && from == 0x6BDE0);
    const std::size_t block = 0x6E000 - 0x6BDE0;
    const auto m = extra_donor_sound(car, donor);
    CHECK(m.size() == 0x6C000 + block);
    CHECK(std::equal(car.begin(), car.begin() + 0x16DC, m.begin()) && std::equal(car.begin() + 0x16E4, car.end(), m.begin() + 0x16E4));
    CHECK(std::equal(donor.begin() + 0x6BDE0, donor.end(), m.begin() + 0x6C000));
    auto u32 = [](const std::vector<std::uint8_t>& b, std::size_t o) {
        return std::uint32_t(b[o]) | std::uint32_t(b[o + 1]) << 8 | std::uint32_t(b[o + 2]) << 16 | std::uint32_t(b[o + 3]) << 24;
    };
    CHECK(u32(m, 0x16DC) == 0x6C000 && u32(m, 0x16E0) == 0x6C000 + (0x6D9F0 - 0x6BDE0));
    CHECK(u32(m, 0x08) == 0x6C000);   // the header (the renderer's key) unchanged
    CHECK((extra_sound_waves(m, true) == std::vector<std::uint64_t>{eng, ex}) && extra_sound_fits_donor(m, donor));
    // its own models not the file's tail (data after them): everything after them kept too
    auto mid = sound_car(0x6C000, 0x5000, {{other, 0}}, 0x6000, {ex}, 0xCC);
    std::fill(mid.begin() + 0x7000, mid.end(), 0x5A);   // the car's other data, after its models
    const auto kept = extra_donor_sound(mid, donor);
    CHECK(kept.size() == 0x6C000 + block && std::equal(mid.begin() + 0x16E4, mid.end(), kept.begin() + 0x16E4) &&
          kept[0x6BFFF] == 0x5A && u32(kept, 0x16DC) == 0x6C000 && extra_sound_fits_donor(kept, donor));
    // the donor's block kept at its alignment in 16
    auto odd = donor;
    odd.insert(odd.begin() + 0x1800, 8, 0);
    for (const std::size_t o : {std::size_t(0x16DC), std::size_t(0x16E0)})
        for (int k = 0, v = int(u32(odd, o)) + 8; k < 4; ++k) odd[o + std::size_t(k)] = std::uint8_t(v >> (8 * k));
    const auto aligned = extra_donor_sound(car, odd);
    CHECK(u32(aligned, 0x16DC) == 0x6C008 && aligned[0x6C000] == 0 && extra_sound_fits_donor(aligned, donor));
    // past the game's room for a car, or a pointer out of the block (a graph before it): none
    CHECK(extra_donor_sound(sound_car(0x70000, 0x6F000, {{other, 0}}, 0x6F800, {ex}, 0xCC), donor).empty());   // 0x70000 + block
    auto stray = donor;
    const std::size_t e = 0x6BDE0 + 0x50 + 16 * 2;   // the high model's eng entry: one graph, pointing far back
    stray[e + 0xC] = 1;
    for (int k = 0, v = 0x40; k < 4; ++k) stray[e + 8 + std::size_t(k)] = std::uint8_t(v >> (8 * k));
    for (int k = 0, v = -0x10000; k < 4; ++k) stray[e + 0x40 + std::size_t(k)] = std::uint8_t(unsigned(v) >> (8 * k));
    CHECK(!extra_sound_block(stray, &from) && extra_donor_sound(car, stray).empty());
    stray[e + 0x40] = 0x10, stray[e + 0x41] = stray[e + 0x42] = stray[e + 0x43] = 0;   // within it: whole
    CHECK(extra_sound_block(stray, &from));
}

// carsetup: a car file without a car.ini, set up with a donor guessed from the file
TEST(a_car_file_without_a_car_ini) {
    namespace fs = std::filesystem;
    const fs::path d = fs::path("build") / "test_extra_series_setup";
    std::error_code ec;
    fs::remove_all(d, ec);
    auto put = [](const fs::path& f, const std::vector<std::uint8_t>& b) {
        fs::create_directories(f.parent_path());
        std::ofstream(f, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    };
    const std::vector<std::uint8_t> good = car_file(0x17, 0x16F0, 0x2000, true);
    put(d / "Black Elite Racer" / "CAR1.bgv", good);        // a pack's extra car: a folder of its own, no car.ini
    put(d / "pack" / "COMP" / "CAR7.BGV", good);            // a pack laid out as the game's folders...
    put(d / "pack" / "extra.bgv", good);                    // ...with a loose file beside: not its own folder
    put(d / "two" / "a.bgv", good);
    put(d / "two" / "b.bgv", good);                         // two in one folder: neither its own
    put(d / "Loose Car.BGV", good);                         // loose in the cars folder
    put(d / "bad" / "CAR1.BGV", car_file(0x15, 0x16E0, 0x2000, false));   // refused for the file, not offered
    ExtraScan s = extra_scan(d);
    CHECK(s.cars.size() == 1 && s.loose.size() == 5);
    std::map<std::string, bool> own;
    for (const ExtraLoose& l : s.loose) own[l.what] = l.own_folder;
    CHECK(own.size() == 5 && own.at("Black Elite Racer/CAR1.bgv") && !own.at("pack/extra.bgv") && !own.at("two/a.bgv") &&
          !own.at("Loose Car.BGV"));
    CHECK(own.count("bad/CAR1.BGV") == 0);
    for (const ExtraLoose& l : s.loose) {
        if (l.what == "Black Elite Racer/CAR1.bgv") CHECK(extra_setup_car(l, "CUPE", "CAR1").empty());
        if (l.what == "Loose Car.BGV") CHECK(extra_setup_car(l, "HEVY", "CAR36").empty());
        if (l.what == "two/a.bgv") CHECK(!extra_setup_car(l, "TRAF", "CAR1").empty());   // not a race car: nothing written
    }
    CHECK(!fs::exists(d / "two" / "car.ini"));
    s = extra_scan(d);
    CHECK(s.cars.size() == 3 && s.loose.size() == 3);
    bool elite = false, moved = false;
    for (const ExtraCar& c : s.cars) {
        elite = elite || (c.source == "Black Elite Racer/car.ini" && c.name == "BLACK ELITE RACER" && c.donor_name() == "CUPECAR1");
        moved = moved || (c.source == "Loose Car/car.ini" && c.name == "LOOSE CAR" && c.donor_name() == "HEVYCAR36");
    }
    CHECK(elite && moved && fs::is_regular_file(d / "Loose Car" / "Loose Car.BGV") && !fs::exists(d / "Loose Car.BGV"));
    for (const ExtraLoose& l : s.loose)   // a second setup of the same: its car.ini kept
        if (l.what == "pack/extra.bgv") CHECK(extra_setup_car(l, "COMP", "CAR1").empty() && fs::is_directory(d / "pack" / "extra"));
    CHECK(extra_parse_ini(extra_setup_ini("A", "SPRT", "CAR3", "x.bgv")).problem.empty());

    // the guess: the cars it sounds right with, then the most equal header words
    const std::uint64_t e1 = gtid_compress("eng_1"), e2 = gtid_compress("eng_2"), x1 = gtid_compress("ex_1"), x2 = gtid_compress("ex_2");
    auto cand = [&](const char* cls, const char* car, std::vector<std::uint64_t> w, std::uint8_t fill) {
        ExtraDonorCandidate c{cls, car, std::move(w), {}};
        std::vector<std::uint8_t> h = sound_car(0x6C000, 0x6A000, {}, 0x6B000, {}, fill);
        std::fill(h.begin() + 0x60, h.begin() + 0x1600, fill);   // its body's values
        c.words = extra_header_words(h);
        return c;
    };
    const std::vector<ExtraDonorCandidate> cands = {cand("COMP", "CAR1", {e1, x1}, 0x11), cand("CUPE", "CAR1", {e1, x1}, 0x22),
                                                    cand("CUPE", "CAR2", {e2, x2}, 0x33)};
    auto file = [&](std::uint64_t e, std::uint64_t x, std::uint8_t fill) {
        std::vector<std::uint8_t> f = sound_car(0x6C000, 0x6A000, {{e, 0}}, 0x6B000, {x}, fill);
        std::fill(f.begin() + 0x60, f.begin() + 0x1000, fill);   // most of its body's values as that car's
        return f;
    };
    ExtraDonorGuess g = extra_guess_donor(file(e1, x1, 0x22), cands);   // its waves: COMP/CAR1, CUPE/CAR1; its body CUPE/CAR1's
    CHECK(g.cls == "CUPE" && g.car == "CAR1" && g.family == 2 && g.same > 0);
    g = extra_guess_donor(file(e1, x1, 0x33), cands);                   // a body like CUPE/CAR2's, but it sounds right only with 2
    CHECK(g.family == 2 && !(g.cls == "CUPE" && g.car == "CAR2"));
    g = extra_guess_donor(file(gtid_compress("eng_9"), x1, 0x33), cands);   // no car has its waves: the body decides
    CHECK(g.family == 0 && g.cls == "CUPE" && g.car == "CAR2");
    CHECK(extra_guess_donor(file(e1, x1, 0x22), {}).cls.empty());
}

TEST(a_mod_named_after_the_car_it_replaces) {
    std::string cls, car;
    CHECK(extra_named_entry("COMP/CAR7.BGV", &cls, &car) && cls == "COMP" && car == "CAR7");
    CHECK(extra_named_entry("hevy\\car12.bgv", &cls, &car) && cls == "HEVY" && car == "CAR12");
    CHECK(!extra_named_entry("TRAF/CAR1.BGV", &cls, &car));    // no race car class
    CHECK(!extra_named_entry("COMP/CAR0.BGV", &cls, &car));
    CHECK(!extra_named_entry("COMP/MYCAR.BGV", &cls, &car));
    CHECK(!extra_named_entry("CAR7.BGV", &cls, &car));
    CHECK(!extra_named_entry("COMP/CAR7.BTV", &cls, &car));
    CHECK(!extra_named_entry("A/COMP/CAR7.BGV", &cls, &car));
}

TEST(car_ini) {
    const ExtraIni a = extra_parse_ini("# my car\r\nName = Shotty GT\r\ndonor= mscl/car2\nmodel = gt.bgv\n; banks\nHWD=gt.hwd\n");
    CHECK(a.problem.empty() && a.name == "Shotty GT" && a.donor_cls == "MSCL" && a.donor_car == "CAR2" && a.model == "gt.bgv" &&
          a.hwd == "gt.hwd" && a.lwd.empty());
    CHECK(!extra_parse_ini("name = x\n").problem.empty());                 // no donor
    CHECK(!extra_parse_ini("donor = TSPC/CAR1\n").problem.empty());        // not a race car
    CHECK(!extra_parse_ini("donor = COMP\n").problem.empty());
    CHECK(extra_display_name("  Shotty gt\t\x01 ") == "SHOTTY GT");
    CHECK(extra_display_name(std::string(40, 'a')).size() == 32);
}

TEST(the_folder_as_players_leave_it) {
    namespace fs = std::filesystem;
    const fs::path d = fs::path("build") / "test_extra_series_cars";
    std::error_code ec;
    fs::remove_all(d, ec);
    auto put = [](const fs::path& f, const std::vector<std::uint8_t>& b) {
        fs::create_directories(f.parent_path());
        std::ofstream(f, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    };
    const std::vector<std::uint8_t> good = car_file(0x17, 0x16F0, 0x2000, true);
    put(d / "COMP" / "CAR7.BGV", good);
    put(d / "COMP" / "CAR7.HWD", bank_file());
    put(d / "SPRT" / "CAR4.BGV", good);
    put(d / "SPRT" / "CAR4.LWD", {1, 2, 3});                                // not a bank
    put(d / "esc" / "x.bgv", good);
    std::ofstream(d / "esc" / "car.ini") << "donor = COMP/CAR1\nmodel = ../COMP/CAR7.BGV\n";   // outside its folder
    put(d / "MSCL" / "CAR2.BGV", car_file(0x15, 0x16E0, 0x2000, false));   // a prototype disc's file
    put(d / "MSCL" / "FAST.BGV", good);                                     // not named after a car
    put(d / "CAR9.BGV", good);                                              // no class folder
    put(d / "gt" / "gt.bgv", good);
    std::ofstream(d / "gt" / "car.ini") << "name = My GT\ndonor = SPRT/CAR3\n";
    put(d / "nodonor" / "x.bgv", good);
    std::ofstream(d / "nodonor" / "car.ini") << "name = x\n";
    const ExtraScan s = extra_scan(d);
    CHECK(s.cars.size() == 2);
    CHECK(s.cars.size() == 2 && s.cars[0].source == "COMP/CAR7.BGV" && s.cars[0].slot == 1 && !s.cars[0].hwd.empty() && s.cars[0].lwd.empty());
    CHECK(s.cars.size() == 2 && s.cars[1].source == "gt/car.ini" && s.cars[1].name == "MY GT" && s.cars[1].donor_name() == "SPRTCAR3");
    CHECK(s.refused.size() == 6);
    std::set<std::string> what;
    for (const auto& [w, why] : s.refused) what.insert(w + ": " + why.substr(0, 12));
    CHECK(what.count("MSCL/CAR2.BGV: a prototype ") == 1);
    CHECK(what.count("MSCL/FAST.BGV: not named af") == 1);
    CHECK(what.count("CAR9.BGV: no car.ini s") == 1);
    CHECK(s.loose.size() == 1 && s.loose[0].what == "CAR9.BGV" && !s.loose[0].own_folder);
    CHECK(what.count("nodonor/car.ini: car.ini name") == 1);
    CHECK(what.count("SPRT/CAR4.BGV: its sound ba") == 1);
    CHECK(what.count("esc/car.ini: car.ini's \".") == 1);
    CHECK(extra_plain_name("car.bgv") && !extra_plain_name("../car.bgv") && !extra_plain_name("a/b.bgv") && !extra_plain_name("a\\b") &&
          !extra_plain_name("C:car.bgv") && !extra_plain_name("..") && !extra_plain_name(""));
    CHECK(extra_scan(d / "none").cars.empty());
    // BETA's folder (the launcher's import): NN-<key>/car.bgv + car.ini, an import being written hidden
    const fs::path beta = d.parent_path() / "test_extra_series_beta";   // (beside cars/custom, as cars/beta is)
    fs::remove_all(beta, ec);
    put(beta / "01-jun21-hevy-car4" / "car.bgv", car_file(0x17, 0x17E0, 0x2000, true));
    std::ofstream(beta / "01-jun21-hevy-car4" / "car.ini") << "# imported\nname = SUV\ndonor = HEVY/CAR2\nmodel = car.bgv\nkey = jun21-hevy-car4\n";
    put(beta / ".02-jun21-hevy-car10.partial" / "car.bgv", good);
    std::ofstream(beta / ".02-jun21-hevy-car10.partial" / "car.ini") << "donor = HEVY/CAR3\n";
    const ExtraScan all = extra_scan_all(d, beta);
    CHECK(all.cars.size() == 3);
    CHECK(all.cars.size() == 3 && all.cars[2].series == kBetaSeries && all.cars[2].slot == 1 && all.cars[2].gtid_name() == "XBETCAR1" &&
          all.cars[2].name == "SUV" && all.cars[2].source == "beta/01-jun21-hevy-car4/car.ini");
    CHECK(all.cars.size() == 3 && all.cars[0].series == kCustomSeries && all.cars[1].slot == 2);
    // carpacks: a pack's folder of car folders, and a pack laid out as the game's folders
    put(d / "Mod Pack" / "COMP-CAR4" / "car.bgv", good);
    std::ofstream(d / "Mod Pack" / "COMP-CAR4" / "car.ini") << "name = Compact 9\ndonor = COMP/CAR4\nmodel = car.bgv\n";
    put(d / "Other Pack" / "HEVY" / "CAR5.BGV", good);
    put(d / "Other Pack" / "loose.bgv", good);
    const ExtraScan packs = extra_scan(d);
    int in_packs = 0;
    for (const ExtraCar& c : packs.cars)
        in_packs += (c.source == "Mod Pack/COMP-CAR4/car.ini" && c.name == "COMPACT 9") + (c.source == "Other Pack/HEVY/CAR5.BGV" && c.donor_name() == "HEVYCAR5");
    CHECK(in_packs == 2);
    bool loose = false;
    for (const auto& [w, why] : packs.refused) loose = loose || w == "Other Pack/loose.bgv";
    CHECK(loose);
    fs::remove_all(d, ec);
    fs::remove_all(beta, ec);
}

TEST(import_and_remove) {   // the launcher's Import from folder / Remove
    namespace fs = std::filesystem;
    const fs::path d = fs::path("build") / "test_extra_series_import";
    std::error_code ec;
    fs::remove_all(d, ec);
    auto put = [](const fs::path& f, const std::vector<std::uint8_t>& b) {
        fs::create_directories(f.parent_path());
        std::ofstream(f, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    };
    const std::vector<std::uint8_t> good = car_file(0x17, 0x16F0, 0x2000, true);
    const fs::path mod = d / "Shotty pack", custom = d / "custom";
    put(mod / "PVEH" / "COMP" / "CAR2.BGV", good);
    put(mod / "PVEH" / "COMP" / "car2.hwd", bank_file());
    put(mod / "PVEH" / "MSCL" / "CAR5.BGV", car_file(0x15, 0x16E0, 0x2000, false));   // a prototype disc's
    put(mod / "readme" / "CAR9.BGV", good);                                            // no class folder
    put(mod / "gt" / "gt.bgv", good);
    put(mod / "gt" / "notes.txt", {1});                                                 // not the car's: not copied
    std::ofstream(mod / "gt" / "car.ini") << "name = GT\ndonor = SPRT/CAR3\n";
    const ExtraImport r = extra_import(mod, custom);
    CHECK(r.done.size() == 3 && r.refused.size() == 1);   // importloose: readme/CAR9.BGV in a folder of its own, for Set up
    CHECK(fs::is_regular_file(custom / "readme" / "CAR9.BGV"));
    CHECK(fs::is_regular_file(custom / "COMP" / "CAR2.BGV") && fs::is_regular_file(custom / "COMP" / "CAR2.HWD"));
    CHECK(fs::is_regular_file(custom / "gt" / "car.ini") && fs::is_regular_file(custom / "gt" / "gt.bgv") && !fs::exists(custom / "gt" / "notes.txt"));
    {   // again: both are there already (refused, nothing replaced)
        const ExtraImport again = extra_import(mod, custom);
        int there = 0;
        for (const auto& [w, why] : again.refused) there += why.find("already in the custom cars folder") != std::string::npos;
        CHECK(again.done.empty() && there == 3);
    }
    CHECK(!fs::exists(custom / "MSCL"));
    bool proto = false;
    for (const auto& [w, why] : r.refused) proto = proto || (w == "MSCL/CAR5.BGV" && why.find("Beta / Prototype cars") != std::string::npos);
    CHECK(proto);
    const ExtraScan s = extra_scan(custom);
    CHECK(s.cars.size() == 2 && s.loose.size() == 1 && s.loose[0].own_folder);   // (the loose one waits for Set up)
    CHECK(fs::remove_all(custom / "readme", ec) > 0);
    CHECK(s.cars.size() == 2 && extra_remove(custom, s.cars[0]) && extra_remove(custom, s.cars[1]));
    CHECK(extra_scan(custom).cars.empty() && !fs::exists(custom / "COMP" / "CAR2.HWD") && !fs::exists(custom / "gt"));
    CHECK(!extra_import(d / "none", custom).refused.empty());
    fs::remove_all(d, ec);
}

TEST(hash_cache) {   // carpacks: a file read again only when its size or time changed
    namespace fs = std::filesystem;
    const fs::path d = fs::path("build") / "test_extra_series_hash";
    std::error_code ec;
    fs::remove_all(d, ec);
    fs::create_directories(d);
    std::ofstream(d / "a.bgv", std::ios::binary) << "abc";
    ExtraHashCache c;
    c.load(d / "hashes.txt");
    const std::uint64_t h = c.hash((d / "a.bgv").string());
    CHECK(h == extra_hash({'a', 'b', 'c'}));
    c.save();
    ExtraHashCache again;
    again.load(d / "hashes.txt");
    CHECK(again.hash((d / "a.bgv").string()) == h);
    std::ofstream(d / "a.bgv", std::ios::binary) << "abcd";   // changed (its size)
    CHECK(again.hash((d / "a.bgv").string()) == extra_hash({'a', 'b', 'c', 'd'}));
    CHECK(again.hash((d / "none.bgv").string()) == 0);
    fs::remove_all(d, ec);
}

TEST(slots_ids_and_disc_names) {
    std::vector<ExtraCar> cars(3);
    cars[0].source = "MSCL/CAR2.BGV", cars[0].donor_cls = "MSCL", cars[0].donor_car = "CAR2";
    cars[1].source = "COMP/CAR7.BGV", cars[1].donor_cls = "COMP", cars[1].donor_car = "CAR7";
    cars[2].source = "z/car.ini", cars[2].donor_cls = "HEVY", cars[2].donor_car = "CAR9", cars[2].hwd = "/m/z/z.hwd";
    std::vector<ExtraCar> dropped;
    extra_assign_slots(cars, 2, &dropped);
    CHECK(cars.size() == 2 && dropped.size() == 1 && dropped[0].source == "z/car.ini");
    CHECK(cars[0].source == "COMP/CAR7.BGV" && cars[0].slot == 1 && cars[1].slot == 2);   // the folder's order
    CHECK(cars[0].gtid_name() == "XCUSCAR1" && cars[0].id() == gtid_compress("XCUSCAR1") && cars[0].donor_id() == gtid_compress("COMPCAR7"));
    CHECK(extra_index(cars, cars[1].id()) == 1 && extra_index(cars, gtid_compress("COMPCAR7")) == -1 && extra_index(cars, 0) == -1);
    // GetClassFromID's prefix is none of the game's (its class would be 9): ours answer 10
    CHECK(!extra_donor_class(cars[0].cls()));
    const std::vector<std::string> models = {"/c/CAR7.BGV", ""};
    CHECK(extra_alias(cars, models, "pveh/xcus/car1.bgv") == "host:/c/CAR7.BGV");
    CHECK(extra_alias(cars, models, "PVEH/XCUS/CAR1.HWD") == "PVEH/COMP/CAR7.HWD");
    CHECK(extra_alias(cars, models, "PVEH/XCUS/CAR2.BGV").empty());   // not makeable
    CHECK(extra_alias(cars, models, "PVEH/XCUS/CAR2.LWD") == "PVEH/MSCL/CAR2.LWD");
    CHECK(extra_alias(cars, models, "PVEH/COMP/CAR7.BGV").empty());
    CHECK(extra_alias(cars, models, "PVEH/XCUS/CAR12.BGV").empty());
    CHECK(cars[0].disc_base() == "PVEH/XCUS/CAR1.");
}

namespace alias_test {
std::string first(const std::string& p) { return p == "PVEH/XCUS/CAR1.BGV" ? "host:/a" : ""; }
std::string second(const std::string& p) { return p == "PVEH/XCUS/CAR1.BGV" || p == "PVEH/COMP/CAR18.BGV" ? "host:/b" : ""; }
}
TEST(disc_aliases_in_the_order_added) {   // trafficseries' and this series' providers on platform_disc's one list
    b3native::platform::disc::AliasList l;
    CHECK(l.ask("PVEH/XCUS/CAR1.BGV").empty());
    l.add(&alias_test::first);
    l.add(&alias_test::second);
    l.add(&alias_test::first);   // once each
    l.add(nullptr);
    CHECK(l.size() == 2);
    CHECK(l.ask("PVEH/XCUS/CAR1.BGV") == "host:/a");     // both answer: the first added wins
    CHECK(l.ask("PVEH/COMP/CAR18.BGV") == "host:/b");    // only the second answers
    CHECK(l.ask("PVEH/COMP/CAR1.BGV").empty());
}

TEST(tuning_files_are_the_donors) {
    std::vector<ExtraCar> cars(1);
    cars[0].donor_cls = "COMP", cars[0].donor_car = "CAR7", cars[0].slot = 1;
    CHECK(extra_config(cars, {0}, "../Export/ValueDB/VehiclePhysics/XCUSCAR1.cfg") == "../Export/ValueDB/VehiclePhysics/COMPCAR7.cfg");
    CHECK(extra_config(cars, {0}, "../Export/ValueDB/AI/xcuscar1.CFG") == "../Export/ValueDB/AI/COMPCAR7.cfg");
    CHECK(extra_config(cars, {}, "../Export/ValueDB/AI/XCUSCAR1.cfg").empty());       // not racing
    CHECK(extra_config(cars, {0}, "../Export/ValueDB/AI/COMPCAR7.cfg").empty());
}

TEST(the_series_after_the_ones_to_its_left) {
    const std::vector<int> cb = {kCustomSeries, kBetaSeries}, c = {kCustomSeries}, b = {kBetaSeries};
    CHECK(extra_next_series(8, 8, c) == kCustomSeries);
    CHECK(extra_next_series(6, 8, c) == -1);   // not yet at the end: the others' steps
    CHECK(extra_next_series(kCustomSeries, 8, c) == -1);
    CHECK(extra_next_series(kCustomSeries, 8, cb) == kBetaSeries);
    CHECK(extra_next_series(4, 4, b) == kBetaSeries);
    CHECK(extra_next_series(4, 4, {}) == -1);
    CHECK(extra_prev_series(kCustomSeries, 8, cb) == 8);
    CHECK(extra_prev_series(kBetaSeries, 5, cb) == kCustomSeries);
    CHECK(extra_prev_series(kBetaSeries, 5, b) == 5);
    CHECK(extra_prev_series(8, 8, cb) == -1);
    CHECK(extra_series(10) && extra_series(11) && extra_series(12) && !extra_series(9) && !extra_series(7));
}

TEST(pages_of_nineteen) {   // carpacks: CUSTOM / BETA in pages of 19, each a series of its own (a page + 2 remembered: 21)
    std::vector<ExtraCar> cars(43);
    for (std::size_t i = 0; i < cars.size(); ++i) {
        char n[16];
        std::snprintf(n, sizeof n, "p/%03zu/car.ini", i);
        cars[i].source = n, cars[i].donor_cls = "COMP", cars[i].donor_car = "CAR1";
        cars[i].series = i < 40 ? kCustomSeries : kBetaSeries;
    }
    extra_assign_slots(cars, kExtraCarsMax, nullptr);
    CHECK(cars[0].code() == 10 && cars[18].code() == 10 && cars[19].code() == 12 && cars[38].code() == 14 && cars[39].code() == 14);
    CHECK(cars[40].code() == 11 && cars[42].code() == 11 && cars[42].gtid_name() == "XBETCAR3" && cars[39].gtid_name() == "XCUSCAR40");
    CHECK(extra_series_cars(cars, 12).size() == 19 && extra_series_cars(cars, 14).size() == 2 && extra_series_cars(cars, 11).size() == 3);
    CHECK(kExtraPageCars + 2 <= kExtraListRoom && kCustomPagesMax == 106 && kBetaPagesMax == 3);   // (carlist: 2000 CUSTOM cars)
    const std::vector<int> order = extra_series_order(cars);
    CHECK(order == std::vector<int>({10, 12, 14, 11}));
    CHECK(extra_next_series(8, 8, order) == 10 && extra_next_series(10, 8, order) == 12 && extra_next_series(14, 8, order) == 11 &&
          extra_next_series(11, 8, order) == -1);
    CHECK(extra_prev_series(11, 8, order) == 14 && extra_prev_series(12, 8, order) == 10 && extra_prev_series(10, 8, order) == 8);
    CHECK(extra_series_kind(14) == kCustomSeries && extra_series_page(14) == 2 && extra_series_kind(13) == kBetaSeries && extra_series_page(13) == 1);
    CHECK(gtid_compress("XCUSCAR200") != gtid_compress("XCUSCAR20") && std::string("XCUSCAR200").size() <= 12);   // (12 characters)
    // carlist: the cap, 2000 CUSTOM cars: XCUS/CAR2000 (11 characters), every series code 10..127 (a row's class: a signed
    // byte) and each a series of its own, 1.5.1's codes unchanged, every car's string id below custom_soundtrack.h's 0xF000
    std::vector<ExtraCar> many(2005), dropped;
    for (std::size_t i = 0; i < many.size(); ++i) many[i].source = std::to_string(10000 + i), many[i].donor_cls = "COMP", many[i].donor_car = "CAR1";
    extra_assign_slots(many, kCustomCarsMax, &dropped);
    CHECK(many.size() == 2000 && dropped.size() == 5 && many.back().page == 105 && many.back().code() == 109);
    CHECK(many.back().gtid_name() == "XCUSCAR2000" && gtid_text(many.back().id()) == "XCUSCAR2000" && many.back().id() != many[199].id());
    CHECK(many[199].code() == 30 && many[58 * 19].code() == 126 && many[59 * 19].code() == 17);   // (200 cars: 10 .. 30 as before)
    std::vector<int> seen;
    for (int kind : {kCustomSeries, kBetaSeries})
        for (int page = 0; page < extra_pages_max(kind); ++page) {
            const int c = extra_page_series(kind, page);
            CHECK(c >= 10 && c <= 127 && extra_series(c) && extra_series_kind(c) == kind && extra_series_page(c) == page);
            CHECK(std::find(seen.begin(), seen.end(), c) == seen.end());
            seen.push_back(c);
        }
    CHECK(extra_page_series(kBetaSeries, 0) == 11 && extra_page_series(kBetaSeries, 2) == 15 && extra_page_series(kCustomSeries, 1) == 12);
    for (int c = 0; c < 256; ++c) CHECK(extra_series(c) == (std::find(seen.begin(), seen.end(), c) != seen.end()));
    CHECK(kExtraStringCar0 + std::uint32_t(kExtraCarsMax) < 0xF000u && kExtraStringBase + 127u - kCustomSeries < kExtraStringCar0);
    CHECK(extra_series_order(many).size() == 106 && extra_series_cars(many, 109).size() == 2000 - 105 * 19);
    CHECK(many.back().disc_base() == "PVEH/XCUS/CAR2000." && extra_alias(many, {}, "PVEH/XCUS/CAR200.HWD") == "PVEH/COMP/CAR1.HWD");
}

// carlist: the vehicle list's plan when the game's own list leaves no room (a pack's VLIST.BIN)
TEST(vehicle_list_room) {
    CHECK(gtid_text(gtid_compress("COMPCAR1")) == "COMPCAR1" && gtid_text(gtid_compress("TSPC_CAR-6/")) == "TSPC_CAR-6/" && gtid_text(0).empty());
    CHECK(vlist_class_of(gtid_compress("COMPCAR1")) == 0 && vlist_class_of(gtid_compress("HEVYCAR3")) == 6 &&
          vlist_class_of(gtid_compress("TRAFCAR1")) == 7 && vlist_class_of(gtid_compress("TSPCCAR1")) == 8 &&
          vlist_class_of(gtid_compress("XCUSCAR1")) == 9);
    std::vector<std::uint8_t> file(kVlistBytes, 0);
    file[4] = 127;
    CHECK(vlist_file_count(file) == 127);
    file[4] = 129;
    CHECK(vlist_file_count(file) == -1 && vlist_file_count(std::vector<std::uint8_t>(16, 0)) == -1);
    // the list: race cars of classes 0, 1, 6, traffic (not driveable, and one driveable traffic vehicle), a pack's two
    // additions (driveable, neither a race car nor a traffic vehicle)
    auto e = [](const char* name, bool drv, bool race, bool traffic) {
        VlistEntry v;
        v.id = gtid_compress(name), v.driveable = drv, v.race_car = race, v.traffic = traffic, v.cls = vlist_class_of(v.id);
        return v;
    };
    const std::vector<VlistEntry> game = {e("COMPCAR1", true, true, false),  e("COMPCAR2", true, true, false), e("COMPCAR11", false, false, true),
                                          e("MSCLCAR1", true, true, false),  e("HEVYCAR1", true, true, false), e("HEVYCAR36", true, false, true),
                                          e("TSPCCAR1", false, false, true), e("TRAFCAR1", true, false, false), e("TRAFCAR2", true, false, false)};
    // a race: the pack's additions only, from the end; never more than asked; none chosen by a slot
    CHECK(vlist_leave_out(game, 1, {}, {}, false) == std::vector<int>({8}));
    CHECK(vlist_leave_out(game, 2, {}, {}, false) == std::vector<int>({7, 8}));
    CHECK(vlist_leave_out(game, 5, {}, {}, false) == std::vector<int>({7, 8}));
    CHECK(vlist_leave_out(game, 2, {gtid_compress("TRAFCAR2")}, {}, false) == std::vector<int>({7}));
    // SELECT CAR's page: then the race cars of classes not kept (from the end), never a chosen car, traffic or a kept class
    CHECK(vlist_leave_out(game, 3, {}, {0}, true) == std::vector<int>({4, 7, 8}));
    CHECK(vlist_leave_out(game, 9, {}, {0}, true) == std::vector<int>({3, 4, 7, 8}));
    CHECK(vlist_leave_out(game, 9, {gtid_compress("MSCLCAR1")}, {0, 8}, true) == std::vector<int>({4, 7, 8}));
    CHECK(vlist_leave_out(game, 9, {}, {0, 1, 6}, true) == std::vector<int>({7, 8}));
    CHECK(vlist_leave_out(game, 0, {}, {}, true).empty());
}

TEST(words_in_the_games_languages) {
    CHECK(std::string(extra_words("").custom) == "CUSTOM" && std::string(extra_words("US").custom) == "CUSTOM");
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) {
        CHECK(std::string(extra_words(code).code) == code);
        CHECK(!extra_utf16(extra_words(code).custom).empty() && extra_utf16(extra_words(code).custom).size() <= 15);   // as TRAFFIC SPECIAL
    }
    CHECK(extra_utf16("B\xC3\x8ATA") == u"B\u00CATA");
    CHECK(extra_utf16("a\xC3") == u"a");               // cut short
    CHECK(extra_utf16("\xE2\x82\xAC") == u"\u20AC");
}

TEST(record_word_and_folder) {
    CHECK(extra_record_word() == (0x8002ull | kExtraRecordBit));
    CHECK(b3replay::records::options_folder(extra_record_word()) == "options-extracars");
    CHECK(b3replay::records::options_folder(extra_record_word(0x8002ull | 0x10000000ull)) == "options-trafficcars-extracars");
    CHECK(extra_hash({}) == 0xCBF29CE484222325ull && extra_hash({1, 2}) != extra_hash({2, 1}));
}

}  // namespace

TEST_MAIN("customseries: players' car mods as extra cars, the CUSTOM series (tools/native/extra_series.h)")
