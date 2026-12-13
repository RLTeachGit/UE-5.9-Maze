# Maze Generator

A UE 5.9 plugin that builds grid mazes you can use from Blueprints: a drop-in Maze actor, three generation algorithms (plus your own, written in Blueprints), step-by-step replay, a walking player, an overhead map, maze file export/import, and baking a maze into a level.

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
| Maze \| Player | Player Character Class | Use your own character Blueprint instead |
| Maze \| Map | Show Map | Put the overhead map on screen when the game starts |
| Maze \| Map | Map Cells Visible | 0 shows the whole maze; a number zooms in around the player |
| Maze \| Markers | Show Start And End Markers | A coloured pad and tall beacon in the start cell (green) and end cell (red) |
| Maze \| Markers | Start Marker Color, End Marker Color, Marker Beacon Height | Colours, and how tall the beacons are (0 leaves just the pads) |
| Maze \| Debug | Show Solution Path | Draw the shortest route from start to end |

## The overhead map

The map shows the walls, the player (an arrow), the start cell (green **S**) and the end cell (red **E**).

**Mark your own objects:** select any actor, find `Tags` in the `Actor` section of the Details panel, and add the tag `show_on_map`. It appears on the map as a yellow square and follows the actor as it moves.

**Add the map yourself:** untick `Show Map` on the Maze actor, then either

- call **Add Maze Map To Viewport** from `Event BeginPlay`, or
- use **Create Widget** with the class `Maze Map Widget`, set its options, then **Add to Viewport**.

**Restyle it:** create a Widget Blueprint with `Maze Map Widget` as its parent class, change the colours and sizes in its Class Defaults, and choose it as the `Map Widget Class` on the Maze actor.

**Try it without any Blueprint:** press the backtick key in game and type `Maze.ShowMap`.

## The player

`Maze Character` is a first-person character with a capsule collider. Controls work without any setup: WASD or arrow keys to move, mouse to look, Space to jump, or a gamepad's two sticks.

You can also set `Maze Game Mode` as the `GameMode Override` in World Settings, which uses the same character.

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
2. Add a Static Mesh component for the door. Leave its collision blocking so it stops the player.
3. In the Event Graph, right-click and add **Event Unlocked**. From it, rotate the door mesh (a Timeline driving Set Relative Rotation gives a smooth swing).
4. Optional: add **Event Unlock Failed** and show a "you need the key" message. `Reason` says whether it was the wrong key, already open, or not this lock's turn.
5. In `Content/LockAndKey/Keys`, create a Blueprint Class with parent **Maze Key**, name it `BP_Key`, and add a mesh. Turn the mesh's collision off: the built-in Collider does the touching.
6. Place both in the level and give them the same **Key ID** (for example `Red`). Play: walk into the key, then into the door.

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

## Save, load and bake

- **Export To File** / **Load From File** on the Maze actor write and read a small JSON file. A plain name such as `MyMaze` goes to `Saved/Mazes/MyMaze.json` in the project. The file can be edited by hand; the key is written inside it.
- **Bake To Level** (button on the Maze actor) or `Tools > Maze > Import Maze as Level...` creates a new level made of ordinary Static Mesh actors, with a Player Start, an exit marker tagged `MazeExit`, start and end beacons (Maze Marker actors), lighting, and the map data. Walls can then be moved or deleted one at a time.

A maze loaded from a file into a Maze actor is not saved with the level. Bake it if you want to keep it.

## Coordinates

A cell is `(X, Y)`. Cell `(0, 0)` is centred on the Maze actor and the maze grows along +X and +Y. North is +Y, East is +X. The top of the floor is at the actor's height.

## For teachers: handing out a packaged copy

Students without a compiler need a packaged copy. From a machine that has the engine and a compiler:

```bash
"/Users/Shared/Epic Games/UE_5.9/Engine/Build/BatchFiles/RunUAT.sh" BuildPlugin -Plugin="<path>/MazeGenerator/MazeGenerator.uplugin" -Package="<output folder>/MazeGenerator" -TargetPlatforms=Mac
```

On Windows use `RunUAT.bat` and `-TargetPlatforms=Win64`. A packaged copy only works on the platform it was built on, so Windows students need a copy packaged on Windows.

## Tests

`Tools > Session Frontend > Automation`, filter on `Maze`, or from a terminal:

```bash
UnrealEditor-Cmd <project>.uproject -ExecCmds="Automation RunTests Maze;Quit" -testexit="Automation Test Queue Empty" -nullrhi -unattended
```
