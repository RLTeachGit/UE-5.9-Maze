# Plan: diagonal walls from the spreadsheet

**Status: parked.** Written 19 December 2026. Nothing here is built. This note records the design that was discussed so it can be picked up later.

## Goal

Let a designer type diagonal walls into the floor plan spreadsheet, the same way they type `#` for a straight wall, and have the Room Level build them.

## Options considered

| Option | What it is | Verdict |
|---|---|---|
| 1. Diagonal wall through a cell | Two new letters, one per slope. The wall runs corner to corner across the cell. A staircase of them makes one long diagonal wall. | **Chosen.** No new mesh, fits the existing letters. |
| 2. Filled corner triangles | Four letters, one per corner, each filling half the cell with solid wall. Gives chamfered corners that also suit full-thickness walls. | Later, if wanted. Needs a wedge mesh shipped with the plugin. |
| 3. Any angle | A marker placed by hand in the level. | Out of scope. A grid of cells cannot describe it. |

## Step 1: diagonal walls

How it would work:

- The level already builds walls as stretched instances of the engine cube, and thin walls are boxes placed inside a tile. A diagonal is the same box turned 45° and about 1.4 tiles long.
- Floor and roof carry on under the cell, as they do for thin walls.

Things to settle when building:

- **Letters.** `/` and `\` read best. Excel on Windows is believed to treat a bare `/` as a menu key (not checked), so each slope also gets a plain-letter alias. The aliases are not chosen yet.
- **Joining to straight walls.** Thin straight walls run through the middle of their cells; a diagonal ends at the cell's corners. Where a diagonal meets a `#` cell it must be extended to that cell's centre, or there is a gap.
- **Thick walls.** When Wall Thickness equals the tile size a diagonal makes little sense, so diagonals are drawn at a thin default in that case.
- **What the cell counts as.** Wall, for room detection, spawning and the overhead map. Nothing spawns in it. The map draws a slanted line.
- **Docs and tests.** Letter table in the guide, README and spreadsheet colour key. Tests for parsing and for the wall boxes, including one that checks no gap is left at a join.

## Collision

- A diagonal wall is one more cube instance in the wall component, so it carries the cube's own box collision, turned 45°. Nothing extra to set up.
- Players slide along it as with a straight wall. Missiles stop on it because they block on static world geometry.
- Baking copies the instances, so collision goes with them.

Care needed:

1. **Acute corners.** Where a diagonal meets a straight wall there is a 45° wedge of floor the capsule cannot reach into. Treating the diagonal cell as wall for spawning keeps pickups out of it.
2. **Gaps at joins.** See "Joining to straight walls" above. A gap would let a player or missile through.
3. **Enemy pathfinding.** If a nav mesh is added later, it must be rebuilt after the level generates. Already true for straight walls.

Still to check in game at the same time: a missile stopping on a wall, straight or diagonal.

## Step 2: diagonal doors and windows

Do this only after step 1 is proven in game. It is roughly as much work again, because doorways touch the layout, the level, baking, the map and the lock classes.

- **Letters.** `D` and `W` cannot say which way the wall slopes, so the cell holds two characters, as `P1` and `E2` already do: `D/`, `D\`, `W/`, `W\`, plus the aliases.
- **Description.** A doorway (`FRoomDoorway`) stores "you walk through along X, or along Y". Replace that with a facing angle so it can be 0°, 90°, 45° or 135°. Keep the old flag readable for existing Blueprints.
- **Opening.** The gap is about 1.4 tiles wide. Sill, top piece and window blocker are the same boxes as now, turned 45° and made that long.
- **Doors and locks.** The Door Class is spawned turned 45°. A door made for a 1-tile gap would leave a slit each side, so stretch it by default, with a setting to turn that off.
- **Rooms it joins.** Look at the two cells either side of the slope, not left/right or up/down.

Limits to keep at first:

- One cell per diagonal opening (a two-cell one would be 2.8 tiles wide).
- The doorway marker used by baked levels needs the angle too.
- The overhead map draws diagonal doors and windows as a slanted coloured line.

## Where the code is

- Letters and layout: `Plugins/MazeGenerator/Source/MazeGenerator/Private/Rooms/RoomLayout.cpp` (`ParsePlanCell`, `GetThinWallBoxes`) and `Public/Rooms/RoomTypes.h` (`ERoomTile`, `FRoomDoorway`).
- Building: `Private/Rooms/RoomLevelActor.cpp` (wall, window and blocker instances).
- Baking: `MazeGeneratorEditor/Private/MazeGeneratorEditorModule.cpp` and `RoomDoorwayMarker`.
- Map: `MazeMapWidget`.
