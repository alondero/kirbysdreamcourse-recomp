# Netplay: the course and the characters

How to play with someone over a network is in the [README](../README.md#online-and-lan-play). This
page is about what the two games settle before a match begins, and how they stay the same.

## Choosing a course

The host, the player who opened the room, chooses under **Mods → Netplay → Netplay course**, also in
the waiting room and from either seat. Off, the match opens the game's own two-player menus. On, it begins at the first hole of:

| Choice | Setting `netplay_course` | What the guest needs |
|---|---|---|
| a course of the solo game, normal or extra | `solo:1` to `solo:8`, `extra:1` to `extra:8` | nothing |
| a course from the host's [hole editor](practice.md#files) | `file:NN`, for `course-NN.kdccourse` | nothing, it is sent |
| a course of an [IPS pack](extra-courses.md) | `pack:<sha256>:N` | the same `.ips` file, under any name |

After the last hole the course begins again.

A course from the editor goes to the guest before the match and is kept there as
`saves/netplay/received/<sha256>.kdccourse`. It does not appear in the guest's editor or menus, and
none of the guest's own files change. A course that was received before is not sent again. An IPS
pack is never sent.

Holes the host has not finished are refused when the course is chosen. Holes left empty play as in an
exported course: the original hole of that number.

## Characters

Each player brings their own [character](players.md#characters), or Kirby with characters off.
The two need not match. With characters on, the [character screen](players.md#choosing-on-the-screen)
opens before the match, and the match waits until both have chosen. In either seat it is the
character of player 1 in that player's own settings.

The screen uses the functions in `src/netplay.h`: `KdcNetplayUseCharacterScreen(true)` before the
session starts makes the match wait, `KdcNetplayAwaitsCharacter()` says when to show the screen,
`KdcNetplayChooseCharacter()` gives this player's choice, and `KdcNetplayPeerCharacter()` tells
what the other player has chosen so far.

## What the two games settle

`src/netplay_setup.c` does this before the first tick, and knows no sockets, files or game. Its
packets travel beside the framework's own (`patches/snesrecomp-netplay-match-setup.patch`). They may
be lost, repeated or arrive in any order.

1. Both send **HELLO** ten times a second: version, a hash of the build and of the enabled gameplay
   mods, hold to keep ability, and the character. The host's also has the course: its kind, name, and
   for a pack or a file its SHA-256 and size.
2. A guest without the host's file asks for pieces of 1 KiB with **REQUEST**, up to 16 at a time, and gets
   each as a **CHUNK**.
3. Both send **READY** with a hash over the course and both characters. The match begins when a game has seen
   its own hash from the other side.
4. Whoever cannot go on sends **REFUSE** with a number. Each game has its own sentence for it, shown
   before the launcher opens again.

The identity in the rollback driver is `kdc-netplay-v2`. A game from before this exchange is refused
by either side.

## What the other side can do

Everything received counts as hostile:

- Lengths, kinds, characters and course numbers are checked, and the host's offer cannot change once made.
- A file may have at most 131,232 bytes. That is a course of eight holes on the whole canvas, 128 KiB
  of cells and 160 bytes of headers. A larger offer is refused before any memory is set aside.
- The file must have the promised SHA-256, must decode as a course, and each hole that is not empty must
  pass the editor's own check. Only then is it written.
- Its name on disk is the hash found here. Names from the other side are for display, without control
  characters, slashes or percent signs.
- The host answers only for pieces that exist and sends at most 500 KiB a second.
- A side that is silent for 10 seconds, or a transfer that stands still for 15, ends the attempt.

## Staying the same

The course in use is not in the game's memory. A rollback snapshot therefore has a short record at
its end: whether the agreed course is in use, a hash of the agreement and the number of frames
played. The record is part of the state digest that the two games compare, and a snapshot from
another agreement is not loaded. Snapshots outside netplay are as before.

A match keeps its save in `saves/netplay/kirby`. The ordinary one is not touched.

## Tests

`tests/test_netplay_course_packs.py` needs no ROM. It runs the agreement over a network that loses,
repeats and reorders packets, tries each refusal, and feeds both sides and the course reader changed
bytes under the address sanitizer.

```sh
KDC_TEST_NETPLAY=1 python -m unittest tests.test_netplay_loopback
```

This takes about four minutes and needs the ROM and a build from `tools/setup.py`. Two games play through a UDP
proxy with 10 to 50 ms of delay and 2% loss. The test compares a hash of the memory after each frame,
the whole memory at the end, and the ordinary saves. `KDC_NETPLAY_LOOPBACK_OUT=<folder>` keeps the
files. The games get their pads from `KDC_NETPLAY_SCRIPT` (`src/netplay_script.h`), which nothing
else sets.
