// Everything that happens and deserves a sound, sparks or a line of text.
//
// The host announces events, every machine gets them through Mirror::takeEvents(), in order. By then the Mirror has
// already updated its state (money, levels, orders ...), so an event only has to be shown. One flat struct for all of
// them; the table below says which fields a type uses. Fields that are not listed are 0.
//
// WHO     who > 0 is a player, 0 nobody (gravity, the clock), -1-i crew member i, -40-g the gadget with id g.
//         Mirror::nameOf(who) turns it into "Gerald", "The Mole" ...
// PLACE   x, y, z in world space at this moment. If `onIce`, the place is stuck to the berg: lx, ly, lz are the same
//         point in berg-local metres, and layer (0..5) is the ice there.
//
// type          fields
// ------------- -----------------------------------------------------------------------------------------------------
// Welcome       n voyage, flag = first time (false: a new iceberg after a voyage, or a reconnect), amount and size =
//               what the crew earned while nobody played and for how many seconds (host only, once). Mirror::spawn is
//               where your penguin stands. Everything you drew before is void.
// Voyage        who, n number of the new voyage. The team sets sail: the next ice is on its way. Good moment to fade out.
// Bye           text = why the host ended it. The connection closes.
// Join          id player, text name, flag = it is you
// Leave         id player, text name
// Look          id player, kind colour, n HatId: somebody changed clothes
// Buy           who, kind UpgradeId, n new level, amount cost. n == 1: new gear, worth a card
// Learn         who, kind ResearchId (ResearchInfo::how says which key to press)
// Offer         kind = 1 if cards were already on the table (swapped). Cards in Mirror::offer. Only sent to you
// Perk          who, kind PerkId, n how many of it now
// Job           who, id crew member, kind JobId, flag = it is what this one always wanted
// Free          who, id item, kind ItemKind, n its type (see Item), amount money if it is worth some, until (Ember: the whole
//               team melts faster until then), PLACE. Relic, Crew, Note, Hat: found for good, worth a card
// Vent          who, id item, size radius, amount, until = it blows until then, PLACE. Throws penguins, see Aids::onEvent
// Bell          who, id item, n how many of the three ring at the moment, kind pitch 0..2, PLACE
// Chord         who, ids the three bells, amount, PLACE of the first
// Crack         who, size radius, litres, PLACE. Thermal shock: a big bite at once
// Surge         who, size radius, power charge 0..1, PLACE
// Flop          who, size radius, PLACE. Somebody landed on a hot belly
// Throw         who, x y z start, vx vy vz (world). A burrito: falls with 17 m/s2 until Boom or Fizz
// Boom          who, size radius, amount, PLACE. Knocks penguins about
// Fizz          x y z. A burrito fell into the sea or got lost
// Calve         size cubic metres, amount, id floe number or 0, n seed voxel (see Mirror::takePieces), PLACE. Only from 4 m3 up
// Rise          n number of the rise, power metres above the water before, size metres after, layer = finest ice above
//               the water now, flag = the first time this layer shows (worth a banner)
// Whale         t0. It wakes: 40 seconds of finale, then Mirror::chart is the way on
// Weather       kind WeatherId or -1 when it is over, t0, until
// Cruise        until, size seconds
// Meteor        id, PLACE where it will hit, vx vy vz direction it comes from, until = moment of impact
// Crash         id, size radius, PLACE. Knocks penguins about; the star lies there from now on, warm until `until`
// Star          id, who grabbed it (0: it cooled down), amount, PLACE. The one who got it melts double until `until`
// Pour          who, kind BlendId or -1, power how well mixed 0..1, flag perfect, tip = the customer pays triple,
//               special = today's special. At the bar
// Blend         who, kind BlendId: poured for the first time ever, worth a card
// Sold          who, amount, litres. A pour at the bar is finished
// CrewSold      id crew member, amount
// Paid          id gadget, amount, x y z where it stands
// Flake         who, n how many, kind FlakeWhy, id item or -1, PLACE if there is an item, otherwise x y z of whoever got it
// OrderNew      order
// OrderDone     order, who, amount, n snowflakes
// OrderGone     order, who skipped it, or flag = the customer got tired of waiting
// Special       kind BlendId, until
// Happy         who, until. All prices double for 40 seconds
// Hype          ids players that melt 80% faster until `until`, flag = you are one of them
// GadgetPut     who, gadget, x y z
// GadgetGone    id, kind GadgetId, n GadgetGoneWhy, x y z where it stood
// Sonar         who, PLACE of the ping, ids = items worth a marker, nearest and most interesting first
// Hook          who, x y z end of the rope
// Cannon        who. Fired from the bow
// Slap          who, id player that was hit or 0, vx vz direction. If it is you: see Aids::onEvent
// Squawk        who
// Ping          who, x y z: "look here"
// Emote         who, id
// Chat          who, text
#pragma once

#include "State.h"

#include <cstdint>
#include <string>
#include <vector>

namespace tip {

enum class EventType : std::uint8_t {
    None,
    Welcome, Voyage, Bye, Join, Leave, Look,
    Buy, Learn, Offer, Perk, Job,
    Free, Vent, Bell, Chord,
    Crack, Surge, Flop, Throw, Boom, Fizz, Calve, Rise, Whale,
    Weather, Cruise, Meteor, Crash, Star,
    Pour, Blend, Sold, CrewSold, Paid, Flake,
    OrderNew, OrderDone, OrderGone, Special, Happy, Hype,
    GadgetPut, GadgetGone, Sonar, Hook, Cannon, Slap, Squawk, Ping, Emote, Chat,
    // only between host and Mirror, never handed out:
    OrderMoved, GadgetMoved, StarMoved,
    Count
};
const char* key(EventType type);                    // "Buy" ... for logs and sound tables

enum class FlakeWhy : std::int8_t { Invalid = -1, Chord, Core, Rise, Star, Whale, Blend, Order, Count };
const char* flakeText(FlakeWhy why);                // "The bells rang out together", "" when another event says it already
enum class GadgetGoneWhy : std::int8_t { Invalid = -1, Moved, Taken, Sea, Done, Count };

struct Event {
    EventType type = EventType::None;
    int who = 0;
    int id = 0;
    int kind = 0;
    int n = 0;
    int layer = 0;
    bool flag = false, tip = false, special = false;
    bool onIce = false;
    double amount = 0;                              // dollars
    double size = 0;
    double power = 0;
    double litres = 0;
    double x = 0, y = 0, z = 0;                     // world
    double lx = 0, ly = 0, lz = 0;                  // berg-local, if onIce
    double vx = 0, vy = 0, vz = 0;
    double t0 = 0, until = 0;
    std::string text;
    std::vector<int> ids;
    Order order;
    Gadget gadget;
};

inline int whoIsCrew(int who) { return who < 0 && who > -40 ? -1 - who : -1; }     // crew number or -1
inline int whoIsGadget(int who) { return who <= -40 ? -40 - who : 0; }             // gadget id or 0

} // namespace tip
