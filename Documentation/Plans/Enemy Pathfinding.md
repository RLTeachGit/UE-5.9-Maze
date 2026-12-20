# Plan: enemies that find their way with A*

Status: **planned, not started.** Noted on 2026-12-20. To be picked up after the floors and stairs work is finished.

## Where things stand

- Enemies (`AMazeEnemy`) do not move. They stand where the floor plan puts them (`E1`, `E2`, ...) and react when touched or hit.
- They are already Characters, so they can walk, are blocked by walls, and can climb the stairs' hidden slope.
- The level is already a grid: every tile is known to be floor, wall, door, stairs or hole. A route can be found on the floor plan itself, with no Unreal navigation mesh.
- `URoomLayout::FindPath` already returns the shortest walkable route between two tiles on one floor. It is a breadth-first search, which on a grid where every step costs the same gives the same route A* would.
- `URoomLayout::IsWholeLevelReachable` already walks the whole level across floors: stairs join the top of a flight to its landing, and a hole is a one-way drop.

## What to build

1. **Routes across floors.** A route finder that works on (floor, tile), reusing the links `IsWholeLevelReachable` uses: stairs both ways, holes downwards only.
2. **Real A\*.** A* with a distance-to-target estimate, and a cost for each step (stairs a little dearer, for example). Mainly worth doing because it is the teaching point.
3. **Doors.** The route finder asks the door whether it can be passed, in keeping with the "the object tells you" design. A locked door blocks; an open one does not.
4. **A mover on the enemy.** A component, working name **Maze Chaser**, that asks for a route to the player every half second or so and walks tile to tile along it. Settings: speed, sight range, whether it gives up.
5. **Smoothing.** Cut corners where there is a clear line, so the enemy does not walk from tile centre to tile centre like a robot.

## Design choices

- **A component, not built in.** Students add Maze Chaser to an enemy, like the door mover: the enemy *has a* way of moving. Enemies without it stay as they are.
- **No navigation mesh.** Levels are built at runtime from the plan, and the grid is all that is needed.
- **Platform-agnostic,** as with the rest of the plugin.

## To decide before starting

- When does an enemy chase: always, within a range, or only once it has seen the player?
- Should students see the route, drawn on the map or as a line in the world? It makes A* visible, which is good for teaching.
- Does a locked door block an enemy for good, or can some enemies open doors?
- What does an enemy do when there is no route: wait, or go back to where it started?

## Done looks like

- An enemy with the component follows the player through rooms, doorways and corridors, up and down stairs, and stops at a locked door.
- Tests for the route finder (same floor, across floors, through a hole, blocked by a door, no route) and for the component walking a route.
- The guide, README and class design explain the component and why it is one.
