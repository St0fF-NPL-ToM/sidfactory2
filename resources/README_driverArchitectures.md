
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
- [Deeper strategies on driving the chip](#deeper-strategies-on-driving-the-chip)
- [A try to unify](#a-try-to-unify)
  - [unification in SF2](#unification-in-sf2)
  - [adding / extending the scheme](#adding--extending-the-scheme)
  - [player interface](#player-interface)
    - [player::init](#playerinit)
    - [player::play](#playerplay)
    - [player::set_volume | player::silence_all](#playerset_volume--playersilence_all)
  - [driver interface](#driver-interface)
  - ["Live Events"](#live-events)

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

## Deeper strategies on driving the chip

I personally had a lot of thoughts about internal resource management in a driver.

My latest state of research shows:

- Music Event data needs to be split on 2 levels per oscillator track
- an additional (2-level) Event Track can be added for the filtering due to options of "tempering the cutoff-frequency" manually

→ the reason for this 2-level - 2-level - split is simply the memory requirements. An upper layer selecting the "sequence" to use (with a possible modification), while these "sequences" describe the 2nd layer.  This packs best on 8bit systems.  With extra RLE-modifiers even better.

Instruments should only contain the really basic setup:
- ADSR during most of the Instruments play phase
- Wave Table pointer
- Hard Restart Configuration

Even a pulse- or a Filter-Pointer associated with the instrument itself doesn't make that much sense.

It does well serve to make filtered / unfiltered instruments, with some kind of filter priority management, it is great.  Still those initialization steps are then hardwired to specific situations (like Note-start) inside the driver, where the "overriding" would merely repeat code paths and overwrite previous results, thus wasting some precious computation time.

On the other hand - with a special "filter-track" coming into play, this would again make sense.

Then a specific "filter FX" pointer would indeed make sense.  In case the filter track was processed, first, the other tracks would omit filter init except for switching themselves into the filter path, when the filter track "plays a note".  As soon, as the filter track is ungated again, the control path would work as before, probably wasting a few cycles.

Pulse-Pointers, a pulse table and such playgrounds, as well as vibrato effects …

… are another kind of option.

To say it with a Musician's words: "vibrato is a way to play an instrument, not a part of it"

So, indeed, Vibrato simply is a delayed LFO modulator for the currently played frequency.

And, let's take a guess about Pulse Width Modulation … oh, well, it's also simply a value modified by an LFO, may it be only single-shot or a ramp - still the same kind of modulator.

And, there's a pretty deep point about this: code size and internal variable space.  If every option is a differently configured LFO, 4 such LFOs would most likely be sufficient inside a whole driver, in case their outputs are simply routed.

This concept is currently "in creation".

---

## A try to unify

We observed one explicit pattern that seems to be "unwritten law":
- Init = Start-Address
- Play = Start-Address + 3

These 2 Jump elements at the start of a driver are virtually everywhere.

Now, Editors could use their own "silence all" functionality, that may be why a "set volume" or "silence all" could not be observed throughout all drivers seen.

Further functionalities would all be extensions to the necessary minimum.

### unification in SF2

SF2 uses one fixed set of music information transport.  OrderLists and Sequences and their internal representations are all the same in the released driver versions.

Also, as SF2's SID emulation is pretty basic:
- emulate the Host CPU running the driver and record all SID register writes timings
- clock a virtual SID for a frame, feeding it those recorded writes

These 2 facts lead to a pretty special strategy on interacting with the driver: shared variables.

Actually, the driver does not know about any sharing happening.  But the SIDFactory knows memory locations of driver variables, reads those after a play call to update editor state.

This approach only works in case all drivers use the same internal approach on virtually everything.
So it needs to be removed or at least deprecated.

### adding / extending the scheme

Anyhow, that scheme obviously is the right approach:
- let the driver drive the SID write accesses
- get positional information from the driver thru explicit memory reads
- let the SIDs replay the write cycles

So, it rather seems the unification needs to take place inside the driver, or maybe an add-on to the driver, maybe called the "driver-driver".

Which leads back to my own wording - what is called a "driver" in SF2, I always called "player".

To me, this made the most sense, and in this situation it helps distinguish easier.

> [!INFO]
> - `driver` will be the 8bit-assembly component driving the SID `player` inside the emulation
> - `player` is the actual component running the music data producing SID register writes.

With this clarification in place, we can take further unification steps:

### `player` interface

Any player only needs 3 jump instructions right at its load address:
- `init( A := song_number )`
- `play`
- `set_volume( A )`|`silence_all`
  (in case the 3rd function ignores the given parameter, it shall be a "silence all" function.  As this would be the same as set_volume(0) )

These are supposed to work as described in the following:

#### `player::init`

In case a player's data contains different sets of musik, let's call them "tunes", the tune number to initialize for playing shall be provided within the accumulator register.

That way initializing `tune #`N would be as simple as:

```6510
        lda #tune_number
        jsr player::init
```

Now, another option I built into my players is: the init function returns the required frame callback rate in the Accumulator and a success indicator inside the carry bit.

I believe this is an option for a player itself to tell the playback user the required playcall rate, but not for an editor, which sets up the required playback rate.

#### `player::play`

This is as simple as it sounds.  Call that function to make the `player` take one time quantum step.

#### `player::set_volume` | `player::silence_all`

In case this function honours the content of the accumulator, it is a "Set Volume" function, otherwise it's only functionality shall be silencing all output.

---

### `driver` interface

Now, with this minimal `player` interface we can concentrate on editor requirements.

The editor needs to know by far more than a simple `player` exports.

I would personally even recommend to have a `player` be built side-by-side with its `driver`, so shared variables can be used with ease.

So, having a look at the header blocks prepending a SF2 driver, we find a block named "DriverCommon".  These are the internal variables existing inside all SF2 driver implementations.  In Theory, this concept is further abstractible to fit different drivers.

Contents + interpretations:
- `m_InitAddress` - where to "JSR" with A:=song for driver init
- `m_StopAddress` - where to "JSR" to make the update routine stop playing back music
- `m_UpdateAddress` - routine to call for updating the music playback state and SID chip
- `m_SIDChannelOffsetAddress` - obviously to see which track indexes which SID.
- `m_DriverStateAddress` - an address containing driver state as in 0x80: init, 0x40: play, 0x00 stop
- `m_TickCounterAddress` - where in memory are tick counts stored
- `m_OrderListIndexAddress` - position inside the respective order
- `m_SequenceIndexAddress` - where in memory to find the currently used sequence's position
- `m_SequenceInUseAddress` - and it's sequence number/address
- `m_CurrentSequenceAddress` - where are the current readings of the order interpreter - here: seq num
- `m_CurrentTransposeAddress` - transpose value
- `m_CurrentSequenceEventDurationAddress` - internal "duration" value's address
- `m_NextInstrumentAddress` - internal "nxt instr." value's address
- `m_NextCommandAddress` - internal "nxt cmd" value's address
- `m_NextNoteAddress` - internal "nxt note" value's address
- `m_NextNoteIsTiedAddress` - internal "nxt note no instrument restart" value's address
- `m_TempoCounterAddress` - The overall ticking value's memory position
- `m_TriggerSyncAddress` - address per voice/track, where a special "TS" value can be found
- `m_NoteEventTriggerSyncValue` - which value is this "TS"?

Now, this is extremely built upon SF2's architecture, but as most of it is derived off the SID chips architecture, other players share a lot of this.

Init, Stop and Update are interpreted from an Editor's point of view.

The Editor will require the driver to play notes with specific instruments on a specific track.  But in that case, the driver should still not continue playing anything else.

Which means for a "player": do not track, simply play/continue an instrument.

Such functionality inside a plain "player" is a waste of space in the final production.
But for an editor it is crucial, may it be for testing single instrument, or simply for jamming a melody …

**Arising requirement:** different player playback initialization routines and modes.

- Playback Mode: plays tracked music from OrderLists and Sequences
- Editor Mode: gets single events to process
  - e.g. play Note X, using instrument Y, modified by command C on track Z
  - e.g. release Gate on track Z

As I see a lot of addresses being modified from the ouside in SF2 - which is plain driver-internal knowledge, I'd rather introduce a shift using this intermediate command layer:

| COMMAND | PARAMETERS | expected result |
| :---: | :---: | :--- |
| InitPlayback | SONG #, timeline position [tocks] | initializes the driver, so it will start to playback selected song at selected timeline position. |
| InitLiveMode | no params | silences all voices, sets up internal playback at a stop position, thus the `player`'s update function will continue playing instrument data as if it reached the end of playback. |
| LiveEvent | differs upon event | the driver sets up the player to "act" accordingly |

The reason is pretty easy: in my latest development, the `player` is even more pipelined than before.  While playback is completely comparable, such an editor mode would need thourough `player` internals and those above presented addresses wouldn't be sufficient.

### "Live Events"

What kind of live events do make sense to predefine?

The point of this question is pretty simple: any instrument modifications will already be updated in the `player`'s memory.  So most likely it does make sense, though, to at least allow commands to be executed with an event.  Just the same as the actual event abstraction:
- parameter, command, event-payload

This could be made to follow suite with the `OrderEvent` and `SequenceEvent` definitions already introduced into SF2.  In Fact - the `SequenceEvent` definition already tells the wohle story!

***What about funny stuff like "double trigger"?***

You may ask "Wtf do you mean by that?" - well.  I believe the SID actually was designed to be one instrument itself and Bob Yannes actually admitted to this between the lines.  He seemed to have actually wanted to only create an instrument chip that was way ahead by mixing 3 channels of subtractive synthesis and an analogue filter unit, and had hoped to get multiple of them on a computer board.

So - why not be able to select a mode that plays multiple instruments with the same note (or some specified channel offset) on neighboured channels?

While writing these lines I realized this is already possible and needs no further ado, except the Editor code using it.

---
