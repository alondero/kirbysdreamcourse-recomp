# Sharing holes, courses and replays

## Share codes

A hole fits in a chat message:

```text
KDC1-040002CY5Q405B5M2KD5NQ43GGCPBSXSYBB2DTKZGGV4JMT5EG-ED09C241
```

- **Hole editor**, page **Share**: **Copy code** takes the open hole, **Paste code** puts the
  hole of the clipboard in the first empty place of the course, or in a new course.
- **Practice** and **More courses**: L copies the chosen hole, R pastes one into the editor. Only
  holes from the hole editor can be copied. A hole of the original game is game data, and
  the port does not hand that out.
- **Command line**, without a ROM:

```bash
KirbyDreamCourseRecomp --share-encode hole-01.kdchole
```

```bash
KirbyDreamCourseRecomp --share-decode "KDC1-..." received.kdchole
```

`--share-decode` never replaces a file. Both end with 2 when something is wrong.

The code may stand in the middle of other text. Small letters, line breaks, and O, I and L for
0 and 1 do no harm. A checksum finds missing or changed letters, and nothing is opened then.

### Format

`KDC1-`, the data, `-`, and eight hexadecimal digits: the CRC-32 of the `.kdchole` bytes. The
data is Crockford's base 32. Each cell is predicted from its neighbours and stored by an
adaptive range coder (`src/course_share_code.c`), so a hole of the size that the game uses needs
about 60 to 600 letters. The original file comes back byte for byte: 12x12, 40x40 and 64x64.

## Dropping a file on the window

This works on every screen, except while a hole is played for `.kdchole`, `.kdccourse` and
`.ips`, and during an online match.

| File | Where it goes |
| --- | --- |
| `.kdchole` | The first empty place of the open course in the hole editor, or a new course |
| `.kdccourse` | A new course in the hole editor |
| `.ips` | The course packs, ready in Practice and More courses |
| `.kdcreplay` | The replay library |

The content decides, not the name. Files are checked before anything is stored, a file
over 8 MiB is refused, and a notice says what happened. In the hole editor a dropped file opens there, as before.
