# Community courses

**Community courses** in the in-game menu, from the title, shows a list of courses from a server
that you choose, with a picture of the first hole, and downloads them into the game.

**It is off.** Until you turn it on there, the game asks no server for anything. When it is on,
it asks only that server, and only while the page is open. The server sees your internet
address, as with any web page. No name, no identifier and nothing about your game is sent.

There is no official list yet, so the address starts empty. Copy the address of a catalog and
choose **Paste the address**. The settings are in `community.ini` in the data folder:

```ini
EnableCommunityHub = 0
CatalogUrl =
```

Downloads go through the system's own `curl` (part of Windows 10 and later, macOS and most Linux
systems). Not on Android.

## What a download does

1. The file has to match the SHA-256 in the catalog, else it is dropped.
2. It is read as a course of the hole editor, with the same checks as a dropped file.
3. The patch that the game plays is built on your computer from your own ROM. Servers send no
   patches and no game data.
4. `courses/community/<id>.kdccourse` and `<id>.ips` are written, and a proof replay if there is one.

The course is then in Practice and More courses. To remove it, delete its files.

## Making a list

A catalog is a static JSON file, for example on GitHub Pages:

```json
{
  "version": 1,
  "name": "My courses",
  "courses": [
    {
      "id": "moon-walk",
      "title": "Moon walk",
      "author": "Someone",
      "difficulty": "Hard",
      "shots": 30,
      "file": "courses/moon-walk.kdccourse",
      "sha256": "64 hexadecimal digits",
      "preview": "KDC1-...",
      "proof": "courses/moon-walk.kdcreplay",
      "proof_sha256": "64 hexadecimal digits"
    }
  ]
}
```

| Field | |
| --- | --- |
| `id` | Needed, once in the list. Up to 23 small letters, digits and dashes |
| `title`, `file`, `sha256` | Needed |
| `author`, `difficulty`, `shots` | Shown; `shots` is how many its maker needed (`par` in older lists is read too) |
| `preview` | A [share code](sharing.md) of a hole, drawn as the picture |
| `proof`, `proof_sha256` | A replay that shows it can be finished. Both or none |

Paths are relative to the catalog: letters, digits, `-`, `_`, `.` and `/`, no `..`, no other
server. Entries that break a rule are left out. Limits: 64 courses, 512 KiB for the catalog,
256 KiB for a course, 4 MiB for a proof. The address has to be `https`, also after a redirect.
Plain `http` works only to `localhost` and `127.0.0.1`, to try a list before it is published:

```bash
python3 -m http.server 8000
```

Share only courses that you made or may share.
