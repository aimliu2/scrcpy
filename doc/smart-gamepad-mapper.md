# Smart gamepad: mapper mode

**Mapper mode** is where you place the controller's buttons and sticks on the game's on-screen controls. You
can do it at any time while playing, and add more as the game shows new buttons.

```bash
./run x --gamepad=touch --turn-screen-off --max-fps=60 --video-buffer=30
```

## Profiles

There are four profiles, for four games or four button layouts. scrcpy starts
with profile 1.

### Switch

Press **left Option + 1**, **2**, **3** or **4**, or click a profile in the
**Gamepad** menu, in the menu bar at the top of the Mac's screen. The menu has a
checkmark on the active profile and shows which ones are empty.

You can switch at any time, even during a game:

- The new mapping works right away, and its name shows over the game for 3 seconds.
- Any button you are holding is released, so press it again.

### Save

You always edit the **active** profile, so switch to the right one first.

| Action while editing | What happens to your changes |
|---|---|
| **Left Option + E** | Saved to the profile's file, replacing its old mapping |
| Switch to another profile | Saved, then you edit the other profile |
| Quit scrcpy, or the phone disconnects | Saved |
| **Esc** | Discarded, back to the last save |

An empty profile gets its file the first time you save a control in it.

### Files and names

Profiles are saved in `gamepad-profiles/`, in the folder you run scrcpy from. A
new one gets a default name, such as `2_2026-12-17_profile.json`.

To rename the active profile:

1. Press **left Option + E** to open mapper mode.
2. Press **N**.
3. Type the name, then press **Enter**. **Esc** keeps the old name.

**Gamepad > Rename Profile** does steps 1 and 2 for you. The new name is saved
right away, even if you discard your mapping changes afterwards. Names can use
English letters, numbers and most symbols, up to 40 characters.

You can also rename the file in Finder. Keep the number and the `_` at the start,
because they select the profile: `2_mygame.json`.

`--gamepad-profile=FILE` uses another file in place of profile 1. That file can't
be renamed from scrcpy.

## Use mapper mode

1. Press **left Option + E**, or choose **Gamepad > Mapper Mode** in the menu
   bar at the top of the Mac's screen.
2. Choose a category: press its number, or click it in the bar at the bottom.
   **Tap/hold** is already chosen.

   | Key | Category | Then |
   |---|---|---|
   | **1** | Move | Press on the center of the game's stick, drag to its edge |
   | **2** | Camera | Press on an empty part of the screen, drag to set the size |
   | **3** | Tap/hold | Press a controller button, then click the spot |
   | **4** | Skill Fan (release to cancel) | Press a controller button, press on the game's skill button, drag to the middle of the areas around it |

   After each control, the category goes back to Tap/hold. To change a button's
   category, choose the new one, press the button and place it again.

3. Adjust them if needed:

   | To | Do this |
   |---|---|
   | Place a stick without the bar | Push it, then place it as in the table above |
   | Move a control | Drag its marker |
   | Resize a stick or a Skill Fan | Drag its circle |
   | Remove a control | Point at its marker or click it, then press Delete or Backspace |

4. Press **left Option + E** again to save and play, or **Esc** to discard.

The game keeps running, but nothing you do reaches it. Use its pause menu or a
safe spot. **Left Option + Z** freezes only the picture (add Shift to unfreeze).

The trackpad press can't be mapped, because it taps at the pointer.

## While playing

- **Buttons:** touch their spot for as long as they are held.
- **Left stick:** touches its center and follows the stick, up to its circle.
- **Right stick:** turns the camera with repeated drags. Place it on an empty part
  of the screen, with no button inside its circle.
- **Skill Fan:** hold its button to open the skill areas, move the right stick to
  one, then release the button to use it. Release at the center to cancel.
  - Release the button **before** the stick. Otherwise the stick returns to the
    center first, and the skill is canceled.
  - The camera stops meanwhile, and starts again once the stick has been back at
    its center. The left stick and the other buttons keep working.
  - Only one skill at a time.
- **Left Option + Shift + E** hides or shows the markers.

## Fine-tuning

Edit the file by hand, then select its profile again to reload it:

| Setting | Values | Meaning |
|---|---|---|
| `x`, `y` | 0 to 1 | Position on the picture |
| `radius` | 0.03 to 1 | Size of the circle of a stick or a Skill Fan, relative to the shorter side |
| `dead_zone` | 0.01 to 0.9 | How far to push a stick before it reacts |
| `sensitivity` | 0.1 to 10 | Camera speed |

If a file has a mistake, the terminal shows the line. scrcpy keeps the current
profile, or doesn't start if the mistake is in profile 1.

`layouts` is a list so that more layouts can be supported later. For now it must
contain exactly one.
