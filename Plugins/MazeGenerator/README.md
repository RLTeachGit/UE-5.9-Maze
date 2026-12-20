# Maze Generator

A UE 5.9 plugin that builds grid mazes you can use from Blueprints: a drop-in Maze actor, three generation algorithms (plus your own, written in Blueprints), step-by-step replay, a walking player, an overhead map, maze file export/import, and baking a maze into a level.

It also has a **Room Level** actor that builds rooms joined by corridors, with gaps left for doors, and a **Lock and Key** framework for doors, keys and pickups.

## Add it to a project

1. Close the Unreal Editor.
2. In your project folder (the one containing the `.uproject` file), create a folder called `Plugins` if there isn't one.
3. Copy the whole `MazeGenerator` folder into `Plugins`, so you have `YourProject/Plugins/MazeGenerator/MazeGenerator.uplugin`.
4. Open the project.

If you were given a **packaged** copy (it has a `Binaries` folder), it opens straight away on the platform it was packaged for.

If you have the **source** copy (no `Binaries` folder), Unreal asks to rebuild the plugin the first time. Click Yes. This needs Xcode on a Mac or Visual Studio with the C++ game development workload on Windows.

To check it loaded: `Edit > Plugins`, search for "Maze Generator".

## Quick start

1. Open `Window > Place Actors` and search for **Maze Actor**. Drag it into the level.
2. Press Play.

That is all that is needed. By default the Maze actor:

- builds a 10 x 10 maze,
- gives the player a walking character in the start cell (so they cannot fly over the walls),
- puts an overhead map in the top-right corner.

Each of these is a tick box on the actor, so any of them can be turned off.

> In an Open World (World Partition) level the Maze actor is always loaded, so Level Blueprints can refer to it.

## Maze actor settings

Select the Maze actor and look at the Details panel. The Maze sections are directly under Transform.

| Section | Setting | What it does |
| --- | --- | --- |
| Maze | Width, Height | Number of cells each way |
| Maze | Seed | The same seed always makes the same maze |
| Maze | Algorithm | Recursive Backtracker, Prim, Kruskal, or your own |
| Maze | Start Cell, End Cell | Where the player enters, and the goal |
| Maze | Generate Maze, Randomize Seed, Bake To Level | Buttons |
| Maze \| Size | Cell Size, Wall Height, Wall Thickness | Dimensions in Unreal units |
| Maze \| Look | Wall Mesh, Floor Mesh and materials | Meshes are stretched to fit |
| Maze \| Player | Use Maze Character | Swap a flying player for a walking character at the start cell |
| Maze \| Player | Player Character Class | Use your own character Blueprint instead, when the game mode does not already give the player a walking character (with a Maze game mode, set its Default Pawn Class) |
| Maze \| Map | Show Map | Put the overhead map on screen when the game starts |
| Maze \| Map | Map Cells Visible | 0 shows the whole maze; a number zooms in around the player |
| Maze \| Markers | Show Start And End Markers | A coloured pad and tall beacon in the start cell (green) and end cell (red) |
| Maze \| Markers | Start Marker Color, End Marker Color, Marker Beacon Height | Colours, and how tall the beacons are (0 leaves just the pads) |
| Maze \| Debug | Show Solution Path | Draw the shortest route from start to end |

## The overhead map

The map shows the walls, the player (an arrow), the start cell (green **S**) and the end cell (red **E**).

In a Room Level with more than one floor, the map shows the floor the player is standing on and says which. Stairs are short bars in **Stairs Color**; fainter bars are stairs coming up from the floor below. The start, the end and tagged actors are shown only on their own floor.

**Mark your own objects:** select any actor, find `Tags` in the `Actor` section of the Details panel, and add the tag `show_on_map`. It appears on the map as a yellow square and follows the actor as it moves.

**Add the map yourself:** untick `Show Map` on the Maze actor, then either

- call **Add Maze Map To Viewport** from `Event BeginPlay`, or
- use **Create Widget** with the class `Maze Map Widget`, set its options, then **Add to Viewport**.

**Restyle it:** create a Widget Blueprint with `Maze Map Widget` as its parent class, change the colours and sizes in its Class Defaults, and choose it as the `Map Widget Class` on the Maze actor.

**Try it without any Blueprint:** press the backtick key in game and type `Maze.ShowMap`.

## The player

`Maze Character` is the player, with a capsule collider. Controls work without any setup: WASD or arrow keys to move, mouse to look, Space to jump, or a gamepad's two sticks. V changes the view, and Q and E turn the views from above.

### Views

| View | Camera | Walking |
|---|---|---|
| First Person | At the eyes, turned by the mouse | Where you look |
| Third Person | On a boom behind, swung round by the mouse; pulled in front of a wall behind the player | Away from the camera; the player turns to the way it walks |
| Top Down | Straight down from Top Down Height, with Top Down Turn up the screen (0 is along the level's X) | Up the screen; Q and E turn the view 90° |
| Isometric | From Isometric Distance, looking down at Isometric Angle from Isometric Turn, with a narrow lens (Isometric Field Of View) | Up the screen; Q and E turn the view 90° |

The project's starting view is **View** in Project Settings > Plugins > Maze Generator. On a character, untick **Use Project View** to give it its own, and untick **Allow View Switching** to stop V. Nodes: **Get View**, **Set View**, **Next View**, **Turn View Around**, **Refresh View** (after changing the view settings or Body Color yourself), **Get Walk Forward**; event **On View Changed**.

In every view but first person the roof and the floors above the player's head are hidden (**Hide What Is Above**, on by default): anything tagged `hide_in_playback` (an actor, or one of its components), and any component tagged `hide_above_in_playback` whose position is higher than the top of the player's head. A Room Level tags its roof and each upper floor's parts for you. Hiding uses Hidden In Game, so collision stays and the Player Tracker's own hiding is left alone; whatever was hidden is shown again in first person or when the player goes.

**See-through walls** (**See Through Walls**, on by default): in the views from outside, the character writes its position into the Material Parameter Collection `MPC_MazeView` every frame, and the material function `MF_MazeSeeThrough` cuts a dithered hole in any wall between the camera drawing the picture and the player. The hole is a cone from the camera, **See Through Size** wide where the player stands, so it is the same size on screen near and far; it stops just in front of the player, so walls beside the player stay solid in tight corridors (and it is never below the player's feet, nor in shadows). `M_MazeWall`, the engine's grid material with that function on its Opacity Mask, is what Room Level and Maze walls and stair rails use when their **Wall Material** is empty. To give your own wall material the hole, add a Material Function Call to MF_MazeSeeThrough (it is under Maze in the palette), plug it into Opacity Mask and set Blend Mode to Masked. In third person, see-through walls also let the camera stay behind a wall instead of being pulled in front of it. All three assets are in the plugin's `Content/Materials` folder; tick **Show Plugin Content** in the Content Browser to see them.

In the views from outside the player has a plain body (a capsule with a dark visor showing which way it faces), coloured **Body Color**. Untick **Show Default Body** when the player has a mesh of its own; put it under **Visuals** so it turns with the player.

### Look settings

How the view answers the mouse and a gamepad or joystick is set once for the whole project, in **Project Settings > Plugins > Maze Generator**. No Blueprint is needed.

| Setting | Default | What it does |
|---|---|---|
| Mouse Sensitivity | 0.5 | Multiplier for mouse look. Lower is slower. |
| Stick Turn Rate | 90 | Degrees per second left and right with the stick pushed all the way. |
| Stick Look Up Rate | 50 | Degrees per second up and down. |
| Stick Dead Zone | 0.2 | How far the stick must move before it does anything. Stops drift. Also used for walking. |
| Stick Curve | 2 | 1 is even; higher makes small pushes gentler. |
| Max Look Up / Max Look Down | 50 / 50 | How far the player can look up and down, in degrees. |
| Invert Look Up Down | off | Swaps up and down. |

To give one character different settings, untick **Use Project Look Settings** on it and fill in **Look**.

You can also set `Maze Game Mode` as the `GameMode Override` in World Settings, which uses the same character.

## Health, enemies, missiles and pickups

Enemies, missiles and pickups **tell the player what they do**, so the player never needs to know what kinds exist. The step-by-step guide is in the [main README](../../README.md#enemies-hits-and-pickups), and the reasons behind the design are in [Class design](../../Documentation/Class%20Design.md).

### Maze Character

| Setting or node | What it does |
|---|---|
| Health | A percentage, 100 to start. It can go above 100. |
| Max Health | The most Heal can give. 0 means no limit. |
| Defence | Points blocked from every hit, 0 to 1000. |
| Damage Per Health Point | Points of damage that take 1 of health. Default 10. |
| Print Messages | Print a line for each event that has not been overridden. |
| Take Hit (From, Damage, Description) | What enemies, missiles and traps call. Returns the health lost. |
| Heal (Amount), Set Health, Revive (New Health) | Change health. Revive also clears Is Dead. |
| Collect (Pickup) | What a pickup calls. Overridable. |
| Is Dead, Get Health Fraction | Read the state. The fraction is 0 to 1, for a Progress Bar. |
| Walk (Direction, Amount) | Moves the character if Can Move allows it. |
| Overridable: Defend, Hit Taken, Died, Healed, Revived, Collect, Can Move | Each does something sensible if left alone. |
| Events: On Health Changed, On Died, On Revived, On Collected | Fire when those things happen. |

### Maze Enemy

A Character. Until it has a mesh it is a red capsule with its name and a health bar above it.

| Setting or node | What it does |
|---|---|
| Enemy Name | Shown above it and used in messages. Empty uses the class name. |
| Attack Power, Attack Description | What it tells the player when it attacks. Power is 0 to 1000. |
| Attack On Touch, Attack Cooldown | Attack by itself on contact, and how often while in contact. |
| Only Attack Players | Leave other characters alone. |
| Projectile Class | What **Fire** launches. |
| Attack (Target), Fire (Target) | Attack or shoot now, from a Blueprint. |
| Health, Max Health, Defence, Damage Per Health Point | Its own health, worked out the same way as the player's. |
| Take Hit (From, Damage, Description), Heal (Amount) | What anything hitting or healing it calls. |
| Destroy When Dead | Remove it at 0 health. |
| Show Default Body, Body Color | The red capsule. Turn it off once the enemy has a mesh. |
| Show Status, Status Widget Class, Status Height | The name and health bar. |
| Overridable: Defend, Hit Taken, Died. Event: Attack Landed | As on the player. |

### Maze Projectile

| Setting or node | What it does |
|---|---|
| Damage, Description | What it tells the player when it lands. Damage is 0 to 1000. |
| Speed, Life Time | How fast it flies and how long before it disappears. |
| Only Hit Players | Pass through other characters. |
| Apply To (Target) | Overridable. Left alone it calls Take Hit on the target. |

### Maze Pickup additions

| Setting or node | What it does |
|---|---|
| Pickup Name, Value, Special Power | Carried to the player's Collect. |
| Apply To (By Whom) | Overridable. Left alone it calls Collect on a Maze Character. |
| Visuals | A movable point for meshes. The touch area hangs on it too, so both lift off the floor together. |

Maze Lock, Room Teleporter, Maze Enemy and Maze Projectile also have a **Visuals** point.

### Maze Game Mode

| Setting | What it does |
|---|---|
| Player Widget Class | A widget, such as a health bar, put on screen once when the level starts. |

## Watch a maze being carved

Call **Play Generation** on the Maze actor (for example from a key press in the Level Blueprint). Every wall goes up, then passages are carved one step at a time. `On Step Carved` fires for each step and `On Generation Finished` fires at the end. Use a high `Steps Per Second` for big mazes.

## Write your own algorithm in Blueprints

1. Create a Blueprint class with **Maze Algorithm** as the parent.
2. Override the **Generate** event. The grid arrives with every wall closed.
3. Call **Carve Passage** or **Carve Passage Between** on the grid to open walls. Useful nodes: `Get Neighbours`, `Get Unvisited Neighbours`, `Is Visited`.
4. Use the "from Stream" random nodes with the **Random** pin, so the same seed always gives the same maze.
5. Pick your class in the Maze actor's `Algorithm` dropdown.

## Lock and Key

A small framework for "find the key, open the door" gameplay. The C++ classes only keep track of the rules. What a lock looks like, and what happens when it opens, is built by students in Blueprint children.

| Class | What it is | Typical Blueprint child |
| --- | --- | --- |
| Maze Lock | Locked until a key with the same **Key ID** is used on it | `BP_Door`, `BP_Gate`, `BP_Chest` |
| Maze Key | Opens every lock with the same Key ID | `BP_KeyCard`, `BP_FloorButton` |
| Maze Pickup | Anything collected by touching it (a key is a pickup that also opens locks) | `BP_Coin`, `BP_HealthPack` |
| Maze Lock Sequence | A list of locks that must be opened in order; it is itself a lock | `BP_VaultDoor` |
| Maze Key Ring | Component holding the keys a player carries; added automatically on the first pickup | Read it for a HUD |

Suggested content layout, already created in this project: `Content/LockAndKey/Locks`, `Keys`, `Pickups`, `Sequences`.

### Build a door and a key

1. In `Content/LockAndKey/Locks`, create a Blueprint Class, pick **Maze Lock** as the parent, and name it `BP_Door`.
2. Select **Visuals** and add a Static Mesh component under it for the door (the engine Cube will do). Leave its collision blocking so it stops the player.
3. Select that mesh and add a **Maze Door Mover** under it. The door now swings open when the lock is unlocked, with no nodes at all. See [Opening and closing a door](#opening-and-closing-a-door) for sliding and shrinking doors.
4. Optional: add **Event Unlock Failed** and show a "you need the key" message. `Reason` says whether it was the wrong key, already open, or not this lock's turn.
5. In `Content/LockAndKey/Keys`, create a Blueprint Class with parent **Maze Key**, name it `BP_Key`, and add a mesh. Turn the mesh's collision off: the built-in Collider does the touching.
6. Place both in the level and give them the same **Key ID** (for example `Red`). Play: walk into the key, then into the door.

### The ready-made door

**Maze Door** is a Maze Lock that already looks like a door: a painted steel door in a frame, with a window, a handle, hinges and a plate along the bottom, and a Maze Door Mover that swings it open when it is unlocked. It is built from stretched cubes, so there is no mesh to import. Use it as a Room Level's **Door Class**, drag it into a doorway, or make a Blueprint child to restyle it.

![The ready-made Maze Door](../../Documentation/images/maze_door.jpg)

| Setting | Default | What it does |
|---|---|---|
| Door Width / Door Height / Frame Depth | 100 / 220 / 25 | The opening it fills. A Room Level sets these for each doorway. |
| Frame Width | 5 | Width of the frame's bars. 0 leaves the frame out. |
| Leaf Thickness | 5 | Thickness of the door itself. |
| Window | on | Cut a window in the door. |
| Window Width / Window Height / Window Bottom | 45 / 45 / 140 | The window's size, and the height of its bottom edge above the floor. Kept inside the door if too big. |
| Glass Material | none | What the pane is made of. Use a translucent material. With none, the pane is not drawn. |
| Glass Blocks | on | The pane stops the player and missiles, drawn or not. |
| Door Color / Frame Color / Metal Color | greys | Metal is the handle, hinges and bottom plate. Colours look much lighter in a bright level than in the picker. |
| Leaves | Single | **Single** is one door. **Double** is a pair that meet in the middle, each hinged on its own side, with a window and handle each. **Double If Wide** gives a pair in a wide doorway and one door in a narrow one. |
| Double From Width | 150 | With Double If Wide: the doorway width from which the door becomes a pair. 150 gives a pair in a doorway two tiles wide. |
| Opening | Swing | **Swing** on its hinges, **Slide Sideways** into the wall, **Slide Up** like a shutter, or **Custom** to set the Mover up yourself. Sliding doors have no hinges, and a pull bar in place of the lever handle. |
| Hinge On Left | on | Left as seen from inside the room. The handle goes on the other side. A door that slides sideways slides towards this side. |
| Opens Into Room | on | Off swings out of the room. Only used when nobody in particular opened the door: unlocked by someone, it swings away from them. |
| Handle Height | 100 | Height of the handle above the floor. |

- **It is not stretched.** When a Room Level fits it to a doorway it lays every part out again at the new size (**Set Opening Size**), so a double-width doorway gets a wider door with the same handle, frame and window.
- **A pair opens together.** Both doors follow the lock. A swinging pair opens like gates, away from whoever unlocked it; a sliding pair slides apart into the walls either side, or up together. The second door has its own mover (**Second Mover**), so its events and Duration are separate: for one sound, use the lock's **Event Unlocked**.
- **Sliding doors cannot trap anyone.** A door that slides sideways goes into the wall beside the doorway, and one that slides up goes above it, so neither sweeps across the floor.
- **To open it another way,** set Opening to **Custom**, then select its **Mover** component in a Blueprint child and set it up as you like, for example Mode Scale. The other Opening choices set the Mover's Mode and direction for you; its Duration and Smooth are always yours to change.
- **After changing a setting from a Blueprint at run time,** call **Rebuild Door**.
- **Sounds:** select the Mover and add its **On Started Opening** event.
- **Hunters ask it to let them through.** With the Hunter plugin, a hunter stuck at a Maze Door calls its **HunterCanPass**: locked, it says no and the hunter goes another way; unlocked, it opens away from the hunter. Override **Hunter Can Pass** in a Blueprint child to change the answer, for example a door only guards may open.

### Opening and closing a door

**Maze Door Mover** is a component that opens and closes whatever it hangs under. Add it below your door mesh in the Components list. Closing is the same movement backwards.

| Mode | What it does | Its settings |
|---|---|---|
| **Rotate** | Swings round a hinge. | **Axis** (Z is an ordinary door, Y with the hinge at the top lifts like a garage door), **Angle** (90; a minus number swings the other way), **Hinge** (Left, Right, Top, Bottom, Centre, or Where This Component Is). |
| **Slide** | Slides out of the way. | **Direction** (Up, Down, Left, Right, Forward, Back), **Distance** (0 slides by the door's own size, just enough to clear the doorway). |
| **Scale** | Shrinks away to nothing. | **Shrink X / Y / Z** (tick any of them), **Shrink Towards** (Centre, or an edge: Bottom sinks into the floor). |

Left and right are as seen from inside the room, looking out through the doorway. For a hinge anywhere else, set Hinge to **Where This Component Is** and move the mover to the spot.

| Setting | Default | What it does |
|---|---|---|
| Duration | 1 | Seconds to open or close. 0 is instant. |
| Smooth | on | Start and stop gently. |
| Start Open | off | Be open when the game starts. |
| Follow Lock | on | On a Maze Lock: open when it is unlocked, close when it is locked. |
| No Collision When Open | off | Let things pass through the door once it is fully open. A door that has shrunk away never blocks, and is hidden. |

| Node or event | What it does |
|---|---|
| Open / Close / Toggle | Start moving. Toggle turns round a door that is half way. |
| Open Away From | Open a rotating door so it swings away from an actor, for example the player who pressed the button. |
| Set Open Amount | Jump to a position, 0 closed to 1 open. No events fire. |
| Is Open / Is Closed / Is Moving / Get Open Amount | Where it is now. |
| **On Started Opening** / **On Started Closing** | Fire the moment the door sets off, and again if it turns round half way. The place to play a sound. |
| **On Opened** / **On Closed** | Fire when the door has finished moving. Select the mover in your Blueprint and press **+** beside the event to get it in the graph. |

Good to know:

- **It never opens into the player.** With **Open Away From Opener** on (the default), a rotating door on a Maze Lock swings away from whoever unlocked it, from either side. The sign of Angle is then only used when nobody in particular opened it. Untick it to always swing the way Angle says.
- **Not only for locks.** On any other actor, call **Open** and **Close** yourself, for example from a trigger box. Use **Open Away From** with the player to get the same safe swing.
- **One mover per mesh.** For a pair of doors, give each mesh its own mover: one hinged Left, the other Right.
- **It works with doors the level has stretched.** The mover measures the door each time it sets off from closed, so the hinge is always at the real edge.

### Two kinds of key

- **Carry** (default): the key is picked up and joins the player's Key Ring. Walking into a matching lock uses it.
- **Trigger**: the key stays where it is and works as a switch or pressure plate. Touching it opens its **Target Locks**, or every lock with a matching Key ID if that list is empty.

Touching works with any collider that generates overlap events, so a child Blueprint can add its own box or capsule instead of the default one. Pickups work the same way, with **Pick Up On Touch**.

### Lock settings

| Setting | What it does |
| --- | --- |
| Key ID | The key that opens it. `None` means no key is needed |
| Starts Locked | Untick for something that begins open |
| Consume Key | Opening the lock takes the key off the Key Ring |
| Can Be Relocked | Allow the **Lock** node to lock it again |
| Unlock On Touch | Try the keys of any player who walks into the Touch Area |
| Show On Map | Mark it on the maze map |

### Events and nodes

| On | Events (override in the child, or bind from another Blueprint) | Nodes |
| --- | --- | --- |
| Lock | Unlocked, Locked, Unlock Failed, State Changed | Try Unlock, Try Unlock With Key Ring, Force Unlock, Lock, Is Locked, Accepts Key (overridable) |
| Key | Picked Up, Used, Rejected | Use On Lock, Use Key, Pick Up, Put Back |
| Pickup | Picked Up | Pick Up, Put Back, Can Be Picked Up (overridable) |
| Lock Sequence | Step Unlocked, Wrong Order, Sequence Reset, plus all the Lock events | Reset Sequence, Get Progress, Get Next Lock, Get Num Locks |
| Key Ring | Keys Changed | Get Key Ring, Has Key, Get Keys, Add Key, Remove Key |

### Locks that must be opened in order

1. Place the locks (for example three `BP_Pedestal` locks with Key IDs `A`, `B`, `C`) and their keys.
2. Place a **Maze Lock Sequence**, or a Blueprint child of it such as `BP_VaultDoor`.
3. On the sequence, add the three locks to **Locks** in the order they must be opened.
4. The sequence's **Unlocked** event fires when the last lock opens. **Step Unlocked** fires for each one, which is useful for lighting up indicators.

**On Wrong Order Action** decides what happens when the right key is used on a lock before its turn: `Reset All` (default) relocks every lock and hands back the keys they used up, so the player can always try again; `Ignore` changes nothing. Using the wrong key is never counted as a wrong-order attempt. Untick **Must Be In Order** to accept the locks in any order. A sequence can be a step in another sequence.

## Room levels

The **Room Level** actor builds a set of rooms joined by corridors. Drag it into a level from the Place Actors panel (search `Room Level`). Everything is made of square tiles, one metre across by default.

| Setting | Default | What it does |
| --- | --- | --- |
| Number Of Rooms | 6 | Always makes exactly this many |
| Min Room Size | 5 x 5 | Smallest room, in tiles |
| Max Room Size | 10 x 10 | Each room is a random size between the two |
| Seed | 12345 | The same seed always makes the same level |
| Corridor Width | 2 | In tiles |
| Door Width | 1 | In tiles, never wider than the corridor |
| Extra Connections | 0 | Extra corridors, so there is more than one route |
| Roof | off | Puts a roof on, and hangs a light in every room and along the corridors |
| Floor Plan | none | A Room Floor Plan asset to build instead of generating rooms |
| Door Class | none | An actor to put in every doorway when the game starts |
| Fit Doors To Doorways | on | Stretches each door from Door Class to fill its doorway |
| Pickup Classes | empty | What to make at `P1`, `P2`, ... in a floor plan |
| Enemy Classes | empty | What to make at `E1`, `E2`, ... in a floor plan |
| Generator | Scattered Rooms | How the rooms are laid out |

Under **Rooms > Size** are Tile Size, Wall Height, Wall Thickness and Door Height (the wall carries on above each doorway; set it to 0 for openings to the top).

**Wall Thickness** is 25 by default. A wall is still one whole tile in the plan, but it is built as a thin wall through the middle of its tiles, with floor on both sides. That makes each room 75 units wider and longer than its tile count: a 5 x 5 room measures 5.75 m between walls. Set Wall Thickness to the Tile Size (100) for walls that fill their tiles, which keeps rooms exactly to their tile count. The Player, Map and Markers sections work the same way as on the Maze actor. The **Generate Level** and **Randomize Seed** buttons rebuild it.

The built-in generator scatters the rooms, joins each one to its nearest neighbour until every room can be reached, then adds any extra connections. Corridors go round other rooms, never through them.

### Doors

Every place a corridor meets a room is a **doorway**: a gap in the wall, left empty for a door.

- **Easiest:** set **Door Class** to your door Blueprint (for example a `BP_Door` based on Maze Lock). One is spawned in the middle of each doorway at floor level, with its forward (X) direction pointing out of the room. Override **Door Spawned** in a Blueprint child of Room Level Actor to set each one up, for example to give each door a different Key ID.

  With **Fit Doors To Doorways** on (the default), each door is stretched and moved so its meshes exactly fill the opening: as wide and as tall as the doorway, standing on the floor in the middle of the wall. A plain Cube under **Visuals** is enough; you do not work out any scale. A door thicker than the wall is thinned to fit, and a thinner one is left as it is. On a Maze Lock only the meshes under **Visuals** are stretched, so the touch area keeps its size. On an actor with no component called Visuals, the meshes under its root are stretched. The same happens to doors made by **Bake To Level**.

  Each mesh is stretched by itself and Visuals is left alone, so a stretched door can still swing, slide or shrink with a **Maze Door Mover**. You can also call **Fit Door To Opening** on any actor, with the size from **Get Doorway Size**.
- **By hand:** `Get Doorways` lists them, and `Get Doorway Transform` and `Get Doorway Size` say where each one is and how big the opening is, so you can spawn whatever you like.

A doorway is as deep as the Wall Thickness (25 units by default), so a door mesh should be about that deep, as wide as Door Width (100 units per tile), and as tall as Door Height. `Get Doorway Size` gives the exact opening.

### Floor plans from a spreadsheet

Instead of a generated level you can draw your own in Excel (or Numbers, or Google Sheets): one cell per tile, one metre each.

| In the cell | Meaning |
| --- | --- |
| `#` | Wall |
| `.` | Floor |
| `D` | Doorway |
| `W` | Window: a wall with an opening you can see through but not climb through |
| `S` | Where the player starts (one only) |
| `X` | The goal (one only) |
| `P1`, `P2`, ... | A pickup. The number picks the entry in **Pickup Classes** |
| `E1`, `E2`, ... | An enemy. The number picks the entry in **Enemy Classes** |
| `T1`, `T2`, ... | A teleporter to level 1, level 2, ... |
| `:` | Corridor floor (optional: it only affects where roof lights go) |
| `O` | A hole in an upper floor |
| `^` `v` `<` `>` | One tile of stairs up to the next floor; the arrow points uphill |
| `FLOOR` | On a row of its own: everything under it is the next floor up |
| empty | Nothing |

Tips for drawing: make the columns narrow so the cells are square, and use conditional formatting to colour the symbols. A title, a legend and notes are fine anywhere on the sheet, as long as at least one empty row or column separates them from the plan. Walls are only built next to floor, so the outline does not have to be a rectangle.

**To get it into Unreal:**

1. In the spreadsheet, **Save As** and choose **CSV**.
2. Drag the `.csv` file into the Content Browser. It becomes a **Room Floor Plan** asset. (Other `.csv` files still import as data tables as usual.)
3. Drag that asset into the level. A Room Level built from the plan appears.

To change it, edit the spreadsheet and save the CSV again. Unreal notices and offers to re-import, and every level using the plan rebuilds. If the editor does not notice, right-click the asset and choose **Reimport**.

If there is a mistake in the plan, the import stops and names the cell, for example `Cell H7: 'Q' is not a floor plan symbol`.

A Room Level actor that is already in the level can be pointed at a plan with its **Floor Plan** setting. Clear the setting to go back to generated rooms.

The plan appears in the level the same way up as on the overhead map: the top row of the sheet is furthest along +X, and each row runs along +Y.

### Pickups, enemies and windows

- **Pickups:** on the Room Level actor, add entries to **Pickup Classes**. Entry 0 is used for every `P1` in the plan, entry 1 for every `P2`, and so on. They are created when the game starts, in the middle of their tile at floor level.
- **Enemies:** the same with **Enemy Classes** and `E1`, `E2`, ... They are created 100 units above the floor so a character does not start inside it.
- In the editor, yellow discs show where pickups will appear and orange posts show enemies. They are hidden when the game runs.
- Override **Pickup Spawned** or **Enemy Spawned** in a Blueprint child of Room Level Actor to set each one up as it is made. `Get Spawn Points` lists them all.
- **Windows:** **Window Bottom** and **Window Top** (under Rooms > Size) set the height of the opening. **Block Windows** puts something invisible in each opening so the player cannot climb out; untick it if you fill the windows yourself. `Get Windows` and `Get Window Transform` say where they are.

### Teleporters and more than one level

A `T2` cell puts a blue pad on that tile. When the player walks onto it, level 2 is built in place of the current one and the player is put on its `S` tile. Pickups, enemies and doors are made again for the new level.

The simplest way to set it up is by name:

1. Name the spreadsheets so they end in the level number: `level_1.csv`, `level_2.csv`, `level_3.csv`.
2. Drag them all into the same Content Browser folder.
3. Drag `level_1` into the level. Its `T2` cells now lead to `level_2`, and a `T1` in `level_2` leads back.

The name before the number can be anything (`Dungeon1`, `Dungeon2`), as long as the plans share it.

Other ways to say where a teleporter goes, on the Room Level actor:

- **Teleport Floor Plans:** entry 0 is where `T1` goes, entry 1 is `T2`, and so on. An entry here wins over the name. Use this if the game will be packaged, because plans found only by name are not included in a packaged game.
- **A map instead of a floor plan:** if there is no floor plan with the right name, a map (an Unreal level) with that name is opened instead.
- **Teleport Level Prefix** (advanced) sets the name to look for, for example `Stage` to find `Stage2`.

To change how the pad looks, make a Blueprint child of **Room Teleporter** and choose it as **Teleporter Class** (advanced). Blueprint nodes: `Teleport To Level`, `Go To Floor Plan`, `Move Players To Start`, and the **Teleported** event.

### Floors and stairs

A plan can have floors above the ground floor, drawn one under the other on the same sheet.

- **A `FLOOR` row** (or `FLOOR 2`, `FLOOR 3`) on a row of its own starts the next floor up. Draw each floor in the same columns as the ground floor: the floors are laid on top of each other cell for cell.
- **Stairs** are a run of arrows on the lower floor, pointing uphill: `>` climbs along +Y (right on the sheet), `<` along -Y, `^` along +X (up the sheet), `v` along -X. Runs side by side make one wider flight. The cells above a flight are cut out of the next floor, and that floor needs floor in the cell just past the top arrow.
- **How long:** stairs steeper than 44 degrees cannot be walked up, so with the default sizes a run needs at least 4 arrows. Floor Plan Problem says how many a short run needs.
- **A hole** is the letter `O` on an upper floor. On the ground floor it is plain floor.
- **One `S` and at most one `X`** in the whole level, on any floor. Doorways, windows, pickups and enemies are numbered through all the floors, ground floor first.
- **Checks:** Floor Plan Problem reports stairs that are too steep, stairs with nowhere to step on or off, and any part of the level that cannot be reached from the start. The level is built anyway. Arrows on the top floor, or in a plan with one floor, become plain floor.

Floors are Wall Height plus the floor's thickness apart (320 by default). Only the top floor has a roof; the others have lights under the floor above whether Roof is ticked or not.

The steps are for show. Under them is a hidden slope the player walks on, so **Step Height** changes only the look. **Stair Rails** and **Stair Rail Height** set the rails round each opening.

| For | Nodes |
| --- | --- |
| Floors | Get Num Floors, Get Floor Height, Get Floor At World Location, Get Floor Tile World Location, Get Doorway Floor, Get Spawn Point Floor |
| A floor's parts | Get Floor Parts, Get Upper Floor Parts |
| Layout (from Get Layout) | Get Num Floors, Get Floor, Get Stairs, Is Whole Level Reachable, Get Plan Warnings |

Each upper floor has its own wall, floor, step and rail components, named like `WallInstances_Floor2` and raised to that floor's height. They carry the tag `hide_above_in_playback`, which the Player Tracker plugin uses to hide the floors above the ghost in an overhead replay.

The overhead map shows the floor the player is on, with a *Floor 1 of 2* label and bars for the stairs (**Stairs Color**).

### Levels you build yourself

The start, goal, pickups, enemies and teleporters also work in a level you build by hand, with no floor plan and no Room Level. Two actors do it, both in the Place Actors panel:

- **Level Marker** stands for one letter. Put it on the floor and set its **Kind** (Start, End, Pickup, Enemy or Teleporter) and its **Number**. In the editor it shows its letters (`S`, `X`, `P1`, `E2`, `T3`) in the same colours as a floor plan.
- **Level Setup** is placed once per level. It has the same **Pickup Classes** and **Enemy Classes** lists as a Room Level: entry 0 is `P1` / `E1`, entry 1 is `P2` / `E2`.

When the game starts:

| Marker | What happens |
| --- | --- |
| Start (`S`) | The player is put here, facing the way the marker faces, and given a walking character if they are not one already |
| End (`X`) | Walking onto it fires **Goal Reached** on the Level Setup, and **On Goal Reached** on the marker |
| Pickup (`P1`...) | The class from Pickup Classes is made on the marker |
| Enemy (`E1`...) | The class from Enemy Classes is made 100 units above the marker, facing its way |
| Teleporter (`T2`...) | A teleporter pad that opens the map with that number: in `Level_1`, `T2` opens `Level_2` |

Good to know:

- A marker's own **Actor Class** wins over the lists, for a one-off.
- If you forget the Level Setup, one with default settings is made when the game starts, so the start, goal and teleporters still work. Pickups and enemies then need the marker's own Actor Class.
- Name your maps so they end in the level number (`Level_1`, `Level_2`), or set **Teleport Level Prefix** on the Level Setup.
- You can also place a **Room Teleporter** directly, without a marker.
- The start and goal markers show in the game; untick **Show Start And Goal In Game** to hide them. The other markers are only ever seen in the editor.
- The overhead map needs a Maze or a Room Level, so it is not shown in a hand-built level.

Blueprint nodes on Level Setup: `Get Markers`, `Spawn Pickups And Enemies`, `Get Spawned Pickups And Enemies`, `Get Player Start Transform`, `Move Players To Start`, `Teleport To Level`, and the events **Pickup Spawned**, **Enemy Spawned** and **Goal Reached**.

### Other ways to load a plan

- **From a file without importing:** under **Rooms > Floor Plan**, choose a `.csv` or `.txt` file with the `...` button next to **Floor Plan File** and press **Load Floor Plan File**. The contents are copied into **Floor Plan Text** and saved with the level.
- **By pasting:** copy the cells in the spreadsheet, paste them into **Floor Plan Text**, and tick **Use Floor Plan**.
- **Plain text:** a `.txt` file with one character per tile also works, using the same symbols apart from pickups and enemies (`E` on its own also means the goal).
- **Export Floor Plan File** writes the current level out as a `.csv` (to `Saved/Rooms` in the project if no file is chosen), which is a quick way to get a generated level into a spreadsheet to edit.
- From Blueprints: `Load Floor Plan`, `Build From Floor Plan Text` and `Export Floor Plan`.

**Floor Plan Problem** on the actor says what is wrong whenever a plan cannot be used.

### Nodes

| For | Nodes |
| --- | --- |
| Building | Generate Level, Randomize Seed, Set Layout, Get Layout |
| Finding places | Get Player Start Transform, Get Tile World Location, Get Tile At World Location, Get Room World Location, Get Room At World Location |
| Doors | Get Doorways, Get Num Doorways, Get Doorway Transform, Get Doorway Size, Spawn Doors, Get Spawned Doors |
| Windows | Get Windows, Get Window Transform |
| Pickups and enemies | Get Spawn Points, Get Spawn Point World Location, Spawn Pickups And Enemies, Get Spawned Pickups And Enemies |
| Layout (from Get Layout) | Get Rooms, Get Tile, Is Walkable, Is Wall, Find Path, Is Fully Connected, To Floor Plan Text, To Floor Plan Csv |
| Teleport | Teleport To Level, Go To Floor Plan, Move Players To Start, Get Teleport Level Name, Find Teleport Floor Plan, Open Map Named |
| Events | Level Generated, Door Spawned, Pickup Spawned, Enemy Spawned, Teleported |

### Write your own generator in Blueprints

1. Create a Blueprint Class with **Room Layout Generator** as the parent.
2. Override **Generate**. On the Layout pin use `Initialize` (the size of the area, in tiles), `Add Room` and `Connect Rooms`.
3. Take every random number from the **Random** pin, so the same seed always gives the same level.
4. Pick your class as the **Generator** on a Room Level actor.

`Add Room` refuses a room that is too close to another room or to the edge, and returns -1. Leave its Clearance at Corridor Width + 2 or more, so there is space for a wall, a corridor and another wall between rooms. `Connect Rooms` then always finds a way.

Suggested content layout, already created in this project: `Content/Rooms`.

## Hunters

The Hunter plugin (`Plugins/Hunter`) makes enemies that sense the player and find their way to them. The two plugins do not depend on each other; they share two names only:

- A Room Level or Maze that builds new walls calls **Tell Hunters Level Changed**, which asks the Hunter plugin's grid to look at the level again. Call it yourself after moving walls from a Blueprint. Without the Hunter plugin it does nothing and returns false.
- A **Maze Door** has a **HunterCanPass** function that hunters call when one is in their way (see [the ready-made door](#lock-and-key)).

## Save, load and bake

- **Export To File** / **Load From File** on the Maze actor write and read a small JSON file. A plain name such as `MyMaze` goes to `Saved/Mazes/MyMaze.json` in the project. The file can be edited by hand; the key is written inside it.
- **Bake To Level** (button on the Maze actor) or `Tools > Maze > Import Maze as Level...` creates a new level made of ordinary Static Mesh actors, with a Player Start, an exit marker tagged `MazeExit`, start and end beacons (Maze Marker actors), lighting, and the map data. Walls can then be moved or deleted one at a time.

A maze loaded from a file into a Maze actor is not saved with the level. Bake it if you want to keep it.

The Room Level actor has a **Bake To Level** button too. Its level has one Static Mesh actor per wall, floor and roof piece, a **Room Doorway Marker** in every doorway (tagged `Doorway`, with the opening's width, height and depth), the doors from Door Class if one is set, the pickups and enemies (or a Target Point tagged `Pickup1`, `Enemy2` and so on where no class is set), a Room Teleporter on each `T` tile that opens the map with its number, a Player Start, an exit marker tagged `MazeExit`, and lighting. Every floor is baked, with the stairs between them: the pieces of upper floors are named `F2_Wall_0`, `F3_Floor_1` and so on, and the stairs are in the `Rooms/Stairs` folder (steps to look at, and hidden blockers to walk on).

## Coordinates

A cell is `(X, Y)`. Cell `(0, 0)` is centred on the Maze actor and the maze grows along +X and +Y. North is +Y, East is +X. The top of the floor is at the actor's height.

## For teachers: handing out a packaged copy

Students without a compiler need a packaged copy. From a machine that has the engine and a compiler:

```bash
"/Users/Shared/Epic Games/UE_5.9/Engine/Build/BatchFiles/RunUAT.sh" BuildPlugin -Plugin="<path>/MazeGenerator/MazeGenerator.uplugin" -Package="<output folder>/MazeGenerator" -TargetPlatforms=Mac
```

On Windows use `RunUAT.bat` and `-TargetPlatforms=Win64`. A packaged copy only works on the platform it was built on, so Windows students need a copy packaged on Windows.

## Tests

`Tools > Session Frontend > Automation`, filter on `Maze` (the room level tests are under `Maze.Rooms`), or from a terminal:

```bash
UnrealEditor-Cmd <project>.uproject -ExecCmds="Automation RunTests Maze;Quit" -testexit="Automation Test Queue Empty" -nullrhi -unattended
```
