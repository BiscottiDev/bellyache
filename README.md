# Bellyache

*A rage game about a penguin that never stands up.*

You are a penguin. You are on your belly. You stay there for ten levels. Unreal Engine 5.9, Windows.

It grew out of the belly slide of [Tip of the Iceberg](https://github.com/lithekevin/tip-of-the-iceberg) by lithekevin and
uses that game's penguins, sea, sky, sounds and interface painter. See "Whose is it" below before you reuse anything.

## Play

**[Download the game for Windows](https://github.com/BiscottiDev/bellyache/releases/latest)**, unpack it and start `Bellyache.exe`. Or build it yourself: see "Build it".

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Lean | W A S D or arrows | left stick |
| Hop (hold: higher) | Space | A |
| Kick on the ground, slam in the air | Shift, Ctrl or left mouse button | X, RB or RT |
| Look around | mouse | right stick |
| Last checkpoint (counts as a death) | R | Y |
| Whole level again | Backspace | View |
| Complain | Q or right mouse button | B |
| Let Gary carry you | T, when the game offers it | D-pad up |
| Pause | Esc | Menu |

The whole game is in one move: **hop, slam, and press Space just before the belly hits the ice.** That is a perfect bounce,
and it goes higher than all the others. The orange ring shows where you will land.

## The levels

1. **Baby's First Belly** - it is a slide
2. **Banana Bends** - banked corners and a spiral
3. **Seal of Disapproval** - seals as bumpers, the first loop
4. **The Belly Trampoline** - walls and jelly
5. **Household Appliances** - kitchen equipment in motion
6. **Toast of the Town** - toasters that launch you, ice that crumbles
7. **Orca Traffic Control** - orcas that jump through the road, ice that comes and goes
8. **Gone With the Wind** - gusts, a balance beam, an updraft
9. **Trust Issues** - it lies
10. **The Tip** - everything, without a checkpoint

The first three are open. Each of the others opens when you finish the one before it, or when you have died in that one 40 times.

## Beat somebody

- **Medals** for time: bronze, silver, gold, platinum.
- **Three rivals** race you as ghosts: Sleepy Gary, Brenda and Sir Slidealot. So does your own best run.
- **Three fish** in every level. Medals and fish are points, points are hats.
- **Marathon**: all ten in a row on one clock.
- **Races for up to 8** in real time, with Steam friends or by address. Points add up from race to race. Everybody needs the
  same version.

Ten deaths in one place and Gary offers to carry you to the next checkpoint: 30 seconds, and no medal.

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

## Build it

Needs Unreal Engine 5.9 and Visual Studio 2022 (or its Build Tools) with the C++ tools. The scripts look for the engine in
`%USERPROFILE%\Epic Games\UE_5.9`; set `UE_ROOT` if yours is somewhere else.

| | |
|---|---|
| `Tools\build.ps1` | compiles the editor version (`-Target game -Config Shipping` for the game) |
| `Tools\package.ps1` | makes the finished game in `Packaged\Windows` |
| `Tools\bot.ps1 -Level 4` | a bot looks for a way through a level, and for one with all three fish |
| `Tools\bot.ps1 -Width 800 -Write` | the same, and makes the rivals and the medal times anew |
| `Tools\clumsy.ps1` | a shaky driver with slow reactions tries every level: shows where people may get stuck |
| `Tools\shots.ps1 play -Level 1,2,3` | the bot plays the real game and takes pictures (`Saved\Shots`) |
| `Tools\shots.ps1 steam` | opens a private race on Steam and leaves it again; Steam has to run |

The levels are written as text in `Source\Tip\Belly\BellyLevels.cpp`: go so many metres, turn, hop, put a seal here. **After any change
to a level or to the physics (`BellySim.cpp`), run the bot with `-Write`**, or the rivals will slide through things that have moved.

The physics run in fixed steps of 1/120 s and give the same result every time. That is why ghosts are exact and why the bot can
prove that a level can be finished.

## Whose is it

- The penguins, models, sounds, sea, sky and much of the code under `Source\Tip` outside `Belly` come from
  [Tip of the Iceberg](https://github.com/lithekevin/tip-of-the-iceberg) by **lithekevin**. That repository has no licence, so all
  rights in that work stay with its author. This is an unofficial fan project and is not endorsed by them.
- For the same reason this repository has no licence either: nothing here gives you permission to reuse that work. Ask its author.
- Fonts: SIL Open Font License. Icons: Tabler, MIT. The texts are in `Docs\licenses`.
