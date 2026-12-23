# Smart gamepad: mapper mode

**Mapper mode** is where you place the controller's buttons and sticks on the game's on-screen controls. You
can do it at any time while playing, and add more as the game shows new buttons.

![Mapper mode opens from the Gamepad menu and shows a marker on each mapped button and stick, with the four categories at the bottom](../assets/mapper.webp)

## Use mapper mode

![Square is pressed on the controller, then a click on the game's attack button places its marker there](../assets/place-button.webp)

1. Press **left Option + E**, or choose **Gamepad > Mapper Mode** in the menu
   bar at the top of the Mac's screen.
2. Choose a category by its number, or click it in the bar at the bottom, then
   place the control:

   | Key | Category | Then |
   |---|---|---|
   | **1** | [Move](#feature-move) | Press on the center of the game's stick, drag to its edge |
   | **2** | [Camera/pan](#feature-camera-pan) | Press on an empty part of the screen, drag to set the size |
   | **3** | [Tap/hold](#feature-tap-hold) (already chosen) | Press a controller button, then click the spot |
   | **4** | [Skill Fan](#feature-skill-fan) (release to cancel) | Press a controller button, press on the game's skill button, drag to the middle of the areas around it |

   For Move and Camera/pan, you can also just push the stick instead of choosing
   the category. To change a button's category, place it again in the new one.

3. To adjust a control, drag its marker to move it or its circle to resize it.
   To remove it, click its marker and press **Delete**.
4. Press **left Option + E** again to [save](#save) and play.

The game keeps running, but nothing you do reaches it, so use its pause menu or a
safe spot.

<table>
<tr>
<td width="45%"><h3>Hide or show the markers</h3></td>
<td width="55%"><img src="../assets/markers.webp" width="400" alt="The markers over the game's buttons disappear, then come back"></td>
</tr>
<tr>
<td valign="top"><ul>
<li>Press <b>left Option + Shift + E</b></li>
<li>Or choose <b>Gamepad > Hide Markers</b> or <b>Show Markers</b> in the menu bar</li>
</ul></td>
<td valign="top"><ul>
<li>Markers show where each button and stick is placed. A marker turns yellow while you use it</li>
<li>They are shown each time scrcpy starts</li>
<li>The controls keep working while they are hidden. Mapper mode always shows them</li>
</ul></td>
</tr>
</table>

## Profiles

There are four profiles, for four games or four button layouts. scrcpy starts
with profile 1.

<table>
<tr>
<td width="45%"><h3>Switch</h3></td>
<td width="55%"><img src="../assets/switch-empty.webp" width="400" alt="In mapper mode, the empty profile 3 is chosen in the Gamepad menu, and the markers disappear, ready for a new mapping">
<br><br>
<img src="../assets/switch-profile.webp" width="400" alt="Profile 2 is chosen in the Gamepad menu during a race countdown, and the markers change to the new mapping"></td>
</tr>
<tr>
<td valign="top"><ul>
<li>Press <b>left Option + 1</b>, <b>2</b>, <b>3</b> or <b>4</b></li>
<li>Or click a profile in the <b>Gamepad</b> menu</li>
</ul></td>
<td valign="top"><ul>
<li>You can switch at any time, even during a game or in mapper mode</li>
<li>The new mapping works right away, and its name shows over the game for 3 seconds</li>
<li>Any button you are holding is released, so press it again</li>
<li>The menu has a checkmark on the active profile and shows which ones are empty</li>
</ul></td>
</tr>
</table>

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

## Take a snapshot

Press **left Option + Z**, or choose **Gamepad > Take Snapshot**, to save a picture
of the game. You can keep playing meanwhile.

- It is saved as a PNG in the folder your Mac uses for its own screenshots. If that
  folder isn't found, it goes to the Desktop.
- Markers and the pointer are left out, but the game's own text is not. Hide your
  player ID before sharing the picture.

## Feature reference

What each control does while you play:

<table>
<tr>
<td width="45%"><h3>Trackpad pointer</h3></td>
<td width="55%"><img src="../assets/trackpad.webp" width="400" alt="The pointer, a pink cross, moves to the Black Tea label and taps it, and the character picks up the drink"></td>
</tr>
<tr>
<td valign="top"><ul>
<li><b>Slide</b> to move the pointer, a pink cross</li>
<li><b>Press</b> to tap at its center</li>
<li><b>Press and slide</b> to drag</li>
</ul></td>
<td valign="top"><ul>
<li>Your controller must have a trackpad, such as a PS4 or PS5 controller</li>
<li>Needs no mapping, and its press can't be mapped to anything else</li>
<li>Use it for menus, items and anything else without a button</li>
<li>To change its speed, see <a href="smart-gamepad-params.md">launch options</a></li>
</ul></td>
</tr>
<tr>
<td width="45%"><a name="feature-tap-hold"></a><h3>Tap/hold</h3></td>
<td width="55%"><img src="../assets/tap-hold.webp" width="400" alt="One tap on the grappling hook button pulls the character up onto a roof"></td>
</tr>
<tr>
<td valign="top"><ul>
<li><b>Press</b> a mapped button to tap</li>
<li><b>Keep holding</b> to hold</li>
</ul></td>
<td valign="top"><ul>
<li>Touches its spot for as long as the button is held</li>
</ul></td>
</tr>
<tr>
<td width="45%"><a name="feature-move"></a><h3>Move</h3></td>
<td width="55%"><img src="../assets/move.webp" width="400" alt="The on-screen stick moves up and the character runs forward, then it moves down and the character turns and runs back"></td>
</tr>
<tr>
<td valign="top"><ul>
<li>Push the <b>left stick</b></li>
</ul></td>
<td valign="top"><ul>
<li>Touches the center and follows the stick, up to its circle</li>
<li><a href="#move-vs-camerapan">Read more: Move vs Camera/pan</a></li>
</ul></td>
</tr>
<tr>
<td width="45%"><a name="feature-camera-pan"></a><h3>Camera/pan</h3></td>
<td width="55%"><img src="../assets/camera.webp" width="400" alt="The camera turns around the character, who stands still">
<br><br>
<img src="../assets/pan.webp" width="400" alt="The right stick pans across the game's map"></td>
</tr>
<tr>
<td valign="top"><ul>
<li>Push the <b>right stick</b> to turn the view, or to pan a map</li>
</ul></td>
<td valign="top"><ul>
<li>Keeps going for as long as you push the stick, with repeated drags. Push further to go faster</li>
<li>Place it on an empty part of the screen, with no button inside its circle</li>
<li><a href="#move-vs-camerapan">Read more: Move vs Camera/pan</a></li>
</ul></td>
</tr>
<tr>
<td width="45%"><a name="feature-skill-fan"></a><h3>Skill Fan</h3></td>
<td width="55%"><img src="../assets/skill-fan.webp" width="400" alt="The skill areas open around the button, the stick moves to the left one, and releasing the button uses it"></td>
</tr>
<tr>
<td valign="top"><ul>
<li><b>Hold</b> its button to open the skill areas</li>
<li>Move the <b>right stick</b> to one</li>
<li><b>Release</b> the button to use it, or release at the center to cancel</li>
</ul></td>
<td valign="top"><ul>
<li>Release the button <b>before</b> the stick. Otherwise the stick returns to the center first, and the skill is canceled</li>
<li>Camera/pan stops meanwhile, and starts again once the stick has been back at its center</li>
<li>The left stick and the other buttons keep working</li>
<li>Only one skill at a time</li>
</ul></td>
</tr>
</table>

## Move vs Camera/pan

> **Version 1:** in mapper mode, Move is always the left stick and Camera/pan is
> always the right stick. They can't be switched.

Each stick moves an invisible finger on the phone's screen, but in a different way:

| | Move (left stick) | Camera/pan (right stick) |
|---|---|---|
| **The stick sets the finger's** | Position | Speed |
| **Stick held halfway** | The finger stays halfway to the circle's edge | The finger keeps sliding slowly |
| **Stick held all the way** | The finger rests on the circle's edge | The finger keeps sliding fast |
| **At the circle's edge** | It stops there | It lifts, goes back to the center and starts a new drag |
| **`sensitivity`** | Not used | Sets the speed |

- **Move** is like a thumb resting on the game's joystick.
- **Camera/pan** is like a thumb swiping again and again, so it also works on maps.
  On a map, the finger drags the map itself: push right to see what is on the left.