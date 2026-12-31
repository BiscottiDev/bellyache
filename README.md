# Bellyache

*A racing game about penguins that never stand up.*

Eight penguins, ten circuits of ice, 300 km/h, no legs and a lot of beans. Unreal Engine 5.9, Windows.

It grew out of the belly slide of [Tip of the Iceberg](https://github.com/lithekevin/tip-of-the-iceberg) by lithekevin and
uses that game's penguins, sea, sky, sounds and interface painter. See "Whose is it" below before you reuse anything.

## Play

**[Download the game for Windows](https://github.com/BiscottiDev/bellyache/releases/latest)**, unpack it and start `Bellyache.exe`. Or build it yourself: see "Build it".

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Steer | A D or left, right | left stick |
| Paddle | W or up | right trigger |
| Brake (in a corner: bring the tail round) | S or down | left trigger |
| **Hop, and again on landing** | Space | A |
| **Beans** | Shift or left mouse button | X or RB |
| Who is behind you | C or middle mouse button | press the right stick |
| Look around | mouse | right stick |
| Last checkpoint (counts as a death) | R | Y |
| The whole race again | Backspace | View |
| Complain | Q or right mouse button | B |
| Pause | Esc | Menu |

### The hop

Paddling gets you going. What makes you *fast* is this: **hop, and press Space again the moment you land.** That is a push. The
next one in a row is stronger, and the one after that stronger still, up to the tenth. Dead on time gives a fifth more on top.
Press once per landing: a little too early or too late shrinks the row, and hammering the key breaks it.

The rings on the ice close where and when you will land. The bar at the bottom of the picture tells you how far off you were.

### The rest

- **Corners are earned.** A belly on ice holds on to a corner up to a certain speed and not beyond. Brake before it, not in it.
  In the air you hardly turn at all, so a row of hops ends where a corner begins, unless you are brave.
- **Hills count.** Down is free speed, up takes it back.
- **Beans** are for when it matters. A full tank burns for three seconds and takes more than a minute to come back. Tins on the ice
  and landings in time help.
- **Barriers** cost you some speed and a part of your row. Nobody dies of one.
- **Short cuts** have orange signs. They need speed, nerves, and a landing. Below most of them there is only air.
- Close behind somebody there is less wind.

## The circuits

| | | | |
|---|---|---|---|
| 1 | **Daytuna** | 3 laps of 2.0 km | Turn left. Congratulations, you know the whole track. |
| 2 | **Brrrands Hatch** | 2 laps of 2.2 km | Up, down, and Paddle Hill |
| 3 | **Slipperstone** | 2 laps of 2.9 km | Fast sweepers and Maggots and Buckets |
| 4 | **Laguna Freezeca** | 2 laps of 2.2 km | The Corkscrewed |
| 5 | **Flockenheim** | 2 laps of 2.7 km | Through the woods, and over them |
| 6 | **Le Manchot** | one lap of 6.3 km | At dusk, mostly flat out |
| 7 | **Monacold** | 2 laps of 2.5 km | Narrow, with orcas in the harbour |
| 8 | **Suzukold** | 2 laps of 3.5 km | It crosses itself |
| 9 | **Spa-Frozenchamps** | 2 laps of 4.1 km | Eau Froide, downhill, then very suddenly up |
| 10 | **The Nürbergring** | one lap of 10.3 km | The Green Hell, but white |

Their shapes and hills are those of real circuits, made smaller. The first three are open. Each of the others opens when you
finish the one before it, or when you have died in that one 25 times.

## Beat somebody

- **Seven rivals** on the ice with you: Sir Slidealot, Brenda, Beans McGraw, Captain Flops, Tina Tuna, Uncle Flo and Sleepy Gary.
  They obey the same physics as you and press the same keys. Take them on a *Sunday trip*, on *race day* or in a *blood feud*.
- **The clock**: medals from bronze to platinum, your best lap, and your own ghost.
- **The Grand Slide**: all ten circuits in a row, points for every place, one cup. It opens together with circuit 10.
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

## From version 1

Version 2 has other physics and other levels. Your name, your colour, your hats and your deaths stay, and so does every level that was
open. The old times do not: there is nothing left to compare them with.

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
| `Tools\shots.ps1 steam` | opens a private race on Steam and leaves it again; Steam has to run |
| `Art\rings\make.ps1` | makes the circuits (`Content\Data\rings`) from the shapes of the real ones |
| `Art\race\*.ps1` | make the signs, the sounds, the trees and the crowd |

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
  [Open Database License](https://opendatacommons.org/licenses/odbl/1-0/). The heights come from NASA's SRTM.
- The circuits are parodies. This game has nothing to do with the real ones, or with anybody who races there.
- Fonts: SIL Open Font License. Icons: Tabler, MIT. The texts are in `Docs\licenses`.
