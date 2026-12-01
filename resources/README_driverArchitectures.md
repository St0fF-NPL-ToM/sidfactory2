
# SID driver architectures on the C64

... *By: Stefan < St0fF / NPL ^ ToM > Kaps* ...

Over the decades, there have been a lot of different "drivers" for the SID chip on the C64.

In this document, I want to summarize a few commons I found in demo and game drivers over the years and maybe derive some "unwritten rules" from it.
*Why?* Because that was kind of what I did as a Teenager when actually starting the project of my own "demo music driver", which later became the Acid Track Music Development System.

<!-- TOC -->

- [Memory locations](#memory-locations)
- [Layout / jump list patterns](#layout--jump-list-patterns)
- [Oftentimes-observable content](#oftentimes-observable-content)
- [Observable implementation details](#observable-implementation-details)
- [Fixing the SID-bug](#fixing-the-sid-bug)

<!-- /TOC -->

## Memory locations

Preferred memory locations are 0x1000 and 0xe000.  The first one, as it leaves enough space up front for an editor or an intro, and can be used without further ado.

The latter on the other hand, because it left a maximum of "freely usable RAM" to the application program, while leaving 8kB for the music under the ROM area.  In that case a caller simply had to switch off the ROM for the play calls, and could turn it back on afterwards.

Please be aware, that a "fully fledged" driver itself takes 2kB, some even 3 - thus 8Kb for music and driver were a great choice for a lot of games.

## Layout / jump list patterns

Another well observable design decision made by many drivers is that
- Address: DriverStart + 0 → jump to init routine
- Address: DriverStart + 3 → jump to playback routine
- further "DriverStart + 3*N": a few different patterns for further Jumps following those 2 were observed:
  - some Drivers place explicit "multispeed playback" jumps @ DriverStart + 6
  - others have explicit "set global volume" functions (even additionally to multi-calls)
  - some have "mute a channel" functionality
  - some game players place multiple vectors there for running FX on one voice parallel to driving music on the other voices

But altogether, the basic Pattern "Init = Start Address", "Play = Start Address + 3" can be observed most of the time, while the other mentioned functionalities are indeed depending on the driver at hand.

## Oftentimes-observable content

Many drivers use the space at "Driver Start + 0x20" for a 32 bytes long text to be filled by the music author.
But this is mostly observable on demo drivers, where people leave their credits inside the code as well as on the screen ;)

## Observable implementation details

Some drivers use internal striding of variables to gain a memory layout comparable to the SID's oscillators.  These are often times less cycle-hungry than others. Some even try to run with a single level cache-line per OSC to achieve better performance by less variable accesses.

Other drivers do use multi-level caching to switch between the SID osc stride and their internal variable stride.  Which is much easier to extend to multiple SID chips driven by one driver, than the other "basic design idea".

## Fixing the SID-bug

The SID chip is bugged inside its hull curve generators, as die space did not suffice for a proper greater-equal comparator.

This bug, once triggered, leaves the hull curve stalled for at max. 37ms.

There has been a lot of reasearch about this bug and how to probaly force it to not occur.

But most of this is rather impractical to be implemented in a driver in case computational speed of audio output production is the premise.

Other strategies are to "force the bug" and hope, it does not retrigger at once.  While "hope it does not retrigger" may be nicely said, but a few facts about the research indicate it's not gonna help.

A Strategy I deemed not too bad was taking that basic idea of a "in case it could trigger, make it trigger, so following Note-Start has a fixed initial state".  And I derived a few options on how to trigger the bug under different circumstances.  In the end, an instrument had a selection of 4 different Hard Restart types, and the musician could set up the timing of those 2 extra events of a hard restart explicitly - as this depended heavily on selected music speed and update option.

Sadly, I must admit that I do not completely understand other concepts in use, nowadays.
When "playing around" with SIDbase the other day, I had my problems even with "my standard sounds" …
