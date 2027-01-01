// Local lights for the current view. Use the same sources as the visible effects.
#pragma once

#include "b3gfx/effect_lights.h"
#include "capture.h"
#include "trackrays.h"
#include "sparks.h"
#include "b3asset/sparkshade.h"
#include <bit>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace b3replay::effect_light {
inline float distance2(const float* a, const float* b) {
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z;
}
inline void transform(const Mat34& m, const float* p, float* out, bool point) {
    for (int j = 0; j < 3; ++j) out[j] = (point ? m.r[3][j] : 0.f) + m.r[0][j] * p[0] + m.r[1][j] * p[1] + m.r[2][j] * p[2];
}
// The route already maintains a world-space 4 m acceleration grid for the orbit camera.
// Filter against the combined light volume, including triangles outside the viewport.
inline void walls(const TrackRays* grid, b3gfx::LightGroup& group, float radius) {
    if (!grid || grid->empty()) return;
    auto& a = group.lamp[0];
    const float* b = group.lamp[1][3] > 0 ? group.lamp[1] : a;
    const auto cell = [](float x) { return int(std::floor(x / TrackRays::kCell)); };
    std::vector<std::uint32_t> ids;
    for (int z = cell(std::min(a[2], b[2]) - radius); z <= cell(std::max(a[2], b[2]) + radius); ++z)
        for (int x = cell(std::min(a[0], b[0]) - radius); x <= cell(std::max(a[0], b[0]) + radius); ++x)
            if (const auto* c = grid->light_cell(x, z)) ids.insert(ids.end(), c->begin(), c->end());
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    std::vector<std::pair<float, std::uint32_t>> cand;
    for (auto id : ids) {
        const auto* v = grid->tri(id).v;
        float da = 0, db = 0;
        for (int k = 0; k < 3; ++k) {
            float lo = std::min({v[k], v[k + 3], v[k + 6]}), hi = std::max({v[k], v[k + 3], v[k + 6]});
            float x = a[k] - std::clamp(a[k], lo, hi), y = b[k] - std::clamp(b[k], lo, hi);
            da += x * x;
            db += y * y;
        }
        const float cutoff = radius * radius;
        if (std::min(da, db) < cutoff) cand.emplace_back(std::min(da, db), id);
    }
    const auto n = std::min<std::size_t>(64, cand.size());
    if (n < cand.size()) std::partial_sort(cand.begin(), cand.begin() + n, cand.end());
    group.meta[0] = float(n);
    for (std::size_t i = 0; i < n; ++i) {
        const float* v = grid->tri(cand[i].second).v;
        for (int k = 0; k < 3; ++k) {
            group.tris[i][0][k] = v[k];
            group.tris[i][1][k] = v[k + 3] - v[k];
            group.tris[i][2][k] = v[k + 6] - v[k];
        }
    }
}
inline void blockers_for(const Frame& f, const Vehicle* owner, b3gfx::LightGroup& group, float radius) {
    int count = 0;
    for (const auto& v : f.vehicles) {
        if ((owner && v.id == owner->id) || v.gone >= 0 || (owner && v.kind == VehicleKind::kCrashed)) continue;
        const auto& s = v.shadow;
        float size[3], mid[3];
        bool ok = true;
        for (int k = 0; k < 3; ++k) {
            size[k] = .5f * (s.sup[k] - s.inf[k]);
            mid[k] = .5f * (s.sup[k] + s.inf[k]);
            ok = ok && size[k] > .05f && size[k] < 12.f;
        }
        if (!ok) continue;
        auto& box = group.cars[count];
        transform(v.main, mid, box[0], true);
        const float reach = radius + std::sqrt(size[0] * size[0] + size[1] * size[1] + size[2] * size[2]);
        if (!(distance2(box[0], group.lamp[0]) < reach * reach)) continue;
        for (int k = 0; k < 3; ++k) {
            for (int j = 0; j < 3; ++j) box[k + 1][j] = v.main.r[k][j];
            box[k + 1][3] = size[k] * (k == 1 ? .72f : .88f); // inset to avoid shading the receiver itself
        }
        if (++count == 8) break;
    }
    group.meta[1] = float(count);
}

namespace boost {
struct Jet {
    float pos[3]{}, dir[3]{};
};
inline bool nozzle(const Vehicle& v, const CoronaTables::Exhaust& e, float offset, Jet& jet) {
    // Same two damaged body zones and remaining identity weight as Coronas::boost.
    const auto& a = v.corona.zone[e.a & 7];
    const auto& b = v.corona.zone[e.b & 7];
    Mat34 mix;
    for (int r = 0; r < 4; ++r)
        for (int k = 0; k < 3; ++k) mix.r[r][k] = e.u * a.r[r][k] + e.v * b.r[r][k] + (r == k ? 1.f - e.u - e.v : 0.f);
    float p[3], d[3];
    transform(mix, e.pos, p, true);
    transform(mix, e.dir, d, false);
    transform(v.main, p, jet.pos, true);
    transform(v.main, d, jet.dir, false);
    float len = 0;
    for (float q : jet.dir) len += q * q;
    if (!(len > .01f && len < 4.f)) return false;
    for (int k = 0; k < 3; ++k) {
        jet.dir[k] /= std::sqrt(len);
        jet.pos[k] += offset * jet.dir[k];
    }
    return distance2(jet.pos, v.main.r[3]) < 144.f;
}
inline void gather(const Frame& f, std::shared_ptr<b3gfx::EffectLights>& scene, const TrackRays* grid, bool wet,
                   const std::int64_t flame[2], int intensity) {
    const auto& ci = f.fx.coronas;
    if (!f.fx.effects_on || !ci.valid || !ci.cars_on || !ci.k || !f.cam.valid) return;
    const auto& k = *ci.k;
    struct Cand {
        const Vehicle* v;
        float dist;
    };
    std::vector<Cand> candidates;
    for (const auto& v : f.vehicles) {
        if (v.kind != VehicleKind::kRaceCar || v.gone >= 0 || !v.corona.valid || !v.corona_tables) continue;
        float bt = v.corona.boost;
        if (!(bt > .0001f && std::isfinite(bt)) || v.corona_tables->exhaust.empty()) continue;
        if (!(k.boost_size[int(v.corona.red_boost)] * std::max(bt, 1.f) > k.boost_min)) continue;
        const float d = distance2(f.cam.m.r[3], v.main.r[3]);
        if (d < 48.f * 48.f) candidates.push_back({&v, std::sqrt(d)});
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](auto a, auto b) { return (a.v->player >= 0) != (b.v->player >= 0) ? a.v->player >= 0 : a.dist < b.dist; });
    unsigned budget = 8;
    for (const auto& c : candidates) {
        const auto& v = *c.v;
        const auto& tbl = *v.corona_tables;
        Jet jets[8]{};
        int count = 0;
        const float off = std::clamp(k.boost_k[3], 0.f, .65f);
        for (const auto& e : tbl.exhaust) {
            Jet j;
            if (!nozzle(v, e, off, j)) continue;
            bool dup = false;
            for (int m = 0; m < count; ++m)
                if (distance2(j.pos, jets[m].pos) < .08f * .08f) dup = true;
            if (!dup) jets[count++] = j;
            if (count == 8) break;
        }
        if (!count) continue;
        const int pl = v.player;
        const auto custom = pl >= 0 && pl < 2 ? flame[pl] : -1;
        const float fade = std::clamp((48.f - c.dist) / 12.f, 0.f, 1.f);
        // Current boost only. Limit total light on vehicles with many exhaust tips.
        const float strength = std::min(v.corona.boost, 1.45f) * fade * std::min(1.f, 2.f / float(count));
        for (int first = 0; first < count; first += 2) {
            b3gfx::LightGroup g{};
            for (int j = 0; j < 2 && j + first < count; ++j) {
                for (int n = 0; n < 3; ++n) {
                    g.lamp[j][n] = jets[first + j].pos[n];
                    g.axis[j][n] = jets[first + j].dir[n];
                }
                g.lamp[j][3] = strength;
            }
            for (int n = 0; n < 3; ++n) {
                g.centre[n] = v.main.r[3][n];
                g.side[n] = v.main.r[0][n];
                if (custom >= 0) g.tint[n] = float((custom >> (16 - 8 * n)) & 255) / 255.f;
            }
            g.tint[3] = custom >= 0 ? 3.f : v.corona.red_boost ? 2.f : 1.f;
            if (custom == 0) continue;
            const float width = .5f * (v.shadow.sup[0] - v.shadow.inf[0]);
            g.centre[3] = (width > .45f && width < 2.f) ? width : .93f;
            g.meta[2] = wet ? 1.f : 0.f;
            g.meta[3] = b3gfx::light_gain(intensity);
            walls(grid, g, 4.65f);
            blockers_for(f, &v, g, 5.6f);
            if (!scene) scene = std::make_shared<b3gfx::EffectLights>();
            scene->groups.push_back(g);
            if (!--budget) return;
        }
    }
}
} // namespace boost

namespace sparks {
inline std::uint32_t word(const void* ptr) {
    std::uint32_t v;
    std::memcpy(&v, ptr, 4);
    return v;
}
inline float fp(std::uint32_t v) { return std::bit_cast<float>(v); }
struct Cluster {
    float p[3]{}, weight = 0.f;
    int count = 0;
    bool ground = false;
    void add(const float* at, float w) {
        ++count;
        weight += w;
        for (int i = 0; i < 3; i++) p[i] += (at[i] - p[i]) * (w / weight);
    }
};
struct Pool {
    Cluster c[80]{};
    int used = 0;
    void add(const float* pos, float w, bool road = false) {
        float best = road ? .46f * .46f : .62f * .62f;
        int target = used;
        for (int i = 0; i < used; i++) {
            if (c[i].ground != road) continue;
            const float d = distance2(c[i].p, pos);
            if (d < best) {
                best = d;
                target = i;
            }
        }
        if (target == used) {
            if (used == 80) return;
            c[used++].ground = road;
        }
        c[target].add(pos, w);
    }
};
inline void gather(const Frame& f, std::shared_ptr<b3gfx::EffectLights>& scene, const TrackRays* grid, bool wet, int level, int intensity) {
    using namespace b3asset;
    const auto& c = f.fx.contact;
    if (!f.cam.valid || !f.fx.valid || !f.fx.effects_on || !c.sparks_valid || !c.history_valid || !c.history) return;
    const float* eye = f.cam.m.r[3];
    const bool crash = c.spark_statics[0xc] != 0;
    const auto now = word(c.history->data() + 0x50);
    const float t = fp(now);
    if (!std::isfinite(t)) return;
    SparkFrame hist[18];
    bool ready = false;
    std::uint32_t tag[4];
    std::memcpy(tag, c.spark_d1e31a20, sizeof tag);
    std::vector<SparkBatch> batches;
    std::vector<SparkSegment> segs;
    std::vector<std::uint32_t> words;
    // The light cools over the first 480 ms of the live segment. Do not extend its particle lifetime.
    constexpr float hot_time = .48f;
    Pool source;
    std::vector<b3gfx::SparkStreak> streaks;

    for (int a = 0; a < 6; ++a) {
        auto* s = c.sparks[a].get();
        if (!s) continue;
        const auto params = spark_params_from_guest(s->params);
        bool hasCrash = false;
        if (!spark_array_renderable(params, now, word(s->head + 0x44), word(s->head + 0x90), crash, &hasCrash)) continue;
        if (!ready) {
            for (int i = 0; i < 18; i++) hist[i] = spark_frame_from_guest(c.history->data() + i * 0x60);
            ready = true;
        }
        const auto st =
            spark_vu_static(params, word(s->head + 0xa0), spark_intervals(hist, params.w[0x5c / 4]), f.fx.spark_cam914, tag, hist);
        for (int bank = 0; bank < 1 + int(hasCrash); bank++) {
            std::uint32_t base[4];
            for (int r = 0; r < 4; r++) base[r] = word(s->head + 0x4c * bank + 0x10 * r);
            if (!spark_bank_batches_from_chain(s->dma[bank].data(), s->dma[bank].size(), base, batches))
                batches = spark_bank_batches(params, bank == 1);
            for (const auto& bt : batches) {
                if (bt.ring < 0 || bt.ring > 3 || bt.first < 0 || bt.blocks <= 0) continue;
                const auto& rec = s->rec[bank][bt.ring];
                if (std::size_t(bt.first) + std::size_t(bt.blocks) > rec.size() / 0x90) continue;
                words.resize(std::size_t(bt.blocks) * 36);
                std::memcpy(words.data(), rec.data() + std::size_t(bt.first) * 0x90, words.size() * 4);
                // The native program applies its precise lifetime test, gravity and bounce.
                spark_segments(st, 0, bt.itop, words.data(), bt.blocks, segs);
                for (const auto& seg : segs) {
                    const int j = seg.spark;
                    if (j < 0 || j / 4 >= bt.blocks) continue;
                    const unsigned slot = unsigned(bt.ring) * 65536u + unsigned(bt.first) * 4u + unsigned(j);
                    if (level < 3 && !particle_kept(level, particle_id(a, bank, slot))) continue;

                    const auto* block = words.data() + 36 * (j / 4);
                    const float age = t - fp(block[j % 4]);
                    if (!(age >= 0 && age < hot_time)) continue;
                    const auto* p = block + 4 + 8 * (j % 4);
                    float at[3], birth[3], speed2 = 0;
                    for (int i = 0; i < 3; i++) {
                        at[i] = fp(seg.head[i]);
                        birth[i] = fp(p[i]);
                        const float v = fp(p[4 + i]);
                        speed2 += v * v;
                    }
                    const float d2 = distance2(at, eye);
                    if (!(d2 < 42 * 42 && speed2 < 1.e6f)) continue;
                    const float fall = 1.f - age / hot_time;
                    const float w = fall * fall * (.62f + .38f * std::min(1.f, speed2 / 120.f));
                    if (w < .008f) continue;

                    if (d2 < 35 * 35) {
                        b3gfx::SparkStreak item{};
                        for (int k = 0; k < 3; ++k) {
                            item.head[k] = at[k];
                            item.tail[k] = fp(seg.tail[k]);
                        }
                        if (distance2(item.head, item.tail) < 36.f) {
                            item.head[3] = w / (1.f + .014f * d2);
                            streaks.push_back(item);
                        }
                    }
                    at[1] += .055f;
                    source.add(at, w);
                    // Match a fresh low scrape to a moving car in its own local frame.
                    // Never use a crash bank or a high bumper strike as a road contact.
                    if (!crash && !bank && age < .105f && distance2(birth, eye) < 35 * 35) {
                        for (const auto& v : f.vehicles) {
                            if (v.gone >= 0 || v.kind != VehicleKind::kRaceCar || v.main.r[1][1] < .65f ||
                                distance2(v.main.r[3], birth) > 20.f)
                                continue;
                            float q[3]{};
                            for (int l = 0; l < 3; l++)
                                for (int k = 0; k < 3; k++) q[l] += (birth[k] - v.main.r[3][k]) * v.main.r[l][k];
                            if (q[1] < -.56f || q[1] > -.12f || std::abs(q[0]) > 1.18f || q[2] > -.35f || q[2] < -3.85f) continue;
                            const float r = 1.f - age / .105f, dz = q[2] + 2.1f;
                            float hit[3];
                            for (int l = 0; l < 3; l++) hit[l] = birth[l] + .145f * v.main.r[1][l];
                            source.add(hit, r * r / (1.f + 2.8f * dz * dz), true);
                            break;
                        }
                    }
                }
            }
        }
    }
    if (!source.used) return;
    struct Pick {
        int id;
        float power, score;
    };
    std::array<Pick, 80> picks{};
    int n = 0;
    for (int i = 0; i < source.used; i++) {
        const auto& c0 = source.c[i];
        const float d = std::sqrt(distance2(c0.p, eye));
        const float fade = std::clamp((42.f - d) / 12.f, 0.f, 1.f);
        float power = (c0.ground ? .48f * (1.f - std::exp(-2.6f * c0.weight)) : 1.f - std::exp(-.32f * c0.weight)) * fade;
        if (power < .009f) continue;
        picks[n++] = {i, power, power / (1.f + .006f * d * d)};
    }
    std::stable_sort(picks.begin(), picks.begin() + n, [](auto a, auto b) { return a.score > b.score; });
    Pick selected[8];
    int count = 0, road = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < n && count < 8; i++) {
            const auto& q = picks[i];
            const auto& ct = source.c[q.id];
            if (ct.ground != (pass == 0)) continue;
            if (ct.ground && road >= 2) continue;
            selected[count++] = q;
            road += int(ct.ground);
        }
    if (!count) return;
    if (!scene) scene = std::make_shared<b3gfx::EffectLights>();
    if (streaks.size() > 24) {
        std::partial_sort(streaks.begin(), streaks.begin() + 24, streaks.end(),
                          [](const auto& a, const auto& b) { return a.head[3] > b.head[3]; });
        streaks.resize(24);
    }
    scene->streaks = std::move(streaks);
    scene->paint_gain = b3gfx::light_gain(intensity);
    // A compact group shares one depth reconstruction and one occluder list.
    // Separate distant impacts. A group never encloses the whole circuit.

    bool sent[8]{};
    for (int i = 0; i < count; i++) {
        if (sent[i]) continue;
        b3gfx::LightGroup g{};
        const auto& centre = source.c[selected[i].id];
        for (int k = 0; k < 3; k++) g.lamp[0][k] = centre.p[k];
        int used = 0;
        float bound = 0.f;
        for (int j = i; j < count; j++) {
            if (sent[j]) continue;
            const auto& pick = selected[j];
            const auto& ct = source.c[pick.id];
            const float d = std::sqrt(distance2(centre.p, ct.p));
            if (d > 4.5f) continue;
            sent[j] = true;
            for (int k = 0; k < 3; k++) g.sparks[used][k] = ct.p[k];
            g.sparks[used][3] = ct.ground ? -pick.power : pick.power;
            bound = std::max(bound, d + (ct.ground ? 1.62f : 1.54f + 1.48f * pick.power));

            ++used;
        }
        g.tint[0] = float(used);
        g.tint[3] = 4.f;
        g.lamp[0][3] = bound;
        g.meta[2] = wet ? 1.f : 0.f;
        g.meta[3] = b3gfx::light_gain(intensity);
        walls(grid, g, bound);
        blockers_for(f, nullptr, g, bound);

        scene->groups.push_back(g);
    }
}
} // namespace sparks

} // namespace b3replay::effect_light
