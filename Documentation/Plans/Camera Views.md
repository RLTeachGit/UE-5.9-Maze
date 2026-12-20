# Plan: first person, third person, top down and isometric views

Status: **all four stages built** (the four views, V, Q and E, the body, hiding the roof and floors above the player, see-through walls, and checks with playback and shoving; Class Design section 10), 2026-12-20.

## Why

Hunters chase you, search for you and come round the other side of their friends, but in first person you see none of it. Students should be able to pick how the game is seen, and switch while playing to watch what the hunters are doing.

## What was chosen

- **One Maze Character with a View setting** (option A): First Person, Third Person, Top Down or Isometric. The view is data, not a new class, the same lesson as Dim, Average and Cunning hunters being one class with three profiles.
- **Hide what is above the player** (option 1), using the tags Room Levels already put on their roof and upper floors.
- **See-through walls** (option 3): walls between the camera and the player fade out in a soft dithered circle, so the player and nearby hunters are always in view.

Not chosen: pulling the camera in when a wall is in the way (jumpy in corridors), lowered walls, separate character classes.

## How it works today

- `AMazeCharacter` has one camera at eye height (64 above the capsule centre) that turns with the controller. The actor turns with the mouse (`bUseControllerRotationYaw`).
- WASD walks along the actor's forward and right. The keys are made in code (`CreateInput`), with no input assets.
- Look settings come from Project Settings > Plugins > Maze Generator (`UMazeInputSettings`), or the character's own when Use Project Look Settings is off.
- Room Level and Maze walls are instanced static meshes using `WallMaterial` (the engine's default when empty). Upper floors are separate instanced components tagged `hide_above_in_playback`; the roof is tagged `hide_in_playback`.
- The player has no body.

## Stage 1: the views

On Maze Character, under a new **View** section:

| Setting | Default | What it does |
|---|---|---|
| View | First Person | First Person, Third Person, Top Down or Isometric |
| Use Project View | on | Take View from Project Settings, like the look settings, so a whole project is set once |
| Allow View Switching | on | The **V** key (gamepad: right stick click) moves to the next view while playing |
| Third Person Distance / Height | 350 / 80 | How far behind and above the camera sits |
| Top Down Height | 1400 | How high the camera looks down from |
| Isometric Distance / Angle / Turn | 1400 / 50 / 45 | How far, how steeply it looks down, and from which side |
| Body Colour, Show Default Body | blue, on | The body seen in the other views |

Nodes and events: **Set View**, **Next View**, **Get View**, **On View Changed**.

| View | Camera | Moving | Facing |
|---|---|---|---|
| First Person | at the eyes, turns with the mouse (as now) | along where you look | where you look |
| Third Person | on a boom behind, the mouse swings it round and up and down | W is away from the camera | turns smoothly to the way it walks |
| Top Down | straight down, north always up | W is up the screen | the way it walks |
| Isometric | fixed angle from one corner; Q and E turn it 90° | W is up the screen | the way it walks |

- Built with a Spring Arm (collision test off: stage 3 deals with walls) and the existing Camera, so nothing new is needed for first person and existing levels stay as they are.
- **The body**: made of simple shapes, like the Maze Enemy's default body, hidden from its own first-person camera. A custom mesh can replace it.
- Hunters, the map and the Player Tracker are unchanged: they follow the character, not the camera.

## Stage 2: hide what is above the player

In every view but First Person:

- the roof (tag `hide_in_playback`) is hidden;
- any component tagged `hide_above_in_playback` that is higher than the player's head is hidden, and shown again when the player climbs to it.

It is checked a few times a second and put back when the view goes back to First Person or the game ends. Levels built by hand join in by tagging their roof and upper floors, the same tags the Player Tracker already asks for. Hiding draws nothing but leaves collision, so nothing can fall through.

The Player Tracker also hides and shows these during playback. The view uses Hidden In Game and the tracker uses Visible, two separate switches, so neither undoes the other.

## Stage 3: see-through walls

New assets in Maze Generator's Content folder:

- **MPC_MazeView**: a Material Parameter Collection holding the player's position, the camera's position, the hole's size, and whether it is on.
- **MF_MazeSeeThrough**: a Material Function. It works out whether a pixel is between the camera and the player, and if so cuts it out with a soft dither (Opacity Mask). Anyone can drop it into their own material.
- **M_MazeWall**: a plain wall material that uses it. Room Level and Maze use it for walls and rails when **Wall Material** is empty.

The character fills in MPC_MazeView every frame in the other views, and turns it off in First Person. Settings: **See Through Walls** (on), **See Through Size** (150).

A student's own Wall Material keeps working as before; adding MF_MazeSeeThrough to it gives it the hole too. A level built by hand uses M_MazeWall, or its own material with the function.

The assets are made by an editor Python script, like the Hunter profiles, so they need the editor closed once.

## Stage 4: together and documented

- Try each view in Level_1 and WithStairs, with hunters chasing and the stairs climbed.
- Check the overhead map, the Player Tracker playback and the shove still behave.
- Tests: view switching, movement relative to the camera, hiding by height, the default wall material.
- Guide: "Controls and look settings" gets a "Choosing the view" part, in build_guide.py and README.md; Maze Generator README; Class Design (the view as data; the material function as a part others can reuse).

## Open questions

Answered 2026-12-20:

- **Body:** simple shapes with a Body Colour, like the Maze Enemy's; a custom mesh can replace it.
- **Switching:** V moves to the next view; untick Allow View Switching to lock one.
- **Isometric and top down:** the mouse does nothing; WASD moves on screen, the character faces where it walks, and Q and E turn the camera 90°.
- **Default view:** First Person, so existing levels play as now.

## What stage 4 found

- **Playback** takes the camera, so while it does, the character pauses its holes and its hiding (they belong to its own camera) and picks them up again after.
- **The roof showed during playback** after a view had hidden it: playback only hid parts it thought were visible, and its test counted the view's Hidden In Game too. Playback now looks only at its own switch, Visible.
- **Shoving** works the same in third person: out of the corner by 589 units after an "Oof!".
- **The overhead map** reads the player's position and the way its body faces, so it needs nothing new.

## After stage 4: the hole in the wrong place

A hole could appear away from the player. Two causes, both fixed:

- The material measured from the camera position the character wrote, which is not the camera drawing the picture when the view is ejected (F8) or a frame behind. MF_MazeSeeThrough now measures the player from the drawing camera (Camera Position WS), so the hole always lines up with the screen. CameraPosition is still written, for anyone who uses it.
- A Maze Character the player is not looking through, such as a spare one in the level, also wrote where it was. Now only the character the first player looks through moves the hole, and only the one that turned it on turns it off. Maze.Views.SeeThrough checks this.

Then, in tight corridors, walls beside and just beyond the player were cut too: the hole was a tube 150 wide that ran to within a few units of the player's middle. It is now a cone from the camera, See Through Size wide at the player (the same size on screen at every distance, so a wall near the camera gets a small hole), and it stops 60 units in front of the player's middle.
