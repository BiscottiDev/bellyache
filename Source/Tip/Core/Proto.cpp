#include "Proto.h"
#include "JsMath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "FpStrictBegin.h"

namespace tip {

namespace protoparts {

constexpr double TURN = 6.283185307179586;
constexpr double CM = 100, MM = 1000;               // numbers per metre
constexpr double FAR_AWAY = 1e5;

// ------------------------------------------------------------------ bytes ----
// Writer and Reader have the same functions, one takes values and the other fills them in.

class Writer {
public:
    static constexpr bool reading = false;
    explicit Writer(int kind) { byte(kind); }
    bool ok() const { return true; }
    void fail() {}

    void byte(int v) { data_.push_back(static_cast<std::uint8_t>(v)); }
    void flag(bool v) { byte(v ? 1 : 0); }
    void bits(std::uint32_t v) { for (int i = 0; i < 4; i++) byte(static_cast<int>((v >> (8 * i)) & 255)); }
    void whole(std::int64_t v) {                    // small numbers are short: seven bits per byte, the sign in the lowest bit
        std::uint64_t u = (static_cast<std::uint64_t>(v) << 1) ^ static_cast<std::uint64_t>(v >> 63);
        for (; u > 127; u >>= 7) byte(static_cast<int>(u & 127) | 128);
        byte(static_cast<int>(u));
    }
    void real(double v) {
        std::uint64_t u = 0;
        std::memcpy(&u, &v, sizeof u);
        bits(static_cast<std::uint32_t>(u));
        bits(static_cast<std::uint32_t>(u >> 32));
    }
    void fixed(double v, double perUnit) {
        const double n = js::round(v * perUnit);
        whole(std::isfinite(n) ? static_cast<std::int64_t>(std::clamp(n, -1e15, 1e15)) : 0);
    }
    void place(double v, double perMetre) { fixed(v, perMetre); }
    void angle(double v) {
        const double n = std::isfinite(v) ? v / TURN : 0;
        const auto u = static_cast<std::int64_t>(js::round((n - std::floor(n)) * 65536)) & 65535;
        byte(static_cast<int>(u & 255));
        byte(static_cast<int>(u >> 8));
    }
    template <class E> void id(E v) { byte(num(v) + 1); }
    template <class E> void maybe(E v) { byte(num(v) + 1); }
    void text(const std::string& v) {
        whole(static_cast<std::int64_t>(v.size()));
        data_.insert(data_.end(), v.begin(), v.end());
    }
    void raw(const Bytes& v, std::size_t) { data_.insert(data_.end(), v.begin(), v.end()); }

    Bytes take() { return std::move(data_); }

private:
    Bytes data_;
};

class Reader {
public:
    static constexpr bool reading = true;
    Reader(const std::uint8_t* data, std::size_t size, int kind) : at_(data), left_(data != nullptr ? size : 0) {
        int k = 0;
        byte(k);
        if (k != kind) fail();
    }
    bool ok() const { return ok_; }
    void fail() {
        ok_ = false;
        left_ = 0;
    }
    bool done() const { return ok_ && left_ == 0; }

    int next() {
        if (left_ == 0) {
            ok_ = false;
            return 0;
        }
        left_--;
        return *at_++;
    }
    void byte(int& v) { v = next(); }
    void flag(bool& v) {
        const int b = next();
        v = b == 1;
        if (b > 1) fail();
    }
    void bits(std::uint32_t& v) {
        v = 0;
        for (int i = 0; i < 4; i++) v |= static_cast<std::uint32_t>(next()) << (8 * i);
    }
    std::int64_t whole() {
        std::uint64_t u = 0;
        for (int shift = 0; shift < 63; shift += 7) {
            const int b = next();
            u |= static_cast<std::uint64_t>(b & 127) << shift;
            if (b < 128) return static_cast<std::int64_t>(u >> 1) ^ -static_cast<std::int64_t>(u & 1);
        }
        fail();
        return 0;
    }
    void whole(int& v) {
        const std::int64_t n = whole();
        if (n < std::numeric_limits<int>::min() || n > std::numeric_limits<int>::max()) fail();
        v = ok_ ? static_cast<int>(n) : 0;
    }
    void real(double& v) {
        std::uint32_t low = 0, high = 0;
        bits(low);
        bits(high);
        const std::uint64_t u = low | (static_cast<std::uint64_t>(high) << 32);
        std::memcpy(&v, &u, sizeof v);
        if (!std::isfinite(v)) fail();
        if (!ok_) v = 0;
    }
    void fixed(double& v, double perUnit) { v = static_cast<double>(whole()) / perUnit; }
    void place(double& v, double perMetre) {        // nothing in this game is further away than that
        fixed(v, perMetre);
        if (std::fabs(v) > FAR_AWAY) fail();
    }
    void angle(double& v) {
        const int low = next(), high = next();
        v = (low + 256 * high) * (TURN / 65536);
    }
    template <class E> void maybe(E& v) {
        const int n = next();
        v = idAt<E>(n - 1);
        if (n > countOf<E>()) fail();
    }
    template <class E> void id(E& v) {
        maybe(v);
        if (!isValid(v)) fail();
    }
    void text(std::string& v) {
        const std::int64_t n = whole();
        if (n < 0 || n > static_cast<std::int64_t>(left_)) {
            fail();
            return;
        }
        v.assign(reinterpret_cast<const char*>(at_), static_cast<std::size_t>(n));
        at_ += n;
        left_ -= static_cast<std::size_t>(n);
    }
    void raw(Bytes& v, std::size_t size) {
        if (size > left_) {
            fail();
            return;
        }
        v.assign(at_, at_ + size);
        at_ += size;
        left_ -= size;
    }

private:
    const std::uint8_t* at_;
    std::size_t left_;
    bool ok_ = true;
};

// ------------------------------------------------------------- small pieces ----

// A list of anything: how many, then one after the other. Memory only grows with what is really there.
template <class Io, class List, class One> void list(Io& io, List& v, One one) {
    if constexpr (Io::reading) {
        v.clear();
        const std::int64_t n = io.whole();
        if (n < 0) io.fail();
        for (std::int64_t i = 0; i < n && io.ok(); i++) {
            v.emplace_back();
            one(v.back());
        }
    } else {
        io.whole(static_cast<std::int64_t>(v.size()));
        for (const auto& x : v) one(x);
    }
}

// A set of ids in its own order
template <class Io, class Set> void idSet(Io& io, Set& v) {
    using E = std::remove_cvref_t<decltype(*v.begin())>;
    if constexpr (Io::reading) {
        v.clear();
        for (std::int64_t n = io.whole(); n > 0 && io.ok(); n--) {
            E id = E::Invalid;
            io.id(id);
            if (!v.add(id)) io.fail();
        }
    } else {
        io.whole(v.size());
        for (const E id : v) io.id(id);
    }
}

template <class Io, class Cards> void perks(Io& io, Cards& v) {
    if constexpr (Io::reading) {
        v.clear();
        for (std::int64_t n = io.whole(); n > 0 && io.ok(); n--) {
            PerkId id = PerkId::Invalid;
            int count = 0;
            io.id(id);
            io.whole(count);
            if (!io.ok() || count < 1 || count > info(id).max || v.count(id) > 0) {
                io.fail();
                return;
            }
            v.set(id, count);
        }
    } else {
        io.whole(v.kinds());
        for (const PerkCards::Card& c : v.list()) {
            io.id(c.id);
            io.whole(c.n);
        }
    }
}

// crew members, notes ...: different numbers below `count`
template <class Io, class Numbers> void numbers(Io& io, Numbers& v, int count, std::size_t most) {
    list(io, v, [&io](auto& n) { io.whole(n); });
    if constexpr (Io::reading) {
        if (v.size() > most || std::any_of(v.begin(), v.end(), [count](int n) { return n < 0 || n >= count; })) io.fail();
    }
}

template <class Io, class Traits> void traits(Io& io, Traits& v) {
    list(io, v, [&io](auto& t) { io.id(t); });
    if constexpr (Io::reading) if (v.size() > 16) io.fail();
}

template <class Io, class M> void passMix(Io& io, M& mix) {
    for (auto& litres : mix) {
        io.fixed(litres, 1000);
        if constexpr (Io::reading) if (litres < 0) io.fail();
    }
}

template <class Io, class S> void passStats(Io& io, S& s) {
    for (auto* v : {&s.earned, &s.litres, &s.played, &s.calved, &s.biggest, &s.burritos, &s.slaps, &s.flakes, &s.orders, &s.blends, &s.perfect, &s.vents, &s.chords, &s.stars, &s.gadgets}) io.real(*v);
}

template <class Io, class O> void passOrder(Io& io, O& o) {
    io.whole(o.id);
    io.id(o.kind);
    io.real(o.have);
    io.real(o.n);
    io.whole(o.who);
    io.whole(o.key);
    io.real(o.cash);
    io.whole(o.flakes);
    io.real(o.until);
    if constexpr (Io::reading) if (io.ok() && !isSane(o)) io.fail();
}

template <class Io, class G> void passGadget(Io& io, G& g) {
    io.whole(g.id);
    io.id(g.type);
    io.whole(g.by);
    io.flag(g.onShip);
    io.real(g.x);
    io.real(g.y);
    io.real(g.z);
    io.real(g.yaw);
    io.real(g.pitch);
    if constexpr (Io::reading) if (io.ok() && !isSane(g)) io.fail();
}

template <class Io, class I> void passItem(Io& io, I& it) {
    io.id(it.kind);
    io.whole(it.type);
    io.real(it.x);
    io.real(it.y);
    io.real(it.z);
    io.real(it.r);
    io.real(it.yaw);
    io.whole(it.layer);
    io.whole(it.trio);
    io.flag(it.onWall);
    if (it.onWall) {
        io.real(it.nx);
        io.real(it.ny);
        io.real(it.nz);
    }
    io.flag(it.free);
}

template <class Io, class P> void passProgress(Io& io, P& p) {
    io.whole(p.voyage);
    io.real(p.pace);
    if constexpr (Io::reading) if (p.voyage < 0 || p.voyage > 1000 || !(p.pace >= 0 && p.pace <= 1000)) io.fail();
    io.id(p.biome);
    traits(io, p.traits);
    for (const UpgradeId id : each<UpgradeId>()) {
        io.whole(p.levels[id]);
        if constexpr (Io::reading) if (p.levels[id] < 0 || p.levels[id] > info(id).max) io.fail();
    }
    idSet(io, p.relics);
    numbers(io, p.crewIds, CREW_COUNT, MOST_CREW);
    for (auto& job : p.jobs) io.maybe(job);
    numbers(io, p.notes, NOTE_COUNT, NOTE_COUNT);
    idSet(io, p.hats);
    idSet(io, p.research);
}

template <class Io, class P> void passPlayer(Io& io, P& p) {
    io.whole(p.id);
    io.text(p.name);
    io.whole(p.color);
    io.id(p.hat);
    perks(io, p.perks);
    passMix(io, p.mix);
    if constexpr (Io::reading) if (p.id < 1 || p.color < 0 || p.color >= COLOR_COUNT) io.fail();
}

template <class Io, class C> void passChart(Io& io, C& chart) {
    list(io, chart, [&io](auto& c) {
        io.id(c.biome);
        traits(io, c.traits);
        io.whole(c.seed);
    });
}

// ---------------------------------------------------------------- messages ----

template <class Io, class S> void passSnapshot(Io& io, S& s) {
    io.bits(s.tick);
    io.real(s.time);
    io.place(s.w, MM);
    io.place(s.shipX, MM);
    io.whole(s.rise);
    io.real(s.melted);
    io.real(s.money);
    io.real(s.income);
    io.fixed(s.meltRate, 100);
    io.fixed(s.whale, 1000);
    io.whole(s.flakes);
    list(io, s.players, [&io](auto& p) {
        io.whole(p.id);
        io.place(p.x, MM);
        io.place(p.y, MM);
        io.place(p.z, MM);
        io.angle(p.yaw);
        io.fixed(p.pitch, 1000);
        io.whole(p.flags);
        io.byte(p.look);
        io.fixed(p.tank, 100);
        io.byte(p.layer);
        io.fixed(p.heat, 100);
        if constexpr (Io::reading) if (p.layer >= LAYER_COUNT) io.fail();
        if ((p.flags & FLAG::FIRE) == 0) return;
        io.place(p.fx, CM);
        io.place(p.fy, CM);
        io.place(p.fz, CM);
    });
    list(io, s.crew, [&io](auto& c) {
        io.byte(c.i);
        io.place(c.x, MM);
        io.place(c.y, MM);
        io.place(c.z, MM);
        io.angle(c.yaw);
        io.flag(c.thaw);
        io.flag(c.fire);
        if constexpr (Io::reading) if (c.i >= CREW_COUNT) io.fail();
        if (!c.fire) return;
        io.place(c.tx, CM);
        io.place(c.ty, CM);
        io.place(c.tz, CM);
    });
    list(io, s.floes, [&io](auto& f) {
        io.whole(f.id);
        io.place(f.x, MM);
        io.place(f.z, MM);
        io.place(f.r, 100);
        io.fixed(f.share, 100);
        io.fixed(f.left, 100);
    });
    list(io, s.cores, [&io](auto& c) {
        io.whole(c.id);
        io.fixed(c.k, 100);
    });
    io.whole(s.mole.id);
    if (s.mole.id != 0) {
        io.place(s.mole.x, CM);
        io.place(s.mole.y, CM);
        io.place(s.mole.z, CM);
    }
    io.flag(s.hasLamps);
    if (!s.hasLamps) return;
    list(io, s.lamps, [&io](auto& l) {
        io.whole(l.id);
        io.angle(l.yaw);
        io.fixed(l.pitch, 100);
        io.fixed(l.dist, 100);
    });
}

template <class Io, class H> void passHello(Io& io, H& h) {
    io.byte(h.era);
    io.flag(h.refresh);
    io.whole(h.you);
    io.flag(h.host);
    io.real(h.awaySeconds);
    io.real(h.awayAmount);
    io.whole(h.seed);
    passProgress(io, h.progress);
    list(io, h.items, [&io](auto& it) { passItem(io, it); });
    if constexpr (Io::reading) {
        for (std::size_t i = 0; i < h.items.size(); i++) {
            if (!isSane(h.items[i])) {
                if (!h.items[i].free) io.fail();
                h.items[i] = Item();                // something that a damaged save file lost
                h.items[i].free = true;
            }
            h.items[i].id = static_cast<int>(i);
        }
    }
    list(io, h.players, [&io](auto& p) { passPlayer(io, p); });
    passStats(io, h.stats);
    io.real(h.whale.progress);
    io.flag(h.whale.freed);
    io.real(h.whale.t0);
    io.real(h.cruise.until);
    io.real(h.cruise.len);
    io.maybe(h.sky.id);
    io.real(h.sky.t0);
    io.real(h.sky.until);
    io.maybe(h.special.id);
    io.real(h.special.until);
    io.real(h.happy.until);
    io.real(h.happy.next);
    for (auto* v : {&h.emberUntil, &h.starUntil, &h.hypeUntil, &h.sonarNext, &h.moleNext}) io.real(*v);
    list(io, h.orders, [&io](auto& o) { passOrder(io, o); });
    list(io, h.offer.cards, [&io](auto& c) { io.id(c); });
    io.whole(h.offer.left);
    io.flag(h.offer.swap);
    idSet(io, h.blends.known);
    for (const BlendId id : h.blends.known) io.real(h.blends.litres[id]);
    list(io, h.log, [&io](auto& l) {
        io.id(l.biome);
        traits(io, l.traits);
    });
    passChart(io, h.chart);
    list(io, h.gadgets, [&io](auto& g) { passGadget(io, g); });
    list(io, h.vents, [&io](auto& v) {
        io.whole(v.id);
        io.real(v.until);
    });
    list(io, h.stars, [&io](auto& s) {
        io.whole(s.id);
        for (auto* v : {&s.x, &s.y, &s.z}) io.place(*v, CM);
        io.real(s.until);
    });
    list(io, h.fallingStars, [&io](auto& s) {
        io.whole(s.id);
        for (auto* v : {&s.x, &s.y, &s.z, &s.dx, &s.dy, &s.dz}) io.place(*v, CM);
        io.real(s.at);
    });
    passSnapshot(io, h.now);
}

// Calls `one` with every field an event can have, always in the same order
template <class E, class One> void eachField(E& e, One one) {
    for (auto* v : {&e.flag, &e.tip, &e.special, &e.onIce}) one(*v);
    for (auto* v : {&e.who, &e.id, &e.kind, &e.n}) one(*v);
    for (auto* v : {&e.amount, &e.size, &e.power, &e.litres, &e.x, &e.y, &e.z, &e.lx, &e.ly, &e.lz, &e.vx, &e.vy, &e.vz, &e.t0, &e.until}) one(*v);
    one(e.text);
    one(e.ids);
    one(e.order);
    one(e.gadget);
}

bool isUsed(bool v) { return v; }
bool isUsed(int v) { return v != 0; }
bool isUsed(double v) { return v != 0; }
bool isUsed(const std::string& v) { return !v.empty(); }
bool isUsed(const std::vector<int>& v) { return !v.empty(); }
bool isUsed(const Order& v) { return isValid(v.kind); }
bool isUsed(const Gadget& v) { return v.id != 0; }

template <class Io, class T> void passField(Io& io, T& v) {
    using Plain = std::remove_const_t<T>;
    if constexpr (std::is_same_v<Plain, bool>) {
        if constexpr (Io::reading) v = true;        // that it is used is all there is to say
    } else if constexpr (std::is_same_v<Plain, int>) {
        io.whole(v);
    } else if constexpr (std::is_same_v<Plain, double>) {
        io.real(v);
    } else if constexpr (std::is_same_v<Plain, std::string>) {
        io.text(v);
    } else if constexpr (std::is_same_v<Plain, Order>) {
        passOrder(io, v);
    } else if constexpr (std::is_same_v<Plain, Gadget>) {
        passGadget(io, v);
    } else {
        list(io, v, [&io](auto& n) { io.whole(n); });
    }
}

// Most events only use a few fields: a mask in front says which ones follow
template <class Io, class E> void passEvent(Io& io, E& e) {
    int type = static_cast<int>(e.type);
    io.byte(type);
    if constexpr (Io::reading) {
        if (type <= 0 || type >= static_cast<int>(EventType::Count)) io.fail();
        else e.type = static_cast<EventType>(type);
    }
    std::uint32_t mask = 0, bit = 1;
    if constexpr (!Io::reading) {
        eachField(e, [&](const auto& v) {
            if (isUsed(v)) mask |= bit;
            bit <<= 1;
        });
        bit = 1;
    }
    io.bits(mask);
    eachField(e, [&](auto& v) {
        if ((mask & bit) != 0) passField(io, v);
        bit <<= 1;
    });
    if constexpr (Io::reading) for (const double v : {e.x, e.y, e.z, e.lx, e.ly, e.lz, e.vx, e.vy, e.vz}) if (std::fabs(v) > FAR_AWAY) io.fail();
}

template <class Io, class O> void passOp(Io& io, O& o) {
    int kind = static_cast<int>(o.kind);
    io.byte(kind);
    if constexpr (Io::reading) {
        if (kind >= static_cast<int>(IceOpKind::Count)) io.fail();
        else o.kind = static_cast<IceOpKind>(kind);
    }
    io.whole(o.seed);
    if (o.kind == IceOpKind::BreakOff) return;
    io.whole(o.cx);
    io.whole(o.cy);
    io.whole(o.cz);
    io.whole(o.r);
    io.whole(o.strength);
    io.whole(o.who);
}

template <class Io, class N> void passNews(Io& io, N& n) {
    list(io, n.ops, [&io](auto& o) { passOp(io, o); });
    list(io, n.hashes, [&io](auto& h) {
        io.whole(h.chunk);
        io.bits(h.sum);
        if constexpr (Io::reading) if (h.chunk < 0 || h.chunk >= CHUNKS) io.fail();
    });
    io.flag(n.hasStats);
    if (n.hasStats) passStats(io, n.stats);
    passChart(io, n.chart);
    list(io, n.mixes, [&io](auto& m) {
        io.whole(m.player);
        passMix(io, m.mix);
    });
    list(io, n.orders, [&io](auto& o) {
        io.whole(o.order);
        io.real(o.have);
    });
    list(io, n.blends, [&io](auto& b) {
        io.id(b.id);
        io.real(b.litres);
    });
    list(io, n.events, [&io](auto& e) { passEvent(io, e); });
}

template <class Io, class S> void passState(Io& io, S& s) {
    io.place(s.x, MM);
    io.place(s.y, MM);
    io.place(s.z, MM);
    io.angle(s.yaw);
    io.fixed(s.pitch, 1000);
    io.whole(s.flags);
    io.byte(s.look);
    if constexpr (Io::reading) if (s.flags < 0 || s.flags > 65535) io.fail();
    if ((s.flags & FLAG::FIRE) == 0) return;
    io.place(s.aimX, CM);
    io.place(s.aimY, CM);
    io.place(s.aimZ, CM);
    io.whole(s.target);
}

// The host tells everybody about some of these, and a mirror does not take places from another planet
template <class Io, class V> void passPoint(Io& io, V& v) {
    io.real(v);
    if constexpr (Io::reading) if (std::fabs(v) > FAR_AWAY) io.fail();
}

template <class Io, class A> void passAsk(Io& io, A& a) {
    switch (a.type) {
        case AskType::Ready: io.byte(a.a); break;
        case AskType::State:
            io.byte(a.a);
            io.whole(a.b);
            passState(io, a.state);
            break;
        case AskType::Buy: case AskType::Learn: case AskType::Perk: case AskType::DropOrder: case AskType::Voyage:
        case AskType::Emote: case AskType::Take: case AskType::Kick: case AskType::Chunk:
            io.whole(a.a);
            break;
        case AskType::Job: case AskType::Look:
            io.whole(a.a);
            io.whole(a.b);
            break;
        case AskType::Burrito: case AskType::Hook: case AskType::Ping:
            for (auto* v : {&a.x, &a.y, &a.z}) passPoint(io, *v);
            break;
        case AskType::Surge:
            for (auto* v : {&a.x, &a.y, &a.z, &a.k}) passPoint(io, *v);
            break;
        case AskType::Flop: passPoint(io, a.k); break;
        case AskType::Slap:
            io.whole(a.a);
            passPoint(io, a.x);
            passPoint(io, a.z);
            break;
        case AskType::Chat: case AskType::Cheat: io.text(a.text); break;
        case AskType::Place:
            io.id(a.gadget.type);
            io.flag(a.gadget.onShip);
            for (auto* v : {&a.gadget.x, &a.gadget.y, &a.gadget.z, &a.gadget.yaw}) passPoint(io, *v);
            break;
        case AskType::Swap: case AskType::Sonar: case AskType::HappyHour: case AskType::Cannon: case AskType::Squawk: break;
        case AskType::None: case AskType::Count: io.fail(); break;
    }
}

// --------------------------------------------------------------------- text ----

// The next character of UTF-8 text, -1 if the bytes make no sense (one of them is skipped then)
int nextLetter(std::string_view text, std::size_t& at) {
    const auto byteAt = [&](std::size_t i) { return i < text.size() ? static_cast<int>(static_cast<unsigned char>(text[i])) : -1; };
    const int first = byteAt(at++);
    if (first < 0x80) return first;
    const int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : 1;
    if (first < 0xC2 || first > 0xF4) return -1;
    int c = first & (0x3F >> more);
    for (int i = 0; i < more; i++) {
        const int next = byteAt(at + static_cast<std::size_t>(i));
        if (next < 0x80 || next > 0xBF) return -1;
        c = c * 64 + (next & 0x3F);
    }
    constexpr int LEAST[] = {0, 0x80, 0x800, 0x10000};
    if (c < LEAST[more] || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) return -1;
    at += static_cast<std::size_t>(more);
    return c;
}

bool isInvisible(int c) {
    return c < 0x20 || (c >= 0x7F && c <= 0x9F) || (c >= 0x200B && c <= 0x200F) || (c >= 0x2028 && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069);
}
bool isSpace(int c) {
    return c == 0x20 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF;
}

} // namespace protoparts

using namespace protoparts;

std::string cleanText(std::string_view raw, int most) {
    std::string out;
    bool gap = false;                               // a space is due, if anything else follows
    int length = 0;                                 // in UTF-16 units: an emoji counts as two
    for (std::size_t at = 0; at < raw.size();) {
        const std::size_t from = at;
        const int c = nextLetter(raw, at);
        if (c < 0 || isInvisible(c)) continue;
        if (isSpace(c)) {
            gap = !out.empty();
            continue;
        }
        const int units = (gap ? 1 : 0) + (c > 0xFFFF ? 2 : 1);
        if (length + units > most) break;
        length += units;
        if (gap) out += ' ';
        gap = false;
        out.append(raw.substr(from, at - from));
    }
    return out;
}

// ---------------------------------------------------------------- the ends ----

Bytes pack(const Hello& m) {
    Writer io(static_cast<int>(HostMessage::Hello));
    io.whole(PROTOCOL);
    passHello(io, m);
    return io.take();
}
bool unpack(const std::uint8_t* data, std::size_t size, Hello& out) {
    Reader io(data, size, static_cast<int>(HostMessage::Hello));
    int version = 0;
    io.whole(version);
    if (version != PROTOCOL) return false;
    out = Hello();
    passHello(io, out);
    return io.done();
}

bool isOtherVersion(const std::uint8_t* data, std::size_t size) {
    Reader io(data, size, static_cast<int>(HostMessage::Hello));
    int version = PROTOCOL;
    io.whole(version);
    return io.ok() && version != PROTOCOL;
}

Bytes pack(const News& m) {
    Writer io(static_cast<int>(HostMessage::News));
    passNews(io, m);
    return io.take();
}
bool unpack(const std::uint8_t* data, std::size_t size, News& out) {
    Reader io(data, size, static_cast<int>(HostMessage::News));
    out = News();
    passNews(io, out);
    return io.done();
}

Bytes pack(const Snapshot& m, int era) {
    Writer io(static_cast<int>(HostMessage::Snapshot));
    io.byte(era);
    passSnapshot(io, m);
    return io.take();
}
bool unpack(const std::uint8_t* data, std::size_t size, Snapshot& out, int& era) {
    Reader io(data, size, static_cast<int>(HostMessage::Snapshot));
    io.byte(era);
    out = Snapshot();
    passSnapshot(io, out);
    return io.done();
}

Bytes packChunk(int chunk, const Bytes& voxels) {
    Writer io(static_cast<int>(HostMessage::Chunk));
    io.whole(chunk);
    io.raw(voxels, voxels.size());
    return io.take();
}
bool unpackChunk(const std::uint8_t* data, std::size_t size, int& chunk, Bytes& voxels) {
    Reader io(data, size, static_cast<int>(HostMessage::Chunk));
    io.whole(chunk);
    io.raw(voxels, static_cast<std::size_t>(CHUNK_BYTES));
    return io.done() && chunk >= 0 && chunk < CHUNKS;
}

Bytes packBye(const std::string& why) {
    Writer io(static_cast<int>(HostMessage::Bye));
    io.text(why);
    return io.take();
}
bool unpackBye(const std::uint8_t* data, std::size_t size, std::string& why) {
    Reader io(data, size, static_cast<int>(HostMessage::Bye));
    io.text(why);
    return io.done();
}

HostMessage hostMessageOf(const std::uint8_t* data, std::size_t size) {
    return data != nullptr && size > 0 && data[0] <= static_cast<std::uint8_t>(HostMessage::Bye) ? static_cast<HostMessage>(data[0]) : HostMessage::None;
}

Bytes pack(const Ask& m) {
    Writer io(static_cast<int>(m.type));
    passAsk(io, m);
    return io.take();
}
bool unpack(const std::uint8_t* data, std::size_t size, Ask& out) {
    if (data == nullptr || size == 0 || size > MAX_ASK_BYTES || data[0] >= static_cast<std::uint8_t>(AskType::Count)) return false;
    out = Ask();
    out.type = static_cast<AskType>(data[0]);
    Reader io(data, size, data[0]);
    passAsk(io, out);
    return io.done();
}

} // namespace tip

#include "FpStrictEnd.h"
