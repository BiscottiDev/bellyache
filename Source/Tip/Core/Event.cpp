#include "Event.h"

#include <iterator>

#include "FpStrictBegin.h"

namespace tip {

bool isSane(const Gadget& gadget) {
    for (const double v : {gadget.x, gadget.y, gadget.z, gadget.yaw, gadget.pitch}) if (!(v > -1000 && v < 1000)) return false;
    return isValid(gadget.type) && gadget.id > 0 && gadget.id < MOST_THINGS;
}

const char* key(EventType type) {
    static constexpr const char* NAMES[] = {
        "None", "Welcome", "Voyage", "Bye", "Join", "Leave", "Look", "Buy", "Learn", "Offer", "Perk", "Job", "Free",
        "Vent", "Bell", "Chord", "Crack", "Surge", "Flop", "Throw", "Boom", "Fizz", "Calve", "Rise", "Whale", "Weather",
        "Cruise", "Meteor", "Crash", "Star", "Pour", "Blend", "Sold", "CrewSold", "Paid", "Flake", "OrderNew",
        "OrderDone", "OrderGone", "Special", "Happy", "Hype", "GadgetPut", "GadgetGone", "Sonar", "Hook", "Cannon",
        "Slap", "Squawk", "Ping", "Emote", "Chat", "OrderMoved", "GadgetMoved", "StarMoved"
    };
    static_assert(std::size(NAMES) == static_cast<std::size_t>(EventType::Count));
    return type < EventType::Count ? NAMES[static_cast<std::size_t>(type)] : "";
}

const char* flakeText(FlakeWhy why) {
    switch (why) {
        case FlakeWhy::Chord: return "The bells rang out together";
        case FlakeWhy::Core: return "A frost core gave in";
        case FlakeWhy::Rise: return "The iceberg liked that";
        case FlakeWhy::Star: return "Something was hiding in the meteorite";
        case FlakeWhy::Whale: return "The star whale says thank you";
        default: return "";
    }
}

} // namespace tip

#include "FpStrictEnd.h"
