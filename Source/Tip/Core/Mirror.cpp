#include "Mirror.h"
#include "JsMath.h"
#include "MoveParts.h"
#include "Proto.h"
#include "Ship.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "FpStrictBegin.h"

namespace tip {

using namespace moveparts;

namespace mirrorparts {

constexpr double DELAY = 0.12;                      // everybody else is shown this late, so that the next snapshot is there in time
constexpr std::size_t BUFFERED = 40;                // snapshots, two seconds
constexpr std::size_t MOST_MARKS = 4000;            // if nobody takes them away
constexpr std::size_t MOST_PIECES = 200;
constexpr std::size_t PIECE_VOXELS = 30;            // smaller crumbs just vanish
constexpr double SONAR_REACH = 20;
constexpr int MOST_CARDS = 1000;                    // still to choose; the real number is below ten

template <class List> void keepLast(List& list, std::size_t most) {
    if (list.size() > most) list.erase(list.begin(), list.begin() + static_cast<std::ptrdiff_t>(list.size() - most / 2));
}

template <class List, class Id> auto findId(List& list, Id id) {
    return std::find_if(list.begin(), list.end(), [id](const auto& x) { return x.id == id; });
}
// takes the entry with this id out of the list; false if there is none
template <class List> bool dropId(List& list, int id) {
    return std::erase_if(list, [id](const auto& x) { return x.id == id; }) > 0;
}

Bytes simple(AskType type, int a = 0, int b = 0) {
    Ask m;
    m.type = type;
    m.a = a;
    m.b = b;
    return pack(m);
}
Bytes pointed(AskType type, double x, double y, double z, double k = 0, int a = 0) {
    Ask m;
    m.type = type;
    m.a = a;
    m.x = x;
    m.y = y;
    m.z = z;
    m.k = k;
    return pack(m);
}

} // namespace mirrorparts

using namespace mirrorparts;

Mirror::Mirror() = default;
Mirror::~Mirror() = default;

// ------------------------------------------------------------- feeding it ----

void Mirror::setIce(Bytes raw) {
    if (raw.size() == static_cast<std::size_t>(VOXELS)) nextIce_ = std::move(raw);
}

void Mirror::receive(const std::uint8_t* data, std::size_t size) {
    switch (hostMessageOf(data, size)) {
        case HostMessage::Hello: {
            Hello h;
            if (unpack(data, size, h)) welcome(h);
            else if (isOtherVersion(data, size)) {
                Event e;
                e.type = EventType::Bye;
                e.text = "The host plays another version of the game.";
                show(std::move(e));
            }
            break;
        }
        case HostMessage::News: {
            News n;
            if (ready_ && unpack(data, size, n)) news(n);
            break;
        }
        case HostMessage::Snapshot: {
            Snapshot s;
            int era = 0;
            // they may come late or twice, and from the iceberg we have just left
            if (ready_ && unpack(data, size, s, era) && era == era_ && s.tick > lastTick_) snapshot(s);
            break;
        }
        case HostMessage::Chunk: {
            int chunk = 0;
            Bytes voxels;
            if (ready_ && unpackChunk(data, size, chunk, voxels)) repaired(chunk, voxels);
            break;
        }
        case HostMessage::Bye: {
            Event e;
            e.type = EventType::Bye;
            if (!unpackBye(data, size, e.text)) return;
            e.text = cleanText(e.text, 200);
            show(std::move(e));
            break;
        }
        case HostMessage::None: return;
    }
    silence = 0;
}

void Mirror::welcome(const Hello& h) {
    const bool sameBerg = h.refresh;
    if (sameBerg ? !ready_ || h.era != era_ : nextIce_.empty()) return;
    if (!sameBerg) {
        field = Field(std::move(nextIce_));
        nextIce_ = Bytes();
        dirty_.clear();
        dirty_.addAll();
        touched_.clear();
        melts_.clear();
        pieces_.clear();
        others.clear();
        crew.clear();
        synced_ = false;
        lamps.clear();
        selling = false;
        topSeen = 0;
    }
    buffer_.clear();
    era_ = h.era;
    you = h.you;
    host = h.host;
    seed = h.seed;
    progress = h.progress;
    items = h.items;
    players = h.players;
    totals = endStats = h.stats;
    whale = h.whale;
    cruise = h.cruise;
    sky = h.sky;
    special = h.special;
    happy = h.happy;
    emberUntil = h.emberUntil;
    starUntil = h.starUntil;
    hypeUntil = h.hypeUntil;
    sonarNext = h.sonarNext;
    moleNext = h.moleNext;
    if (!sameBerg) burritoAt = -99;
    orders = h.orders;
    offer = h.offer;
    offer.left = std::clamp(offer.left, -MOST_CARDS, MOST_CARDS);
    blends = h.blends;
    log = h.log;
    chart = h.chart;
    gadgets = h.gadgets;
    vents = h.vents;
    stars = h.stars;
    fallingStars = h.fallingStars;

    ready_ = true;
    clock = h.now.time;
    w = h.now.w;
    shipX = h.now.shipX;
    rising = 0;
    restat();
    snapshot(h.now);
    topSeen = std::max(topSeen, layerAtLocalY(PEAK_Y - std::max(w, RISES[nth(rise)].w)));           // it may be on its way up
    if (sameBerg) return;

    spawn = {shipX - 0.6, SHIP::deckY + 0.1, 0};
    for (const Snapshot::Player& p : h.now.players) if (p.id == you) spawn = {p.x, p.y + 0.1, p.z};
    outgoing_.push_back(simple(AskType::Ready, era_));
    Event e;
    e.type = EventType::Welcome;
    e.n = progress.voyage;
    e.flag = !everReady_;
    e.amount = h.awayAmount;
    e.size = h.awaySeconds;
    everReady_ = true;
    show(std::move(e));
}

void Mirror::news(const News& n) {
    if (n.hasStats) totals = n.stats;
    if (!n.chart.empty()) chart = n.chart;
    for (const News::TankMix& m : n.mixes) if (PlayerInfo* const p = findPlayer(m.player)) p->mix = m.mix;
    if (!n.mixes.empty()) shareMix();

    applyOps(n.ops);
    for (const News::Hash& h : n.hashes) {
        if (chunkHash(field, h.chunk) == h.sum) continue;
        repairs++;
        outgoing_.push_back(simple(AskType::Chunk, h.chunk));
    }
    for (Event e : n.events) if (applyEvent(e)) show(std::move(e));
    for (const News::Poured& b : n.blends) if (blends.known.has(b.id)) blends.litres[b.id] = b.litres;
    for (const News::Moved& m : n.orders) if (const auto o = findId(orders, m.order); o != orders.end()) o->have = m.have;
}

void Mirror::snapshot(const Snapshot& s) {
    lastTick_ = s.tick;
    // The host's clock as seen from here. The quickest messages are the most honest ones, so it follows those.
    const double seen = s.time - now_;
    if (!synced_ || std::fabs(seen - offset_) > 1) offset_ = seen;
    else offset_ += (seen - offset_) * (seen > offset_ ? 0.2 : 0.02);
    synced_ = true;
    buffer_.push_back(s);
    if (buffer_.size() > BUFFERED) buffer_.erase(buffer_.begin());

    money = s.money;
    income = s.income;
    flakes = s.flakes;
    melted = s.melted;
    meltRate = s.meltRate;
    rise = std::clamp(s.rise, 0, RISE_COUNT - 1);
    if (!whale.freed) whale.progress = s.whale;
    floes = s.floes;
    cores = s.cores;
    mole = s.mole;
    if (s.hasLamps) lamps = s.lamps;
    for (const Snapshot::Player& p : s.players) {
        if (p.id != you) continue;
        selling = tank > p.tank + 1e-3 && atBar(p.x - s.shipX, p.y, p.z);
        tank = p.tank;
        layer = p.layer;
        heat = p.heat;
    }
    shareMix();
}

void Mirror::repaired(int chunk, const Bytes& voxels) {
    if (!writeChunk(field, chunk, voxels.data(), voxels.size())) return;
    const int x = chunk % CNX * CHUNK, y = chunk / CNX % CNY * CHUNK, z = chunk / (CNX * CNY) * CHUNK, last = CHUNK - 1;
    dirty_.addBox(x, y, z, x + last, y + last, z + last);
    touched_.push_back({x, y, z, x + last, y + last, z + last});
}

// ---------------------------------------------------------------- the ice ----

void Mirror::applyOps(const std::vector<IceOp>& ops) {
    for (const IceOp& op : ops) {
        if (op.kind == IceOpKind::BreakOff) {
            Piece piece = extractPiece(field, op.seed, &dirty_);
            if (piece.empty()) continue;
            touched_.push_back({piece.x0, piece.y0, piece.z0, piece.x1, piece.y1, piece.z1});
            if (piece.list.size() > PIECE_VOXELS) pieces_.push_back({op.seed, std::move(piece)});
            continue;
        }
        if (op.r <= 0 || op.r > MAX_OP_RADIUS || applyMelt(field, op, nullptr, &dirty_) == 0) continue;
        const auto voxel = [](int sixteenths) { return static_cast<int>(std::floor(sixteenths / 16.0)); };
        touched_.push_back({voxel(op.cx - op.r), voxel(op.cy - op.r), voxel(op.cz - op.r), voxel(op.cx + op.r) + 1, voxel(op.cy + op.r) + 1, voxel(op.cz + op.r) + 1});
        const Vec3 p = toWorld(op.cx / 32.0, op.cy / 32.0, op.cz / 32.0);
        melts_.push_back({p.x, p.y, p.z, op.r / 32.0, layerAtLocalY(op.cy / 32.0), op.who, op.kind});
    }
    keepLast(melts_, MOST_MARKS);
    keepLast(pieces_, MOST_PIECES);
    if (touched_.size() > MOST_MARKS) touched_ = {{0, 0, 0, NX - 1, NY - 1, NZ - 1}};
}

// ----------------------------------------------------------------- events ----

void Mirror::show(Event e) {
    events_.push_back(std::move(e));
    keepLast(events_, MOST_MARKS);
}

void Mirror::place(Event& e) const {
    const Vec3 p = toWorld(e.lx, e.ly, e.lz);
    e.x = p.x;
    e.y = p.y;
    e.z = p.z;
    e.layer = layerAtLocalY(e.ly);
}

bool Mirror::placeAtItem(Event& e) {
    if (e.id < 0 || e.id >= static_cast<int>(items.size())) return false;
    const Item& it = items[nth(e.id)];
    e.onIce = true;
    e.lx = it.x;
    e.ly = it.y;
    e.lz = it.z;
    place(e);
    e.layer = it.layer;
    return true;
}

bool Mirror::applyEvent(Event& e) {
    if (e.onIce) place(e);
    switch (e.type) {
        case EventType::Join: {
            if (e.id < 1 || !isValid(idAt<HatId>(e.n)) || e.kind < 0 || e.kind >= COLOR_COUNT) return false;
            e.text = cleanText(e.text, MAX_NAME);
            e.flag = e.id == you;
            if (findPlayer(e.id) == nullptr) players.emplace_back().id = e.id;
            PlayerInfo& p = *findPlayer(e.id);
            p.name = e.text;
            p.color = e.kind;
            p.hat = idAt<HatId>(e.n);
            p.perks.clear();
            for (std::size_t i = 0; i + 1 < e.ids.size(); i += 2) {               // cards it already has: id, how many
                const PerkId id = idAt<PerkId>(e.ids[i]);
                if (isValid(id)) p.perks.set(id, std::clamp(e.ids[i + 1], 0, info(id).max));
            }
            e.ids.clear();
            restat();
            return true;
        }
        case EventType::Leave:
            e.text = cleanText(e.text, MAX_NAME);
            dropId(players, e.id);
            return true;
        case EventType::Look: {
            PlayerInfo* const p = findPlayer(e.id);
            if (p == nullptr || !isValid(idAt<HatId>(e.n)) || e.kind < 0 || e.kind >= COLOR_COUNT) return false;
            p->color = e.kind;
            p->hat = idAt<HatId>(e.n);
            return true;
        }
        case EventType::Buy: {
            const UpgradeId id = idAt<UpgradeId>(e.kind);
            if (!isValid(id) || e.n < 0 || e.n > info(id).max) return false;
            progress.levels[id] = e.n;
            restat();
            return true;
        }
        case EventType::Learn: {
            if (!isValid(idAt<ResearchId>(e.kind))) return false;
            progress.research.add(idAt<ResearchId>(e.kind));
            restat();
            return true;
        }
        case EventType::Offer: {
            if (e.id != you) return false;
            offer.cards.clear();
            for (const int n : e.ids) if (isValid(idAt<PerkId>(n))) offer.cards.push_back(idAt<PerkId>(n));
            offer.left = std::clamp(e.n, -MOST_CARDS, MOST_CARDS);
            offer.swap = e.flag;
            return !offer.cards.empty();
        }
        case EventType::Perk: {
            const PerkId id = idAt<PerkId>(e.kind);
            PlayerInfo* const p = findPlayer(e.who);
            if (!isValid(id) || p == nullptr || e.n < 1 || e.n > info(id).max) return false;
            p->perks.set(id, e.n);
            if (e.who == you) offer = Offer();
            restat();
            return true;
        }
        case EventType::Job: {
            const JobId job = idAt<JobId>(e.kind);
            if (!isValid(job) || e.id < 0 || e.id >= CREW_COUNT) return false;
            progress.jobs[nth(e.id)] = job;
            e.flag = FAVOURITE_JOB[nth(e.id)] == job;
            restat();
            return true;
        }
        case EventType::Hype:
            e.flag = std::find(e.ids.begin(), e.ids.end(), you) != e.ids.end();
            if (e.flag) hypeUntil = e.until;
            return true;
        case EventType::Chat:
            e.text = cleanText(e.text, MAX_CHAT);
            return !e.text.empty() && findPlayer(e.who) != nullptr;
        case EventType::Sonar:
            sonarNext = e.until;
            listenFor(e);
            return true;
        case EventType::Cruise:
            cruise = {e.until, e.size};
            return true;
        case EventType::Weather:
            sky = {idAt<WeatherId>(e.kind), e.t0, e.until};
            if (!isValid(sky.id)) sky = Sky();
            e.kind = num(sky.id);
            return true;
        case EventType::Free: case EventType::Vent: case EventType::Bell: case EventType::Chord: case EventType::Calve: case EventType::Rise:
        case EventType::Whale: case EventType::Meteor: case EventType::Crash: case EventType::Star: case EventType::StarMoved: case EventType::Flake:
            return applyBerg(e);
        case EventType::Pour: case EventType::Blend: case EventType::OrderNew: case EventType::OrderDone: case EventType::OrderGone:
        case EventType::Special: case EventType::Happy:
            return applyBar(e);
        case EventType::GadgetPut: case EventType::GadgetGone: case EventType::GadgetMoved: case EventType::Paid:
            return applyGadget(e);
        case EventType::Throw:
            if (e.who == you) burritoAt = clock;
            return true;
        case EventType::Voyage: case EventType::Crack: case EventType::Surge: case EventType::Flop: case EventType::Boom:
        case EventType::Fizz: case EventType::Sold: case EventType::CrewSold: case EventType::Hook: case EventType::Cannon: case EventType::Slap:
        case EventType::Squawk: case EventType::Ping: case EventType::Emote:
            return true;                            // nothing to remember
        default:
            return false;                           // Welcome and Bye have their own messages
    }
}

bool Mirror::applyBerg(Event& e) {
    switch (e.type) {
        case EventType::Free: {
            if (!placeAtItem(e) || items[nth(e.id)].free) return false;
            Item& it = items[nth(e.id)];
            it.free = true;
            e.kind = num(it.kind);
            e.n = it.type;
            if (it.kind == ItemKind::Ember) emberUntil = e.until;
            if (it.kind == ItemKind::Relic) progress.relics.add(it.relic());
            if (it.kind == ItemKind::Hat) progress.hats.add(it.hat());
            if (it.kind == ItemKind::Crew && !progress.hasCrew(it.type)) progress.crewIds.push_back(it.type);
            if (it.kind == ItemKind::Note && !progress.hasNote(it.type)) progress.notes.push_back(it.type);
            restat();
            return true;
        }
        case EventType::Vent:
            if (!placeAtItem(e) || items[nth(e.id)].free) return false;
            items[nth(e.id)].free = true;
            std::erase_if(vents, [this](const OpenVent& v) { return v.until < clock - 5; });
            vents.push_back({e.id, e.until});
            return true;
        case EventType::Bell:
            if (!placeAtItem(e)) return false;
            e.kind = items[nth(e.id)].type;
            return true;
        case EventType::Chord: {
            std::erase_if(e.ids, [this](int id) { return id < 0 || id >= static_cast<int>(items.size()); });
            if (e.ids.empty()) return false;
            for (const int id : e.ids) items[nth(id)].free = true;
            const int id = e.id;
            e.id = e.ids.front();
            placeAtItem(e);
            e.id = id;
            return true;
        }
        case EventType::Calve:
            totals.biggest = std::max(totals.biggest, e.size);
            return true;
        case EventType::Rise:
            e.layer = layerAtLocalY(PEAK_Y - e.size);
            e.flag = e.layer > topSeen;
            topSeen = std::max(topSeen, e.layer);
            if (!offer.cards.empty()) offer.left += static_cast<int>(std::count(PERK_RISES.begin(), PERK_RISES.end(), e.n));      // another card for later
            return true;
        case EventType::Whale:
            whale = {1, true, e.t0};
            endStats = totals;
            return true;
        case EventType::Meteor:
            fallingStars.push_back({e.id, e.lx, e.ly, e.lz, e.vx, e.vy, e.vz, e.until});
            return true;
        case EventType::Crash:
            dropId(fallingStars, e.id);
            stars.push_back({e.id, e.lx, e.ly, e.lz, e.until});
            return true;
        case EventType::StarMoved:
            if (const auto s = findId(stars, e.id); s != stars.end()) s->y = e.ly;
            return false;
        case EventType::Star:
            if (!dropId(stars, e.id)) return false;
            if (e.who == you) starUntil = e.until;
            return true;
        default: {                                  // Flake
            if (!isValid(idAt<FlakeWhy>(e.kind))) return false;
            if (placeAtItem(e)) return true;
            e.id = -1;
            // nothing in the ice to point at: above whoever got it, or above the ship
            Vec3 p = {shipX, 4, 0};
            for (const Snapshot::Player& o : buffer_.back().players) if (o.id == e.who) p = {o.x, o.y, o.z};
            e.x = p.x;
            e.y = p.y;
            e.z = p.z;
            return true;
        }
    }
}

bool Mirror::applyBar(Event& e) {
    switch (e.type) {
        case EventType::Pour:
            e.kind = num(idAt<BlendId>(e.kind));
            return true;
        case EventType::Blend: {
            const BlendId id = idAt<BlendId>(e.kind);
            if (!isValid(id)) return false;
            if (blends.known.add(id)) blends.litres[id] = 0.01;
            return true;
        }
        case EventType::OrderNew:
            if (!isSane(e.order) || findId(orders, e.order.id) != orders.end()) return false;
            orders.push_back(e.order);
            return true;
        case EventType::Special:
            if (!isValid(idAt<BlendId>(e.kind))) return false;
            special = {idAt<BlendId>(e.kind), e.until};
            return true;
        case EventType::Happy:
            happy = {e.until, e.t0};
            return true;
        default:                                    // OrderDone, OrderGone
            return isSane(e.order) && dropId(orders, e.order.id);
    }
}

bool Mirror::applyGadget(Event& e) {
    const auto stand = [&](const Gadget& g) {
        const Vec3 p = gadgetPlace(g, 0);
        e.x = p.x;
        e.y = p.y;
        e.z = p.z;
    };
    if (e.type == EventType::GadgetPut) {
        if (!isSane(e.gadget) || gadget(e.gadget.id) != nullptr) return false;
        gadgets.push_back(e.gadget);
        stand(e.gadget);
        return true;
    }
    const auto g = findId(gadgets, e.id);
    if (g == gadgets.end()) return false;
    if (e.type == EventType::GadgetMoved) {
        g->y = e.ly;
        return false;
    }
    stand(*g);
    if (e.type == EventType::Paid) return true;
    e.kind = num(g->type);                          // GadgetGone
    e.n = num(idAt<GadgetGoneWhy>(e.n));
    moleNext = e.until;
    gadgets.erase(g);
    dropId(lamps, e.id);
    return true;
}

// Sixteen things around the ping, close and precious ones first; crystals can be seen anyway
void Mirror::listenFor(Event& e) const {
    struct Found { double away; int id; };
    std::vector<Found> found;
    for (const Item& it : items) {
        if (it.free || it.loot() == LootId::Crystal || it.y < seaY() - 4) continue;
        const double d = js::hypot(it.x - e.lx, it.y - e.ly, it.z - e.lz);
        const double dull = it.kind != ItemKind::Loot ? 0 : info(it.loot()).tanks >= 1.4 ? 4 : 12;
        if (d < SONAR_REACH) found.push_back({d + dull, it.id});
    }
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.away < b.away; });
    e.ids.clear();
    for (std::size_t i = 0; i < found.size() && i < 16; i++) e.ids.push_back(found[i].id);
}

// ---------------------------------------------------------- every frame ----

void Mirror::advance(double dt) {
    if (!(dt > 0) || !std::isfinite(dt)) return;
    now_ += dt;
    silence += dt;
    if (!ready_ || buffer_.empty()) return;
    // the shared clock, nudged gently so that waves never jump
    const double step = std::min(dt, 0.05);
    clock += step;
    const double off = now_ + offset_ - DELAY - clock;
    clock += std::fabs(off) > 0.6 ? off : off * std::min(1.0, step * 3);

    std::size_t passed = 0;
    while (buffer_.size() - passed > 2 && buffer_[passed + 1].time <= clock) passed++;
    buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(passed));
    const Snapshot& from = buffer_.front();
    const Snapshot& to = buffer_.size() > 1 ? buffer_[1] : from;
    const double share = to.time > from.time ? limited((clock - from.time) / (to.time - from.time), 0, 1.2) : 1;
    const double before = w;
    w = between(from.w, to.w, share);
    shipX = between(from.shipX, to.shipX, share);
    rising = std::max(0.0, w - before) / step;
    movePenguins(from, to, share, step);
    moveCrew(from, to, share, step);
}

void Mirror::movePenguins(const Snapshot& from, const Snapshot& to, double share, double dt) {
    std::vector<Penguin> now;
    now.reserve(to.players.size());
    const double soft = ease(dt, 14);
    for (const Snapshot::Player& b : to.players) {
        const PlayerInfo* const who = player(b.id);
        if (b.id == you || who == nullptr) continue;
        const auto before = findId(from.players, b.id);
        const Snapshot::Player& a = before != from.players.end() ? *before : b;
        const auto old = findId(others, b.id);
        Penguin p;
        if (old != others.end()) {
            p = *old;
        } else {
            p.id = b.id;
            p.x = b.x;
            p.y = b.y;
            p.z = b.z;
            p.tank = b.tank;
        }
        p.jumped = js::hypot(a.x - b.x, a.y - b.y, a.z - b.z) > 9;
        const double k = p.jumped ? 1 : share, x = between(a.x, b.x, k), y = between(a.y, b.y, k), z = between(a.z, b.z, k);
        if (!p.jumped) {
            p.vx += ((x - p.x) / dt - p.vx) * soft;
            p.vy += ((y - p.y) / dt - p.vy) * soft;
            p.vz += ((z - p.z) / dt - p.vz) * soft;
        }
        p.x = x;
        p.y = y;
        p.z = z;
        p.yaw = turned(a.yaw, b.yaw, k);
        p.pitch = between(a.pitch, b.pitch, k);
        p.flags = b.flags;
        p.look = b.look;
        p.layer = b.layer;
        p.heat = b.heat;
        p.firing = (b.flags & FLAG::FIRE) != 0;
        if (p.firing) {
            const Snapshot::Player& f = (a.flags & FLAG::FIRE) != 0 ? a : b;
            p.target = toWorld(between(f.fx, b.fx, k), between(f.fy, b.fy, k), between(f.fz, b.fz, k));
        }
        if (p.tick != to.tick) {
            p.selling = b.tank < p.tank - 1e-3 && atBar(x - shipX, y, z);
            p.tank = b.tank;
            p.tick = to.tick;
        }
        p.fill = who->tankSize > 0 ? std::min(1.0, p.tank / who->tankSize) : 0;
        now.push_back(p);
    }
    others = std::move(now);
}

void Mirror::moveCrew(const Snapshot& from, const Snapshot& to, double share, double dt) {
    std::vector<CrewMate> now;
    now.reserve(to.crew.size());
    const double soft = ease(dt, 6);
    for (const Snapshot::Mate& b : to.crew) {
        // old saves can have the same one twice: the first stays the first, the second the second
        const auto twins = std::count_if(now.begin(), now.end(), [&b](const CrewMate& c) { return c.i == b.i; });
        const auto mate = [&b, twins](auto& list) {
            auto skip = twins;
            return std::find_if(list.begin(), list.end(), [&b, &skip](const auto& c) { return c.i == b.i && skip-- == 0; });
        };
        const auto before = mate(from.crew);
        const Snapshot::Mate& a = before != from.crew.end() ? *before : b;
        const auto old = mate(crew);
        CrewMate c;
        if (old != crew.end()) {
            c = *old;
        } else {
            c.i = b.i;
            c.x = b.x;
            c.y = b.y;
            c.z = b.z;
            c.yaw = b.yaw;
        }
        const double x = between(a.x, b.x, share), y = between(a.y, b.y, share), z = between(a.z, b.z, share);
        c.vx += ((x - c.x) / dt - c.vx) * soft;
        c.vy += ((y - c.y) / dt - c.vy) * soft;
        c.vz += ((z - c.z) / dt - c.vz) * soft;
        c.x = x;
        c.y = y;
        c.z = z;
        c.yaw = turned(c.yaw, b.yaw, ease(dt, 5));
        c.thawing = b.thaw;
        c.firing = b.fire;
        if (b.fire) c.target = toWorld(b.tx, b.ty, b.tz);
        now.push_back(c);
    }
    crew = std::move(now);
}

// --------------------------------------------------------- what is new ----

std::vector<Event> Mirror::takeEvents() { return std::exchange(events_, {}); }
std::vector<MeltMark> Mirror::takeMelts() { return std::exchange(melts_, {}); }
std::vector<BrokenPiece> Mirror::takePieces() { return std::exchange(pieces_, {}); }
std::vector<int> Mirror::takeDirtyChunks() { return dirty_.take(); }
std::vector<VoxelBox> Mirror::takeTouched() { return std::exchange(touched_, {}); }
std::vector<Bytes> Mirror::takeOutgoing() { return std::exchange(outgoing_, {}); }

// --------------------------------------------------------------- messages ----

Bytes Mirror::askState(const MyState& state) {
    if (!ready_) return {};
    Ask m;
    m.type = AskType::State;
    m.a = era_;
    m.b = stateNo_ = (stateNo_ + 1) & 0xFFFF;
    m.state = state;
    return pack(m);
}
Bytes Mirror::askBuy(UpgradeId id) { return simple(AskType::Buy, num(id)); }
Bytes Mirror::askLearn(ResearchId id) { return simple(AskType::Learn, num(id)); }
Bytes Mirror::askPerk(int card) { return simple(AskType::Perk, card); }
Bytes Mirror::askSwap() { return simple(AskType::Swap); }
Bytes Mirror::askJob(int crewId, JobId job) { return simple(AskType::Job, crewId, num(job)); }
Bytes Mirror::askDropOrder(int orderId) { return simple(AskType::DropOrder, orderId); }
Bytes Mirror::askVoyage(int chartIndex) { return simple(AskType::Voyage, chartIndex); }
Bytes Mirror::askLook(int color, HatId hat) { return simple(AskType::Look, color, num(hat)); }
Bytes Mirror::askBurrito(double dx, double dy, double dz) { return pointed(AskType::Burrito, dx, dy, dz); }
Bytes Mirror::askSurge(double lx, double ly, double lz, double charge) { return pointed(AskType::Surge, lx, ly, lz, charge); }
Bytes Mirror::askFlop(double speed) { return pointed(AskType::Flop, 0, 0, 0, speed); }
Bytes Mirror::askSonar() { return simple(AskType::Sonar); }
Bytes Mirror::askHappyHour() { return simple(AskType::HappyHour); }
Bytes Mirror::askHook(double x, double y, double z) { return pointed(AskType::Hook, x, y, z); }
Bytes Mirror::askCannon() { return simple(AskType::Cannon); }
Bytes Mirror::askSlap(int target, double dx, double dz) { return pointed(AskType::Slap, dx, 0, dz, 0, target); }
Bytes Mirror::askSquawk() { return simple(AskType::Squawk); }
Bytes Mirror::askPing(double x, double y, double z) { return pointed(AskType::Ping, x, y, z); }
Bytes Mirror::askEmote(int id) { return simple(AskType::Emote, id); }
Bytes Mirror::askTake(int gadgetId) { return simple(AskType::Take, gadgetId); }
Bytes Mirror::askKick(int target) { return simple(AskType::Kick, target); }
Bytes Mirror::askChat(std::string_view text) {
    Ask m;
    m.type = AskType::Chat;
    m.text = cleanText(text, MAX_CHAT);
    return pack(m);
}
Bytes Mirror::askCheat(std::string_view command) {
    Ask m;
    m.type = AskType::Cheat;
    m.text = command;
    return pack(m);
}
Bytes Mirror::askPlace(const Gadget& where) {
    Ask m;
    m.type = AskType::Place;
    m.gadget = where;
    return pack(m);
}

// ---------------------------------------------------------------- helpers ----

void Mirror::restat() {
    team = teamStats(progress);
    for (PlayerInfo& p : players) {
        const PlayerStats s = personalStats(team, p.perks);
        p.tankSize = s.tank;
        if (p.id == you) me = s;
    }
}

void Mirror::shareMix() {
    const PlayerInfo* const p = player(you);
    const double sum = p != nullptr ? mixTotal(p->mix) : 0;
    for (std::size_t i = 0; i < mix.size(); i++) mix[i] = sum > 0.001 ? (p->mix[i] / sum) * tank : 0;
}

PlayerInfo* Mirror::findPlayer(int id) {
    const auto p = findId(players, id);
    return p != players.end() ? &*p : nullptr;
}
double Mirror::seaY() const { return PEAK_Y - w; }

Vec3 Mirror::toWorld(double lx, double ly, double lz) const { return {lx - AXIS, ly - PEAK_Y + w, lz - AXIS}; }

Vec3 Mirror::toLocal(double x, double y, double z) const { return {x + AXIS, y + PEAK_Y - w, z + AXIS}; }

const PlayerInfo* Mirror::player(int id) const {
    const auto p = findId(players, id);
    return p != players.end() ? &*p : nullptr;
}
const Penguin* Mirror::penguin(int id) const {
    const auto p = findId(others, id);
    return p != others.end() ? &*p : nullptr;
}
const Gadget* Mirror::gadget(int id) const {
    const auto g = findId(gadgets, id);
    return g != gadgets.end() ? &*g : nullptr;
}

Vec3 Mirror::gadgetPlace(const Gadget& g, double bob) const {
    if (g.onShip) return {shipX + g.x, g.y + bob, g.z};
    if (g.type == GadgetId::Mole && mole.id == g.id) return toWorld(mole.x, mole.y, mole.z);
    return toWorld(g.x, g.y, g.z);
}

std::string Mirror::nameOf(int who) const {
    if (who == 0) return "Gravity";
    if (const int crewId = whoIsCrew(who); crewId >= 0) return crewId < CREW_COUNT ? CREW[nth(crewId)].name : "Somebody";
    if (who < 0) {
        const Gadget* const g = gadget(whoIsGadget(who));
        return g != nullptr && g->type == GadgetId::Mole ? "The Mole" : "A heat lamp";
    }
    const PlayerInfo* const p = player(who);
    return p != nullptr ? p->name : "Somebody";
}

double Mirror::priceFactor() const {
    return (cruise.until > clock ? 2 : 1) * (happy.until > clock ? 2 : 1) * (isValid(sky.id) ? info(sky.id).price : 1);
}

double Mirror::tankWorth() const {
    const LitreValue q = litreValue(mix, me.blend, me.perfect);
    const bool twice = isValid(q.blend.id) && team.special && special.id == q.blend.id;
    return q.value * mixTotal(mix) * team.price * priceFactor() * (twice ? 2 : 1);
}

// What is in the tank, and what could become of it
TankNote Mirror::tankNote(BlendId pinned, bool pouring) const {
    const double sum = mixTotal(mix), size = me.tank;
    const BlendMatch b = litreValue(mix, me.blend, me.perfect).blend;
    const bool full = tank >= size * 0.995, cocktail = isValid(b.id);
    const auto ice = [this](int i) { return std::string(layerInfo(progress.biome, i).name); };
    TankNote note;
    note.blend = b.id;
    if (isValid(pinned) && b.id != pinned) {
        const MixAdvice advice = mixAdvice(mix, pinned, size);
        const std::string recipe = info(pinned).name;
        const int next = advice.add >= 0 ? advice.add : info(pinned).top;
        note.blend = pinned;
        if (sum < 0.5) {
            note.text = recipe + ": start with " + ice(next);
        } else if (advice.over) {
            note.text = "Too much " + ice(advice.worst) + " for " + withArticle(recipe);
            note.mood = TankNote::Mood::Bad;
        } else {
            note.text = recipe + ": add " + fmt(std::max(1.0, advice.need)) + " L of " + ice(next);
        }
    } else if (cocktail) {
        const std::string recipe = info(b.id).name;
        note.text = b.perfect ? "Perfect " + recipe + "!" : recipe + ", " + js::toText(js::round(60 + b.q * 40)) + "% right";
        note.mood = b.perfect ? TankNote::Mood::Perfect : TankNote::Mood::Good;
    } else if (sum > size * 0.12 && std::count_if(mix.begin(), mix.end(), [sum](double l) { return l > sum * 0.06; }) > 1) {
        double closest = 0.3;
        for (const BlendId id : each<BlendId>()) {
            if (info(id).top > topSeen) continue;
            const MixAdvice advice = mixAdvice(mix, id, size);
            if (!(advice.off < closest) || advice.over || advice.add < 0) continue;
            closest = advice.off;
            note.blend = id;
            note.text = "Almost " + withArticle(info(id).name) + ": more " + ice(advice.add);
        }
    }
    if (pouring) {
        note.text = cocktail ? std::string("Pouring ") + info(b.id).name + "..." : "Selling...";
        note.mood = TankNote::Mood::Good;
    } else if (full && !isValid(pinned) && !cocktail) {
        note.text = "Slide back to the ship!";
    } else if (note.text.empty() && team.hose > 0 && sum > 1) {
        note.text = "The hose is pumping";
    }
    return note;
}

std::vector<Buff> Mirror::buffs() const {
    std::vector<Buff> out;
    const auto add = [&](const char* id, const char* icon, std::string text, std::uint32_t color, double until) {
        if (until > clock) out.push_back({id, icon, std::move(text), color, until - clock});
    };
    const auto more = [](double factor) { return js::toText(js::round(factor * 100 - 100)) + "%"; };
    add("cruise", "price", "Cruise ship: price x2", 0xFFC62E, cruise.until);
    add("happy", "bell", "Happy hour: price x2", 0xFFD84D, happy.until);
    if (isValid(sky.id)) {
        const WeatherInfo& now = info(sky.id);
        std::string text = now.name;
        if (now.price > 1) text += ": price +" + more(now.price);
        else if (now.heat > 1) text += ": heat +" + more(now.heat);
        add("sky", weatherIcon(sky.id), std::move(text), now.color, sky.until);
    }
    add("ember", "ember", "Ember heart: heat +50%", 0xFF9A5C, emberUntil);
    add("star", "meteor", "Stardust: heat x2", 0xFFB35C, starUntil);
    add("hype", "slap", "Motivated: heat +80%", 0xFF8FB4, hypeUntil);
    if (team.special && isValid(special.id)) add("special", "special", std::string("Special: ") + info(special.id).name + " x2", 0xC4ECFF, special.until);
    return out;
}

double Mirror::riseShare() const {
    if (rise + 1 >= RISE_COUNT) return 1;
    const Rise &from = RISES[nth(rise)], &to = RISES[nth(rise + 1)];
    return limited((melted - from.need) / (to.need - from.need), 0, 1);
}
double Mirror::riseToGo() const { return rise + 1 < RISE_COUNT ? std::max(0.0, RISES[nth(rise + 1)].need - melted) : 0; }

bool Mirror::canAfford(UpgradeId id) const { return isValid(id) && money >= upgradeCost(id, progress.levels[id]); }
bool Mirror::canLearn(ResearchId id) const { return canResearch(id, progress.research) && flakes >= info(id).cost; }

std::vector<std::pair<std::string, std::string>> Mirror::figures() const {
    const std::string cubic = " m\xC2\xB3";
    const Stats& t = totals;
    return {
        {"Water sold", tip::money(t.earned)},
        {"Ice melted", fmt(t.litres / 10) + cubic},
        {"Biggest chunk", fmt(t.biggest) + cubic},
        {"Chunks dropped", fmt(t.calved)},
        {"Burritos thrown", fmt(t.burritos)},
        {"Slaps landed", fmt(t.slaps)},
        {"Recipes poured", std::to_string(blends.known.size()) + " / " + std::to_string(countOf<BlendId>())},
        {"Perfect pours", fmt(t.perfect)},
        {"Orders delivered", fmt(t.orders)},
        {"Snowflakes found", fmt(t.flakes)},
        {"Steam pockets popped", fmt(t.vents)},
        {"Bell chords rung", fmt(t.chords)},
        {"Meteorites caught", fmt(t.stars)},
        {"Time played", duration(t.played)},
        {"Voyage", std::to_string(progress.voyage + 1)},
    };
}

} // namespace tip

#include "FpStrictEnd.h"
