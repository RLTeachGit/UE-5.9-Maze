# Plan: hunters that sense and find their way with A*

Status: **all five stages built** (the grid, A* with the four kinds of variety, senses, the seeker with profiles and thoughts, and stage 5: Room Levels and Mazes tell hunters when walls change, Maze Doors answer HunterCanPass, a guide part and the class design), 2026-12-20.

## What we are building

Enemies (or anything else) that **notice** a target with senses such as sight and hearing, then **find their way** to it with A*, each in its own way: a dim one and a cunning one should not walk the same route or give up at the same time. Students set it all up from Blueprints, and can turn on a display of what each one is "thinking".

## Decided

| Question | Choice |
|---|---|
| Where it lives | A **new self-contained plugin**, working name **Hunter**, like Player Tracker. It does not depend on Maze Generator and Maze Generator does not depend on it. |
| Which levels | **Any level**: Room Levels, Maze actors and levels built by hand. The plugin makes its own grid by probing the level, so it needs nothing from the level. |
| Senses | **Our own**, not Unreal's AI Perception: sight, hearing and touch, simple enough to read and to draw. |
| Shape | **Components** that go on any Character, Maze Enemy included: an enemy *has* senses and *has* a way of hunting. No new base class. |
| Variety | All four: **route personality**, **memory**, **planning limit** and **flanking**, with ready-made profiles. |
| Thinking out loud | Debug output the student turns on as they choose, saying what each hunter is thinking. |

## The classes

| Class | Kind | Its one job |
|---|---|---|
| **Hunter Grid** | World subsystem | Knows where a character can walk. Builds a grid of walkable cells by probing the level, a piece at a time as it is needed. |
| **Hunter Path Finder** | Plain object, used by the grid | A*: finds a route through the grid for one hunter, with that hunter's costs and limits. |
| **Hunter Senses** | Actor component | Notices targets: sees them, hears noises, feels touches. Says so with events. Knows nothing about moving. |
| **Hunter Seeker** | Actor component | Decides what to do and walks there: chase, investigate a noise, search, give up, go home. Listens to Hunter Senses on the same actor if there is one. |
| **Hunter Profile** | Data asset | A hunter's "intelligence": the numbers below. Dim, Average and Cunning come ready-made; students make their own. |
| **Hunter Target** | Actor component | Goes on what is hunted: says how visible it is, makes footstep and landing noises, and a noise of your own from a Blueprint. (Called Hunter Noise Maker in the first plan.) |
| **Hunter Library** | Blueprint function library | Report Noise, Find Hunter Path, Rebuild Hunter Grid, and the debug switches. |

### How they talk (the teaching point)

- **The noise tells, the ear decides.** Whatever makes a noise calls *Report Noise* with where and how loud. Each Hunter Senses decides for itself whether it heard it (distance, walls in between, its own hearing). The player does not need to know who is listening.
- **The target says how easy it is to see.** A target can carry a visibility (a cloak, darkness, crouching). Senses ask for it rather than knowing about cloaks.
- **Senses and moving are separate.** A turret can have Hunter Senses and no Hunter Seeker; a patrolling guard can have a Seeker told where to go and no senses. Put both on to get a hunter.
- **No plugin knows the other.** Maze Generator talks to Hunter only by agreed names, as it already does with Player Tracker: a Room Level asks the world to rebuild the hunter grid after it builds a new plan, and a Maze Door can answer "may a hunter pass?". Both are found by name, so either plugin works alone.

## The grid

- One cell per 100 units by default (the same as a Room Level tile), with **layers**, so a cell can have more than one floor above it.
- Built by tracing down each column to find surfaces you can stand on, then checking a character fits there.
- Neighbours are joined when you can step from one to the other: a small step up or down, a slope you can walk (so a Room Level's stairs work without being told about), and a **one-way drop** where you can fall to a lower surface (a hole).
- Things that move, such as doors, are not part of the grid. A hunter meets them as it walks (see Doors below).
- Built in pieces as routes reach them, so there is no volume to place. **Rebuild Hunter Grid** clears it after the level changes.
- A debug view draws the cells and their links, so students can see what the hunter thinks the level is.

## A* and the four kinds of intelligence

A* with a step cost and a distance-to-target estimate. All four kinds of variety are settings on Hunter Profile:

| Kind | Settings | Dim | Cunning |
|---|---|---|---|
| **Route personality** | *Route Variety*: each hunter adds its own fixed random cost to each cell, so two hunters take different routes to the same place. *Likes*: dearer or cheaper open floor, corridors, stairs. | high variety, wanders | low variety, direct |
| **Planning limit** | *Planning Budget*: how many cells A* may look at before it gives up and heads for the nearest point it found. *Greed*: how much it trusts the straight line (a weighted estimate). *Think Every*: seconds between new plans. *Reaction Time*. | small budget, gets stuck behind walls, slow to react | whole level, quick |
| **Memory** | *Memory*: seconds it remembers where it last saw or heard the target. *Search Radius* and *Search Time* around that spot. *Then*: go home, wander or stand. | forgets at once, goes home | goes to the last place seen, searches round it |
| **Flanking** | *Flanking*: extra cost for cells on other hunters' routes to the same target, so a group spreads out and comes from different sides. | none | strong |

Senses have their own numbers on Hunter Senses, which a profile can also set: sight range and cone, needs line of sight, hearing range and how much walls muffle, how long it takes to be sure it saw something.

## Thinking out loud

Each Hunter Seeker has a **state** and a **thought**:

- States: Idle, Wandering, Patrolling, Investigating (heard something), Chasing (can see the target), Searching (lost it), Giving Up, Going Home.
- A thought is a short sentence that changes with the state: *"I heard something over there"*, *"I can see you!"*, *"You were here a moment ago..."*, *"Never mind."*

What the student can turn on, each on its own:

- The thought floating above the hunter's head.
- The route it is following, drawn in the world.
- The cells A* looked at for its last plan, so A* can be watched at work.
- Its senses: the sight cone, the hearing range, a line to what it can see.
- Every change of mind written to the screen or the Output Log.

And for their own display: **Get State**, **Get Thought**, and a **Thought Changed** event to drive a speech bubble, a sound or an animation.

## Doors

A hunter walks into a closed door like anything else. When it is stopped by something, it asks that thing, by name, whether it may pass (a function called **HunterCanPass**). A Maze Door answers yes if it is open or unlocked and opens itself, no if it is locked. Anything without the function counts as blocking. A blocked hunter marks that way shut for a while and plans another route. *Can Open Doors* on the profile lets students make enemies that cannot.

## Stages

1. **Plugin and grid.** The Hunter plugin, the grid built by probing (steps, slopes, drops, layers), Rebuild Hunter Grid, the grid's debug view. Tests on small built-up worlds: a room, a wall, a doorway gap, stairs, a hole.
2. **A\*.** The path finder with costs, estimate, Planning Budget, Greed, Route Variety and Flanking; Find Hunter Path; drawing the route and the cells looked at. Tests: shortest route, two hunters' routes differ, budget runs out, no route, across floors.
3. **Senses.** Hunter Senses (sight, hearing, touch), Report Noise, Hunter Target (footsteps and visibility), events, debug drawing. Tests for each sense.
4. **Seeker.** States, memory, investigating, searching, giving up, idle behaviours, walking the route, doors, thoughts, and the Dim, Average and Cunning profiles. In-game checks with several hunters chasing one player in a Room Level with floors.
5. **Together and documented.** The Room Level and Maze Door conventions in Maze Generator; example hunter Blueprints and a level; the guide (a new part), README, plugin README, class design (with a diagram added to `LAYOUTS` in `design_pages.py`) and PDF.

## Still to decide, with my defaults

- **Name.** *Hunter* for the plugin and the class names (Hunter Senses, Hunter Seeker, ...). Easy to change before stage 1.
- **Who is a target.** By default every player-controlled character, plus anything with the tag `hunt_target`. A hunter can be given its own list of tags.
- **What an idle hunter does.** Stand still by default; Wander and Patrol (between actors you list) as options.
- **Movement.** The seeker walks its character with ordinary movement input, so it works with the Character's speed, stairs and falling; it gives the character an AI controller if it has none.

## Done looks like

- Three hunters with the Dim, Average and Cunning profiles, chasing one player through a Room Level with two floors, take visibly different routes, and behave differently when the player hides.
- The same hunters work in a Maze and in a level built by hand, with nothing added to the level.
- With thoughts turned on, a student can tell from the screen why each hunter is doing what it does.
- Tests for the grid, A*, each sense and the seeker's states; all existing tests still pass.
- The guide, READMEs and class design explain the components and why they are components.
