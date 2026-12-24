# Entering a hole and building its objects

`src/decomp_course_entry.c` (`$82:B0A4-$82:B2EA`) and `src/decomp_course_objects.c`
(`$82:B2EB-$82:BDBB`, `$82:EEED-$82:EF22`) prepare a hole. The course loader in bank `$80`
and the routines that it shares with the menus are still lifted; see
[scene-lifter.md](scene-lifter.md).

## Order of events

1. `ComputeMapNumber`: map = 8 x course + hole. `$ABB2` holds it, `$ABB4` its double and
   `$ABB6` its triple, for tables of 24-bit addresses.
2. The loader at `$82:B14B` clears the tilemap (`src/decomp_course_flow.c`), and
   `CoursePictureDecode` goes on from there: it unpacks four layers of the course's
   picture, two into bank `$7E` and two into `$7F`.
3. `ObjectsBuild` scans the floor kinds of all cells, right to left in each row.
4. `HoleOpen` puts the balls and the camera in place and fades in. It also runs when a turn
   begins, so it only draws the course again if the screen is dark.
5. `FirstShotIntro` moves the camera to the ball and shows a sign, before a hole's first
   shot only.

## Objects

A cell's floor kind decides everything. The scan counts each kind in `$B3B8` and makes an
object of a kind that needs a task of its own: up to 32, each with number, cell, height and
task. `$ABB8` maps a cell back to its object. The special floors find their object there;
see [special-floors.md](special-floors.md).

| Kinds | Built by | Notes |
| --- | --- | --- |
| `$40-$57` | `FoesBuild` | A picture is loaded once per kind and shared. |
| Gordo paths | `GordosBuild`, `GordoPathsJoin` | A path piece opens only towards a neighbor that opens towards it. |
| `$70-$7B` | `SpinnersBuild` | One task for each pair of kinds; the first starts 20 frames before the others. |
| `$AC-$AE` | `KrackoBuild` | Kracko's parts. |
| `$B0-$B9` | `WarpAdd` | Four groups. A warp leads to one of its own group. |

`SwitchesBuild` sets the state of day or night, spinners and water. The scan counts both
kinds of each switch, one in the low byte and one in the high byte. If the course has only
the second kind, it starts in the other state.

Four short routines of the special floors are in the first file, because they wait or
continue inside another routine. Two of them, `$82:8F5B` and `$82:A979`, cannot be reached;
the code keeps them so that every instruction of the bank has an owner.
