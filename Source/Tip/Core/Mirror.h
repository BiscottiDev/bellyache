// What one player's machine knows about the game, the host's own machine included. From client/main.js, events.js, net.js.
//
// Feed it (setIce, receive, advance), read the public members, show the events, and send the Bytes that the ask...()
// functions return to the host. The members are for reading only; nothing in here changes the game.
#pragma once

#include "Config.h"
#include "Content.h"
#include "Event.h"
#include "Field.h"
#include "Items.h"
#include "State.h"
#include "Upgrades.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tip {

struct Hello;                                       // Proto.h
struct News;

// Everybody on board, you included
struct PlayerInfo {
    int id = 0;
    std::string name;
    int color = 0;                                  // COLORS
    HatId hat = HatId::NoHat;
    PerkCards perks;
    double tankSize = 0;                            // litres this one can carry
    Mix mix{};                                      // what is in the tank, for its colour
};

// Somebody else, where it is right now (smoothly moved between snapshots, about an eighth of a second late)
struct Penguin {
    int id = 0;
    double x = 0, y = 0, z = 0;                     // feet, world
    double vx = 0, vy = 0, vz = 0;                  // smoothed
    double yaw = 0, pitch = 0;
    int flags = 0;                                  // FLAG
    int look = 0;                                   // the view's own byte
    double tank = 0, fill = 0;                      // litres, 0..1
    int layer = 0;                                  // ice it melted last
    double heat = 1;                                // everything that makes its dryer hotter right now
    bool firing = false;
    Vec3 target;                                    // world: where the beam ends, if firing
    bool selling = false;                           // pouring water into the copper machine
    bool jumped = false;                            // it was somewhere else a moment ago: do not draw a line in between
    std::uint32_t tick = 0;                         // of the snapshot this comes from
};

struct CrewMate {
    int i = 0;                                      // CREW
    double x = 0, y = 0, z = 0;                     // the penguin hangs about a metre below, under its balloon
    double vx = 0, vy = 0, vz = 0;
    double yaw = 0;
    bool thawing = false;                           // just out of the ice, the balloon is filling
    bool firing = false;
    Vec3 target;                                    // world
};

struct Offer {                                      // perk cards on the table
    std::vector<PerkId> cards;                      // empty = nothing to choose
    int left = 0;                                   // picks you are owed, this one included
    bool swap = false;                              // you may swap them once
};

// A bit of ice was melted here: for steam, drips and chips. World space.
struct MeltMark {
    double x = 0, y = 0, z = 0, r = 0;
    int layer = 0;
    int who = 0;                                    // see Event.h
    IceOpKind kind = IceOpKind::Beam;
};

// Ice that broke off. Give it to Aids::addPiece (which makes it fall, float and carry penguins) and mesh it with meshPiece.
struct BrokenPiece {
    int seed = 0;                                   // names it: the Calve event has it in n, FloeBody in seed
    Piece piece;
};

struct VoxelBox { int x0 = 0, y0 = 0, z0 = 0, x1 = -1, y1 = -1, z1 = -1; };        // first and last voxel

struct Buff {                                       // something that helps you right now
    const char* id;                                 // "cruise", "happy", "sky", "ember", "star", "hype", "special"
    const char* icon;
    std::string text;
    std::uint32_t color;
    double left;                                    // seconds
};

struct TankNote {                                   // the line above the tank
    enum class Mood : std::uint8_t { Plain, Good, Perfect, Bad };
    std::string text;                               // "" = nothing to say
    BlendId blend = BlendId::Invalid;               // show a glass of this
    Mood mood = Mood::Plain;
};

struct MyState {                                    // what your own penguin does, see Motion and Hands
    double x = 0, y = 0, z = 0, yaw = 0, pitch = 0; // world
    int flags = 0;                                  // FLAG
    int look = 0;                                   // one byte for the view, passed on to everybody
    double aimX = 0, aimY = 0, aimZ = 0;            // berg-local end of the beam, used if FLAG::FIRE is set
    int target = 0;                                 // > 0 floe id, -1-item: a frost core or bell, 0 the ice
};

class Mirror {
public:
    Mirror();
    ~Mirror();
    Mirror(const Mirror&) = delete;
    Mirror& operator=(const Mirror&) = delete;

    // ------------------------------------------------------------ feeding it ----
    void setIce(Bytes raw);                         // the voxels that belong to the next packet
    void receive(const std::uint8_t* data, std::size_t size);                  // a Packet; any bytes are survived
    void advance(double dt);                        // once per frame, with the real time since the last one

    // ------------------------------------------------------- what is new to show ----
    std::vector<Event> takeEvents();
    std::vector<MeltMark> takeMelts();
    std::vector<BrokenPiece> takePieces();
    std::vector<int> takeDirtyChunks();             // mesh these again (all of them after Welcome)
    std::vector<VoxelBox> takeTouched();            // voxels changed in here, for volume textures
    std::vector<Bytes> takeOutgoing();              // the mirror's own messages to the host (repairs); send them reliably

    // -------------------------------------------------------------- messages ----
    // Send them to the host reliably and in order, except askState: unreliably, up to 20 times a second, at least every
    // half second. The host checks everything again; asking for something impossible does nothing.
    Bytes askState(const MyState& state);           // empty as long as there is no world: nothing to send then
    static Bytes askBuy(UpgradeId id);
    static Bytes askLearn(ResearchId id);
    static Bytes askPerk(int card);                 // index into offer.cards
    static Bytes askSwap();                         // other cards, please
    static Bytes askJob(int crew, JobId job);
    static Bytes askDropOrder(int orderId);
    static Bytes askVoyage(int chartIndex);         // 20 seconds after the whale has left, or later
    static Bytes askLook(int color, HatId hat);
    static Bytes askBurrito(double dx, double dy, double dz);                  // direction
    static Bytes askSurge(double lx, double ly, double lz, double charge);     // berg-local; charge 0..1
    static Bytes askFlop(double speed);             // landed hard with the Belly Flop perk
    static Bytes askSonar();
    static Bytes askHappyHour();                    // ring the bell at the bar
    static Bytes askHook(double x, double y, double z);                        // world
    static Bytes askCannon();                       // you just fired yourself
    static Bytes askSlap(int player, double dx, double dz);                    // player 0 = into the air
    static Bytes askSquawk();
    static Bytes askPing(double x, double y, double z);                        // world
    static Bytes askEmote(int id);                  // 0..255, at most 3 a second
    static Bytes askChat(std::string_view text);    // up to 140 characters
    static Bytes askPlace(const Gadget& where);     // type, onShip, x, y, z, yaw
    static Bytes askTake(int gadgetId);
    static Bytes askKick(int player);               // host only
    static Bytes askCheat(std::string_view command);                           // see World::Options::cheat and CORE-API.md

    // --------------------------------------------------------------- state ----
    bool ready() const { return ready_; }           // the ice and everything else has arrived
    int you = 0;                                    // your player id
    bool host = false;                              // you are the host
    int seed = 0;                                   // of this iceberg: SkinVolume needs it
    Progress progress;                              // voyage, biome, levels, relics, crew, research ...
    TeamStats team;
    PlayerStats me;                                 // team + your perk cards: what your own penguin can do
    std::vector<PlayerInfo> players;                // in order of arrival
    Vec3 spawn;                                     // where your penguin starts, world; facing the ice (yaw spawnYaw)
    double spawnYaw = -1.5707963267948966;

    Field field;                                    // the ice
    std::vector<Item> items;                        // items[id]; free ones are gone
    int topSeen = 0;                                // finest layer that has been above the water: what recipes to show

    double money = 0;
    double income = 0;                              // dollars a second, smoothed
    int flakes = 0;                                 // snowflakes in the purse
    double melted = 0;                              // cubic metres, for the way to the next rise (RISES)
    double meltRate = 0;                            // cubic metres a second
    int rise = 0;
    Stats totals;                                   // updated every five seconds
    Stats endStats;                                 // as they were when the whale left
    Whale whale;
    Cruise cruise;
    Sky sky;
    Special special;
    Happy happy;
    double emberUntil = 0;                          // Ember Heart: everybody +50% heat
    double starUntil = 0;                           // meteorite: you x2
    double hypeUntil = 0;                           // motivational slap: you +80%
    double sonarNext = 0, moleNext = 0;             // when they work again
    double burritoAt = -99;                         // when your last burrito took off
    std::vector<Order> orders;
    Offer offer;
    BlendBook blends;
    std::vector<LogEntry> log;
    std::vector<ChartEntry> chart;                  // where you can sail to, once the whale is free

    std::vector<Gadget> gadgets;                    // heights follow the melting ice; the mole is in `mole`
    std::vector<OpenVent> vents;
    std::vector<FallenStar> stars;
    std::vector<FallingStar> fallingStars;

    // ---- moving, valid after advance() ----
    double clock = 0;                               // shared by everybody: sun, waves, weather, animals, every "until"
    double w = START_W;                             // metres of berg above the water
    double rising = 0;                              // metres a second right now
    double shipX = 12;                              // the ship backs off as the berg comes up
    std::vector<Penguin> others;
    std::vector<CrewMate> crew;

    // ---- as of the latest snapshot ----
    double tank = 0;                                // your litres
    Mix mix{};                                      // ... by layer, adding up to `tank`
    int layer = 0;                                  // ice you melted last
    double heat = 1;                                // your current heat factor, for the "x1.5" next to the tool
    bool selling = false;                           // you are pouring water into the copper machine
    std::vector<FloeInfo> floes;
    std::vector<CoreHeat> cores;
    std::vector<LampAim> lamps;                     // updated ten times a second
    MoleSpot mole;
    double silence = 0;                             // seconds since the host said anything: the connection is gone if this grows
    int repairs = 0;                                // chunks that differed from the host's (should stay 0)

    // -------------------------------------------------------------- helpers ----
    double seaY() const;                            // sea level in berg-local metres
    Vec3 toWorld(double lx, double ly, double lz) const;            // from the berg
    Vec3 toLocal(double x, double y, double z) const;               // to the berg
    const PlayerInfo* player(int id) const;         // null if not on board
    const Penguin* penguin(int id) const;           // null for yourself and for people who are not there
    const Gadget* gadget(int id) const;
    Vec3 gadgetPlace(const Gadget& g, double bob) const;           // world; bob = shipBob()
    std::string nameOf(int who) const;              // "Gerald", "The Mole", "A heat lamp", "Gravity", a player's name
    double priceFactor() const;                     // cruise ship, happy hour, weather: 1, 2, 3.4 ...
    double tankWorth() const;                       // what the bar would pay for your tank right now
    TankNote tankNote(BlendId pinned, bool selling) const;
    std::vector<Buff> buffs() const;
    double riseShare() const;                       // 0..1 of the way to the next rise
    double riseToGo() const;                        // cubic metres, 0 if it is about to rise or fully surfaced
    bool canAfford(UpgradeId id) const;
    bool canLearn(ResearchId id) const;             // unlocked by its neighbour and enough snowflakes
    std::vector<std::pair<std::string, std::string>> figures() const;          // the numbers page: label, value

private:
    void welcome(const Hello& h);
    void news(const News& n);
    void snapshot(const Snapshot& s);
    void repaired(int chunk, const Bytes& voxels);
    void applyOps(const std::vector<IceOp>& ops);
    bool applyEvent(Event& e);                      // brings the state up to date; false: nothing to show
    bool applyBerg(Event& e);                       // ... for everything that happens in the ice
    bool applyBar(Event& e);
    bool applyGadget(Event& e);
    void place(Event& e) const;                     // fills x, y, z and layer from lx, ly, lz
    bool placeAtItem(Event& e);                     // the same from the item e.id; false if there is no such item
    void listenFor(Event& e) const;                 // what a sonar ping finds
    void restat();
    void shareMix();                                // makes `mix` add up to `tank`
    void movePenguins(const Snapshot& from, const Snapshot& to, double share, double dt);
    void moveCrew(const Snapshot& from, const Snapshot& to, double share, double dt);
    PlayerInfo* findPlayer(int id);
    void show(Event e);

    bool ready_ = false;
    bool everReady_ = false;
    int era_ = 0;                                   // see Hello
    Bytes nextIce_;
    double now_ = 0;                                // local time
    double offset_ = 0;                             // shared clock minus local time
    bool synced_ = false;
    std::uint32_t lastTick_ = 0;
    int stateNo_ = 0;
    std::vector<Snapshot> buffer_;                  // the last ones, oldest first
    std::vector<Event> events_;
    std::vector<MeltMark> melts_;
    std::vector<BrokenPiece> pieces_;
    std::vector<VoxelBox> touched_;
    std::vector<Bytes> outgoing_;
    ChunkSet dirty_;
};

} // namespace tip
