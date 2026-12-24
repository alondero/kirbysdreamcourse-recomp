# Pictures of the save files and their editor

- `src/decomp_file_pictures.c`: formats, conversion, stamps, moving.
- `src/decomp_picture_editor.c`: the screen where the player draws.

## Formats

A picture has 32 by 24 pixels. The outer two on each side are a border, so 28 by 20 can be drawn.

| Form | Where | Layout |
| --- | --- | --- |
| Saved | `$70:002E`, `$60` bytes per file | one bit per pixel, four bytes per row |
| Expanded | `$39DA` while editing | 12 tiles of 16 colors, column by column |
| Enlarged | `$3DDA` | each pixel twice in both directions |

`PictureExpand` takes three colors: drawn, empty and border. The editor uses 1, `$A` and `$B`. The lowest
bit plane is then 1 for drawn pixels and the border, so `PictureReduce` only masks the border to get the
saved form back.

The ROM has five more pictures in the saved form for the owners of the ROM records, one for the award scene,
and seven stamps (parts of faces and heads).

## The editor

`PictureEditor` returns carry set if the picture was kept. Its state:

- `CURSOR_X`, `CURSOR_Y`: half pixels, so the cursor moves in steps of two;
- `EDITOR_REGION`: 1 the picture, 2 and 3 the two buttons below it;
- `TOOL`: 0 the pen, 1-7 stamps, taken from the angle of the wheel.

| Input | On the picture | Button 2 | Button 3 |
| --- | --- | --- | --- |
| A | draw or stamp | clear | keep and leave |
| B | erase (pen only) | invert | leave without saving |

- L and R turn the wheel, twice as fast after 32 frames.
- X and a direction move the whole picture; what leaves comes back on the other side.
- Y held with B on button 3 saves the picture and returns to the menu instead of playing.

The pen runs in the loop of `PictureEditor`. While another tool is on top, `EditorWheel` runs a loop of its
own with the same steps.

## Open questions

- `EditorErase` returns with the carry that the calls before it left when the pen is on top. Its caller
  leaves the editor if it is set. Whether that can happen was not tested.
- `PictureStamp` only adds pixels. There is no undo.
