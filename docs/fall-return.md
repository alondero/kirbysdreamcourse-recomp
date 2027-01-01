# The way back after a fall

Code: `src/decomp_fall_return.c`; the caller is `$83:9589`.

## Order of events

1. The caller stores the player word in `RETURN_PLAYER`, moves the camera to the place where the shot began, loads
   graphics set `$10` and palette `$19`, makes the carrier (task `$AA`) and Kirby (task `$AC`), and waits for
   `RETURN_DONE`.
2. The carrier comes in from the right edge at half height, with Kirby below it. It makes a second part (clone 1)
   and task `$AB`.
3. After 55 frames Kirby lets go and falls in a roll. The carrier flies off to the left; 70 frames later it sets its
   `CARRIER_GONE`, and the parts free themselves.
4. What happens at the end of the fall depends on his old place:
   - **floor**: he touches down in the middle of the screen, bounces once, and stands;
   - **water**: the same, with a splash first (tasks `$AE` and `$AF`) in the palette of the player;
   - **cup**: he falls into it behind everything else, and the hole counts as finished: `SINKING`,
     `PLAYER_SINKING` and `RETURN_FELL_OUT` are set as for a ball that rolls in.
5. `RETURN_DONE` goes up by one. On a warp cell (`$B0` to `$B9`) `PLAYER_ON_WARP` is set, so that the warp
   does not take him.

## Carrier

The graphics depend on `IS_NIGHT`:

- **day**: a round eye with a ring of spikes. Task `$AB` turns the spikes, six pictures of one frame, with a sound
  every two frames.
- **night**: a crescent moon with a face, five pictures of four frames. Task `$AB` only makes a sound every
  eight frames.

The identity of the two is not named in the code.

## Motion

These tasks do not use the mover. They write the velocity words (a fraction and a whole word per axis), and
the update routine adds gravity: `$0F00` in the fall, `$2E00` in the bounce, in 1/65536 pixel per frame squared.

For the last part of the fall `ReturnKirbyDraw` hands his layout to the ball's sprite (`OVERLAY_LAYOUT` and
the words after it) in the bucket of his place, so that hills can cover him.

With solid shapes on, `AddBack` in `src/course_props.c` shows him in place of these pictures, at the same
place and in the same frames ([models.md](models.md#the-ball)). The carrier stays a picture.

## Without energy

A player without energy who is not out of action also gets task `$AD`: circling stars over his head, with the
sound task `$7D`. They follow him until `RETURN_DONE` is set.

## Open questions

- Why the caller tests the cup with the same routine as well: it then takes the place for the ball from
  `$ECBB` and `$ECBD`, probably the place of the cup.
