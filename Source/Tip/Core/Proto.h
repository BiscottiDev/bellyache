// Everything the host and the players' machines tell each other, and how it becomes bytes. Used by World and Mirror only.
//
// Every message is a plain struct. Its fields are listed once, in Proto.cpp, and that list both writes and reads them, so
// the two can never disagree. Reading checks everything: lengths, numbers that are not finite, ids that do not exist. A
// message that is broken anywhere, or has bytes left over at the end, is dropped as a whole.
//
// Host to player        reliable, in order: Hello (with the ice), News (once a tick), Chunk, Bye. Unreliable: Snapshot
// Player to host        reliable, in order: every Ask but State. Unreliable: State
#pragma once

#include "Config.h"
#include "Content.h"
#include "Event.h"
#include "Field.h"
#include "Items.h"
#include "Mirror.h"
#include "State.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tip {

// ------------------------------------------------------------ host to player ----

enum class HostMessage : std::uint8_t { None, Hello, News, Snapshot, Chunk, Bye };

// Everything a machine has to know about the game besides the voxels
struct Hello {
    int era = 0;                                    // counts the icebergs since the host started; answers and snapshots carry
                                                    // it, so nothing that belongs to the old iceberg is used for the new one
    bool refresh = false;                           // the same iceberg, only everything about it again (after a cheat)
    int you = 0;
    bool host = false;
    double awaySeconds = 0, awayAmount = 0;         // what the crew earned while nobody played
    int seed = 1;
    Progress progress;
    std::vector<Item> items;
    std::vector<PlayerInfo> players;                // tankSize is left out, the Mirror works it out
    Stats stats;
    Whale whale;
    Cruise cruise;
    Sky sky;
    Special special;
    Happy happy;
    double emberUntil = 0, starUntil = 0, hypeUntil = 0, sonarNext = 0, moleNext = 0;
    std::vector<Order> orders;
    Offer offer;
    BlendBook blends;
    std::vector<LogEntry> log;
    std::vector<ChartEntry> chart;
    std::vector<Gadget> gadgets;
    std::vector<OpenVent> vents;
    std::vector<FallenStar> stars;
    std::vector<FallingStar> fallingStars;
    Snapshot now;
};

// What happened in one tick, in the order in which a Mirror has to use it
struct News {
    struct Hash { int chunk = 0; std::uint32_t sum = 0; };
    struct TankMix { int player = 0; Mix mix{}; };
    struct Moved { int order = 0; double have = 0; };
    struct Poured { BlendId id = BlendId::Invalid; double litres = 0; };
    std::vector<IceOp> ops;
    std::vector<Hash> hashes;                       // a few chunks each second, as they are after `ops`
    bool hasStats = false;
    Stats stats;
    std::vector<ChartEntry> chart;                  // when the whale wakes up
    std::vector<TankMix> mixes;                     // tanks that changed
    std::vector<Moved> orders;                      // how far they are
    std::vector<Poured> blends;
    std::vector<Event> events;
    bool empty() const { return ops.empty() && hashes.empty() && !hasStats && chart.empty() && mixes.empty() && orders.empty() && blends.empty() && events.empty(); }
};

Bytes pack(const Hello& m);
Bytes pack(const News& m);
Bytes pack(const Snapshot& m, int era);
Bytes packChunk(int chunk, const Bytes& voxels);
Bytes packBye(const std::string& why);

HostMessage hostMessageOf(const std::uint8_t* data, std::size_t size);
bool isOtherVersion(const std::uint8_t* data, std::size_t size);   // a Hello from a host with another PROTOCOL
bool unpack(const std::uint8_t* data, std::size_t size, Hello& out);
bool unpack(const std::uint8_t* data, std::size_t size, News& out);
bool unpack(const std::uint8_t* data, std::size_t size, Snapshot& out, int& era);
bool unpackChunk(const std::uint8_t* data, std::size_t size, int& chunk, Bytes& voxels);
bool unpackBye(const std::uint8_t* data, std::size_t size, std::string& why);

// ------------------------------------------------------------ player to host ----

enum class AskType : std::uint8_t {
    None,
    Ready,                                          // a = era: I have everything
    State,                                          // state, a = era, b = number of the message (0..65535, goes round)
    Buy, Learn, Perk, Swap, Job, DropOrder, Voyage, // a, for Job also b
    Look,                                           // a colour, b HatId
    Burrito, Surge, Flop,                           // x y z, k
    Sonar, HappyHour,
    Hook, Cannon, Slap, Squawk, Ping, Emote,        // x y z; Slap: a player, x z; Emote: a
    Chat,                                           // text
    Place,                                          // gadget
    Take, Kick,                                     // a
    Cheat,                                          // text
    Chunk,                                          // a: this chunk is wrong here, please send it
    Count
};
struct Ask {
    AskType type = AskType::None;
    int a = 0, b = 0;
    double x = 0, y = 0, z = 0, k = 0;
    std::string text;
    Gadget gadget;
    MyState state;
};
Bytes pack(const Ask& m);
bool unpack(const std::uint8_t* data, std::size_t size, Ask& out);

constexpr std::size_t MAX_ASK_BYTES = 4096;         // the host does not even look at longer ones
constexpr int MAX_NAME = 16, MAX_CHAT = 140;        // letters, as JavaScript counts them

// Text from other people: proper UTF-8, no control characters, no invisible or direction-changing ones, single spaces, at
// most so many letters.
std::string cleanText(std::string_view raw, int most);

} // namespace tip
