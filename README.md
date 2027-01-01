# Bellyache

*A racing game about penguins that never stand up.*

Eight penguins, fifteen circuits of ice, 300 km/h, no legs and a lot of beans. Unreal Engine 5.9, Windows.

It grew out of the belly slide of [Tip of the Iceberg](https://github.com/lithekevin/tip-of-the-iceberg) by lithekevin and
uses that game's penguins, sea, sky, sounds and interface painter. See "Whose is it" below before you reuse anything.

## Play

**[Download the game for Windows](https://github.com/BiscottiDev/bellyache/releases/latest)**, unpack it and start `Bellyache.exe`. Or build it yourself: see "Build it".

| | Keyboard and mouse | PlayStation | Xbox |
|---|---|---|---|
| Steer | A D or left, right | left stick or d-pad | left stick or d-pad |
| Paddle | W or up | R2 | RT |
| Brake; **with steering: go round far tighter** | S or down | L2 | LT |
| **Hop, and again on landing** | Space | Cross | A |
| **Beans** | Shift or left mouse button | Square or R1 | X or RB |
| Who is behind you | C or middle mouse button | L1 or R3 | LB or press the right stick |
| Look around | mouse | right stick | right stick |
| Last checkpoint (counts as a death) | R | Triangle | Y |
| The whole race again | Backspace | Create | View |
| Complain | Q or right mouse button | Circle | B |
| Pause | Esc | Options | Menu |

**Gamepads** from Sony (DualSense, DualSense Edge, DualShock 4) and everything that speaks like an Xbox pad work as they are, with a
cable or without, and may be plugged in while you play. No other program is needed. A DualSense also rumbles, shines in your colour
and pushes back at its triggers; on an Edge the paddles at the back are *hop* and *beans*. Should nothing happen: the
first page says at the bottom right which pad the game has found, or that another program keeps it for itself. So far only a
DualSense Edge on a cable has been seen by the game for real. The other pads, Bluetooth, rumble and triggers are tested with
imitated signals. Xbox pads are read at their driver if Steam keeps them silent (it gives Bellyache the controller layout of Valve's
*Spacewar*, whose number the game borrows); that is tested with an imitated Xbox 360 pad while Steam runs.

### The hop

Paddling gets you going. What makes you *fast* is this: **hop, and press Space again the moment you land.** That is a push. The
next one in a row is stronger, and the one after that stronger still, up to the tenth. Dead on time gives a fifth more on top.
Press once per landing: a little too early or too late shrinks the row, and hammering the key breaks it.

The rings on the ice close where and when you will land. The bar at the bottom of the picture tells you how far off you were.

### The rest

- **Corners:** steer, and the belly follows, on the ice and nearly as well in the air. Most of them go flat out if you turn in early.
- **For the tight ones hold the brake while you steer.** Now you lie on the edge of your belly and go round far tighter. Sparks fly:
  blue, then gold, then pink. Let go when you see the way out, and you *swish* out of the corner. The longer, the stronger.
- **A sign** above the speedometer announces the corners that need something: which way, how tight, how fast at most.
- **Hills count.** Down is free speed, up takes it back.
- **Beans** are for when it matters. A full tank burns for three seconds and takes more than a minute to come back. Tins on the ice
  and landings in time help.
- **Barriers** cost you some speed and a part of your row. Nobody dies of one.
- **Short cuts** have orange signs. They need speed, nerves, and a landing. Below most of them there is only air.
- **Loops, corkscrews and roads on a wall** hold whoever is fast. Whoever is slow comes off the ceiling. Stay near the middle; the
  arrows on the ice show the way.
- Close behind somebody there is less wind.

## The circuits

| | | | |
|---|---|---|---|
| 1 | **Daytuna** | 4 laps of 2.0 km | Turn left. Congratulations, you know the whole track. |
| 2 | **Brrrands Hatch** | 3 laps of 2.2 km | Up, down, and Paddle Hill |
| 3 | **Slipperstone** | 3 laps of 2.9 km | Fast sweepers and Maggots and Buckets |
| 4 | **Laguna Freezeca** | 3 laps of 2.2 km | The Corkscrewed |
| 5 | **Flockenheim** | 3 laps of 2.7 km | Through the woods, and over them |
| 6 | **Le Manchot** | 2 laps of 6.3 km | From the afternoon through the night into the next morning, mostly flat out |
| 7 | **Monacold** | 3 laps of 2.5 km | Narrow, with orcas in the harbour |
| 8 | **Suzukold** | 2 laps of 3.5 km | It crosses itself |
| 9 | **Spa-Frozenchamps** | 2 laps of 4.1 km | Eau Froide, downhill, then very suddenly up |
| 10 | **The Nürbergring** | one lap of 10.3 km | The Green Hell, but white. A whole day and a whole night in one lap |

On circuits 6 and 10 the sun goes down while you race. Then the floodlights come on, and above them there is an aurora.

Their shapes and hills are those of real circuits, made smaller. The first three are open. Each of the others opens when you
finish the one before it, or when you have died in that one 25 times.

### Five bad ideas

For those who have finished the Nürbergring, or died there 25 times. All five open at once, and in all of them it gets dark.

| | | | |
|---|---|---|---|
| 11 | **Interglacios** | 2 laps of 3.3 km | Inside an iceberg, between mammoths. A loop, a wall, a corkscrew, and no barriers where the budget melted |
| 12 | **Mount Panoramagma** | 2 laps of 3.9 km | Ice on a volcano. Up to the crater, down through the Deep Fryer, and a jump of 110 metres over lava |
| 13 | **Road Atlantis** | 2 laps of 3.8 km | The bottom of the sea. A squid, two loops in a row, and a short cut through a whale |
| 14 | **Moonza** | 2 laps of 4.5 km | The Moon. Less than half the gravity, a loop more than sixty metres high, and a helmet for everybody |
| 15 | **The Auroradrome** | 2 laps of 4.6 km | The sky, in the middle of the aurora. Three loops, two corkscrews, no walls, no floor |

The first four have the shapes of real circuits once more, but not their hills. The last one is invented, and so is the idea that
anybody gets round it.

## Beat somebody

- **Seven rivals** on the ice with you: Sir Slidealot, Brenda, Beans McGraw, Captain Flops, Tina Tuna, Uncle Flo and Sleepy Gary.
  They obey the same physics as you and press the same keys. Take them on a *Sunday trip*, on *race day* or in a *blood feud*.
- **The clock**: medals from bronze to platinum, your best lap, and your own ghost.
- **The Grand Slide**: the first ten circuits in a row, points for every place, one cup. It opens together with circuit 10.
- **The Bad Idea Tour**: the other five in a row, with a cup of its own. It opens together with them.
- **Three fish** on every circuit. Medals, fish and wins are points, points are hats.
- **Races for up to 8** in real time, with Steam friends or by address. Points add up from race to race. Everybody needs the
  same version.

## Race a friend over Steam

No address, no router settings. You have to be friends on Steam, and both of you need the same version of the game.

1. **Both:** start Steam and log in, then start Bellyache.
2. **One of you:** *Race against friends* > *Open a race for Steam friends*.
3. **The other:** *Race against friends*. The race shows up in the list: *Join*.

The host can also press *Invite* next to a friend's name. Start Bellyache before you accept an invitation: Steam cannot start it for you.

Steam shows "Spacewar" while you play. That is the number Valve gives to everybody for trying things out; this game is not sold on
Steam and has none of its own. Do not appear as offline in Steam, or your friends will not see the race.

**Without Steam:** *Open a race by address*, and the others type the address on the host's screen. In the same house that is all.
Over the internet the host has to forward UDP port **24788**.

## From an older version

**From 2.1:** everything stays: times, medals, hats, settings. On Monacold and Suzukold some ramps of the short cuts have moved a
little. Both sides of a race need the same version.

**From 2.0:** penguins turn much better now, and there are more laps. So the old times are gone: there is nothing left to compare them
with. Medals, fish, wins, cups, hats and everything that was open stay. Both sides of a race need the same version.
Older versions forgot your name, your colour, the hat you wore and all settings as soon as you closed them. Choose them once more,
from now on they stay.

**From 1:** other physics and other levels. The hats you have earned and your deaths stay, and so does every level that was open.
The old times do not.

## Build it

Needs Unreal Engine 5.9 and Visual Studio 2022 (or its Build Tools) with the C++ tools. The scripts look for the engine in
`%USERPROFILE%\Epic Games\UE_5.9`; set `UE_ROOT` if yours is somewhere else.

| | |
|---|---|
| `Tools\build.ps1` | compiles the editor version (`-Target game -Config Shipping` for the game) |
| `Tools\package.ps1` | makes the finished game in `Packaged\Windows` |
| `Tools\bot.ps1` | drivers of every kind race on every circuit, take every short cut and look for every fish; a few seconds |
| `Tools\shots.ps1 play -Level 1,2,3` | a pilot plays the real game against the rivals and takes pictures (`Saved\Shots`) |
| `Tools\shots.ps1 tour -Level 10` | looks at a circuit from twelve places |
| `Tools\shots.ps1 mix -Level 4` | writes down what one hears, from the title to the finish (`Saved\Shots\mix_04.wav`) |
| `Tools\shots.ps1 steam` | opens a private race on Steam and leaves it again; Steam has to run |
| `Tools\shots.ps1 show -Level 14` | films the race behind the menus |
| `Tools\shots.ps1 net` | two copies of the game race against each other on this computer |
| `Art\rings\make.ps1` | makes the circuits (`Content\Data\rings`) from the shapes of the real ones; `sky.ps1` draws the last one |
| `Art\race\*.ps1` | make the signs, the sounds, the Earth, the trees and the crowd, and fetch the music |

What is on a circuit is written as text in `Source\Tip\Belly\BellyLevels.cpp`: hills, short cuts, pads, seals, fish, words. The laws
of nature are in `BellySim.cpp` and `BellySim.h`. After any change to either, run `Tools\bot.ps1`: it says whether everybody still
arrives, and how fast.

The physics run in fixed steps of 1/120 s and give the same result every time. That is why the bot can prove that a circuit can be
finished.

## Whose is it

- The penguins, models, sounds, sea, sky and much of the code under `Source\Tip` outside `Belly` come from
  [Tip of the Iceberg](https://github.com/lithekevin/tip-of-the-iceberg) by **lithekevin**. That repository has no licence, so all
  rights in that work stay with its author. This is an unofficial fan project and is not endorsed by them.
- For the same reason this repository has no licence either: nothing here gives you permission to reuse that work. Ask its author.
- The shapes of the circuits come from [OpenStreetMap](https://www.openstreetmap.org/copyright), © OpenStreetMap contributors. The
  files in `Art\rings\raw` and `Content\Data\rings` are available under the
  [Open Database License](https://opendatacommons.org/licenses/odbl/1-0/). The heights of the first ten come from NASA's SRTM,
  those of the others are made up, and so is the whole shape of number 15.
- The circuits are parodies. This game has nothing to do with the real ones, or with anybody who races there.
- **Music** by [MintoDog](https://opengameart.org/users/mintodog) from OpenGameArt, in the public domain (CC0). Every piece and
  its page: `Docs\licenses\music.txt`.
- **The Earth** above circuit 14: land by NASA Goddard Space Flight Center (Reto Stöckli), city lights by NASA, both in the public
  domain; clouds by [Solar System Scope](https://www.solarsystemscope.com/textures/),
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), made smaller, only their brightness is used. Details:
  `Docs\licenses\pictures.txt`.
- Fonts: SIL Open Font License. Icons: Tabler, MIT. The texts are in `Docs\licenses`.
