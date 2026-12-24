# Save files, score records and their screens

- `src/decomp_save_files.c`: battery memory, checksums, unlocks, sorting.
- `src/decomp_file_screen.c`: the menu and list of files.
- `src/decomp_score_records.c`: the pages of records.
- `src/decomp_file_window.c`: drawing, uploads and sounds for both.

The pictures are in [file-pictures.md](file-pictures.md).

## Battery memory, bank `$70`

| Address | Content |
| --- | --- |
| `$0010` | per file: course reached, or `$9999` for an empty file |
| `$001A` | per file: flags |
| `$0024` | per file: age, 1 the oldest |
| `$002E` | per file: picture, `$60` bytes |
| `$020E` | per file: checksum |
| `$0218` | per file and course: times played (up to 999), medal in the low two bits |
| `$0358` | per course: 25 records of 14 bytes |
| `$1938` | 32 bytes, cleared with the first file; use unknown |
| `$1958` | per course: 30 bytes, the order of the records |
| `$1B38`, `$1B3A`, `$1B3C` | files in use, files that reached course 8, next age |

Flags: 1 and 2 the map of the first and the extra set was shown, 4 and 8 the set is finished.

The checksum adds the plays and medals, the flags, the course and the file's records, plus `$1357`. The
picture and the age are not in it. A wrong checksum erases the file. The test runs at reset, before a course
is chosen, before it starts and after each hole.

## Records

A record holds the owner, the total, the times played, its last place and eight stroke counts. Owners 0-4 are files,
5-9 belong to five fixed records of each course in ROM, and `$44` is an empty record. The order is by total, then
by fewer plays, then by last place. In the order list 0-24 are saved records and 25-29 those of the ROM.

## After a course

`SaveCourseFinished` sets `COURSE_NEWS`: 1 a better medal, 2 a new course is open, 4 the set is finished, 8 the
score entered the records. The course map, the award scene and `RecordScreenAfterCourse` read it. A medal
needs a total within the course's limits; there are three.

## Unlocks

Six words at `$EAA9` say whether all eight courses of the first set have at least medal 1, 2 or 3, then the same
for the extra set. The mode menu accepts them from any file. To play the extra courses, the file itself
must have medal 2 on the first eight.

## The file screen

`FileScreen` loads everything, then `FileMenuRun` jumps to one of four routines: `FilePlay`, `FileNew`,
`FileErase`, `RecordScreen`. The windows are maps in bank `$7F`; both layers have four maps, and slides of 256
pixels move between them.

L or R held while a file is chosen opens the picture editor for it.

## Hidden change of medals

`FileScreenTask` waits for a sequence while the list is open to play, the cursor is on file 5, and that file has seen
its course map: X, X on the first pad, then R, A, Y on the second. After that, Y, B, A and X on the
second pad change the medals of courses 1-4 (5-8 with L), up and down change the course reached, and
start ends it. This was read from the code and not run.

## Open questions

- What `$1938` was for. Nothing in bank `$81` reads it.
- What `$1B3A` is used for; only the reset code writes it here.
