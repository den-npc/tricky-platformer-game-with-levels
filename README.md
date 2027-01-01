# Trust issues

A trap platformer with 100 levels. Get the farmer to the door. The floor is lying to you, and so is the door. Every fifth level hides a boss.

Open `index.html` in a browser to play. There is nothing to install.

- **Run:** arrow keys or A and D
- **Jump:** Space, W or up (hold to jump higher)
- **Throw eggs at a boss:** F, X or Enter
- **Or jump on it:** landing on top of a boss hurts it too, unless it is spiky
- **R** restart, **M** mute everything, **N** music, **Esc** menu
- Phones and tablets get on-screen buttons

## Easy, medium, hard

Choose on the menu, at any time. It applies to whichever level you start next.

- **Easy:** 80% speed, hidden traps leave clues (spike tips, cracked ground, shadows), bosses have a third less health
- **Medium:** the normal game
- **Hard:** 112% speed, spikes and loose platforms react sooner, bosses have a third more health

## Opening every level

Add `?all` to the address (`index.html?all`) to start with all 100 levels open. It keeps its own save, so normal progress is not touched.

## R36S and other ArkOS handhelds

`r36s/` turns the same game into a native port for 64-bit ARM handhelds, with every level open. `r36s/build.sh some-folder` makes `trust-issues-r36s.zip`. Unzip it into the `ports` folder of the games card. Run it again after changing `index.html`.

## Checking the levels

`./check.sh` (needs Node.js) searches for a way through every level, every trap variant and every boss, and prints `UNSOLVED` if it cannot find one. Run it after changing a level, and once each with `MODE=0` (easy) and `MODE=2` (hard) in front.

## Easter eggs

Every level hides one odd visitor in the background. Tap or click it to collect it; the menu keeps count out of 100.

## Stuck?

After ten deaths in a row on one level, the game shows a real hint and runs at 85% of its usual speed. After twenty it runs at 72%. Winning the level resets both.
