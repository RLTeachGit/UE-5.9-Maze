# Hunter

Enemies that notice the player with senses such as sight and hearing, and find their way to them with A*, each in its own way. Works in any level, with no navigation mesh. Made for Blueprints.

This plugin is being built in stages (see `Documentation/Plans/Enemy Pathfinding.md` in the project). **So far: the grid, A\* routes on it, senses, and the hunters themselves.** Next: Maze Generator's doors and levels working with it, examples and the guide.

It does not depend on any other plugin in this project, and none depends on it.

## The grid

Before a hunter can find its way it needs to know where a character can walk. The **Hunter Grid** works that out by itself, by looking at the level the way a character would:

- It traces down through each square of a grid (50 units by default) and finds every surface there that a character could stand on, with room overhead and ground under the whole of its feet. A square can have more than one: upstairs and downstairs.
- It joins each place to the ones round it that a character could reach: level ground, a small step, a slope gentle enough to walk (so stairs work), or a drop off a ledge or through a hole, which only goes one way.
- It looks at the level a piece at a time, the first time something asks about that piece, so there is nothing to place in the level.

Characters are never part of the grid, and neither is anything with the tag `hunter_ignore` or a function called `HunterCanPass` (doors that open, which decide for themselves whether a hunter may pass).

### Trying it

While playing, press **/** to open the console (or **F6**; on a Mac, **fn+F6**) and type:

| Command | What it does |
|---|---|
| `Hunter.ShowGrid` | Draw the grid round the player for 10 seconds: a dot where a hunter can stand, grey lines where it can walk, orange arrows where it can drop. |
| `Hunter.ShowGrid 1500 30` | The same, 1500 units round the player, for 30 seconds. |
| `Hunter.ShowPath` | Plan a route from the player to where the player is looking, and draw it, with a purple dot on every cell A* looked at. The Output Log says how long it is and how many cells were looked at. |
| `Hunter.ShowPath 1 7` | The same with Route Variety 1 and seed 7. Try other seeds to see other routes. |
| `Hunter.Rebuild` | Make the grid look at the level again. |

### Nodes

| Node | What it does |
|---|---|
| Get Hunter Grid | The grid in this world. |
| Rebuild Hunter Grid | Look at the level again. Call it after building or knocking down walls. |
| Show Hunter Grid | Draw the grid round a place for a while. Development builds only. |
| Find Cell | The place on the grid for a point in the world, on the right floor. |
| Get Cell Location, Is Cell Valid, Get Links, Get Cells Near | Questions about the grid, for your own route finding. |
| Set Settings | Different grid settings in this world. |
| Find Hunter Path | Plan a route with A*, with a hunter's route settings. |
| Show Hunter Path | Draw a route, and the cells A* looked at. |
| Claim Route, Release Route | Say which route a hunter is taking, for Flanking. |
| Report Noise | Make a noise for hunters to hear. |
| Ask Hunter Can Pass | Ask something whether a hunter may pass it. |
| Block Column For | Keep one hunter's routes out of a square for a while. |

## Routes: A*, and how hunters differ

**Find Hunter Path** plans a route from one place to another with A*. A* looks next at whichever cell seems most promising: the cost to get there so far, plus the straight-line distance still to go. Because that distance is never more than the real cost, the first route it finds to the goal is the cheapest. If the goal cannot be reached, the route goes to the nearest place to it that was found.

What makes one hunter's route differ from another's is only what each step costs it, and how long it is willing to look. The settings, in **Hunter Route Settings**:

| Setting | Default | What it does |
|---|---|---|
| Planning Budget | 0 (no limit) | How many cells A* may look at before it gives up and heads for the nearest place it found. Small makes a dim hunter that gets stuck behind walls. |
| Greed | 1 | How much it trusts the straight line. 1 always finds the shortest route; higher plans faster but may take a longer way. |
| Route Variety | 0 | How much its own taste changes its route, 0 to 1. Each hunter finds some parts of the level dearer than others, so hunters take different ways to the same place. |
| Variety Seed | 0 | Picks the taste. Give each hunter its own. |
| Wall Liking | 0 | Above 0 creeps along walls; below 0 keeps to the middle of rooms. |
| Flanking | 0 | How much it avoids routes other hunters have claimed, so a group comes from different sides. |
| Climb Cost / Drop Cost | 1.2 / 1.5 | How much dearer stairs and slopes, and drops, are than level floor. |
| Can Drop | on | Whether it may drop off ledges and through holes at all. |

A route is a **Hunter Path**: its cells and points, whether it reaches the goal, its cost, and how many cells A* looked at. Tick **Record Search** to keep every cell looked at, and **Show Hunter Path** draws them as purple dots, so you can watch A* spread out from the start.

For Flanking, each hunter says which route it is taking with **Claim Route** on the grid, and **Release Route** when it stops. The others then find the squares on and beside that route dearer.

The A* code itself is in `Source/Hunter/Private/HunterPathFinder.cpp`, written to be read.

## Senses

**Hunter Senses** is a component. Add it to anything that should notice things: an enemy, a guard, a camera, a turret. It sees, hears and feels, and says what it noticed with events. It does not move or attack; that is for whatever it is on.

What it notices: characters controlled by players, actors tagged `hunt_target`, and actors with a **Hunter Target** component. Change this with **Sense Players** and **Target Tags**.

| Sense | Settings | How it works |
|---|---|---|
| Sight | Can See, Sight Range (1500), Sight Angle (120), Time To Notice (0.4 s), Needs Line Of Sight | A target in the cone and not behind a wall slowly becomes noticed: faster close up, slower far away or hard to see. Out of view for a moment, it is lost. |
| Hearing | Can Hear, Hearing Range (1500), Wall Muffling (0.6) | A noise of loudness 1 is heard up to Hearing Range away, louder ones further. Walls in the way cut the range. |
| Touch | Can Feel, Touch Range (120) | A target this close is noticed at once, even from behind. |

Events: **On Target Seen**, **On Target Lost** (with where it was last seen), **On Noise Heard**, **On Touched**.
Questions: **Is Seeing**, **Get Seen Targets**, **Get Awareness** (0 to 1), **Get Last Known Location** (seen or heard, and how long ago), **Get Last Noise Heard**.

Tick **Show Senses** to draw the sight cone, the hearing and touch rings, a line to each target being noticed (yellow) or seen (green), and a ball where each noise was heard. Tick **Print Senses** to have it say what it notices on screen: "Guard can see Player", "Guard heard Footsteps".

### Noises: told, not asked

A hunter does not go looking for noises. Whatever makes a noise reports it with **Report Noise** (location, loudness, a description, and who made it), and every Hunter Senses decides for itself whether it heard. A door does not need to know about guards, and guards do not need to know about doors.

### Hunter Target

Put a **Hunter Target** on the player, or anything else to be hunted. It tells hunters about its owner:

| Setting | Default | What it does |
|---|---|---|
| Hunted | on | Hunters treat the owner as a target. Off for just the noises. |
| Visibility | 1 | How easy to see, 0 to 1. Lower it when crouching, in the dark or under a cloak; hunters see less far and notice more slowly. |
| Footsteps | on | Moving faster than Quiet Speed (300) makes footstep noises, louder when faster. Slower is sneaking, and silent. |
| Landing Loudness | 1.5 | The thump of landing after a jump or fall. |

**Make Noise** reports a noise where the owner is: a cough, a dropped weapon, a shout.

## Making a hunter

1. Open your enemy Blueprint (a child of Maze Enemy, or any Character).
2. **Add** a **Hunter Senses** and a **Hunter Seeker**.
3. On the Hunter Seeker, set **Profile** to **HP_Dim**, **HP_Average** or **HP_Cunning** (in the plugin's `Profiles` folder: tick **Show Plugin Content** in the Content Browser's settings to see it).
4. Tick **Show Thought** to see what it is thinking.

That is all: it now stands about, chases the player when it sees them, searches when it loses them, goes to look when it hears something, and goes home when it gives up. A Maze Enemy attacks by itself when it touches the player.

### What it does

| State | When | Thinking |
|---|---|---|
| Idle, Wandering, Patrolling | Nothing to hunt. **When Idle** says which: stand, wander within Wander Radius of home, or go round its **Patrol Points**. | "Nothing to do." |
| Chasing | It saw a target (after its Reaction Time), or it was touched. | "What was that?", "I can see you!", "Got you!" |
| Chasing, out of sight | It lost sight, but still remembers. Goes to where it last saw or heard it. | "You were here a moment ago..." |
| Investigating | It heard a noise, or was sent with Go To. | "I heard footsteps over there." |
| Searching | At the place, nothing there. Goes from place to place within Search Radius for Search Time. | "Where are you hiding?" |
| Giving Up | Search Time is over, or its Memory ran out, or it has no memory at all. | "Never mind." |
| Going Home | After giving up, if Go Home After is ticked. | "Back to where I was." |

### Shoving

A hunter can never trap the player in a corner. A chasing hunter that has caught its target stands still rather than pressing into it, and a player who walks into a hunter shoves it out of the way: it is pushed aside, out of the way the player is going, and staggers for a moment ("Oof!") before carrying on. On the Hunter Seeker: **Can Be Shoved**, **Shove Strength** (700) and **Stagger Time** (0.6 s), and the event **On Shoved**.

### Profiles: how clever

A **Hunter Profile** is an asset holding a hunter's "intelligence", so many hunters can share it. Duplicate a ready-made one to make your own.

| | Dim | Average | Cunning |
|---|---|---|---|
| Route | wanders off the best way, plans 150 cells, greedy | plans 1500 cells, some variety | plans the whole level, flanks its friends |
| Reacts | after 1 s | after 0.3 s | after 0.1 s |
| Remembers | nothing: out of sight, out of mind | 5 s, searches 5 s | 20 s, searches 15 s over a wide area |
| Sees and hears | 1000 and 800, narrow | 1500 and 1500 | 2000 and 2200, wide |
| Speed (walk, chase) | 200, 380 | 250, 450 | 300, 520 |

The settings, in the profile or (with no profile) on the seeker itself:

- **Route**: the A\* settings described above.
- **Behaviour**: Reaction Time, Think Every (seconds between new plans while the target moves), Memory, Search Radius, Search Time, Investigate Noises, Go Home After, Can Open Doors, Walk Speed, Chase Speed.
- **Set Senses**: also set the hunter's Sight Range, Sight Angle, Time To Notice and Hearing Range.

Hunters sharing a profile still go different ways: each one with a Variety Seed of 0 picks its own.

### Thinking out loud

On the Hunter Seeker, each on its own:

- **Show Thought**: what it is thinking, above its head, coloured by state (red chasing, yellow investigating, orange searching, grey giving up, blue going home).
- **Show Route**: the route it is following.
- **Show Search**: the cells A\* looked at for its last plan.
- **Print Thoughts**: every change of mind on the screen and in the Output Log.
- On Hunter Senses, **Show Senses** and **Print Senses**.

For your own display: **Get State**, **Get Thought**, and the events **On State Changed**, **On Thought Changed**, **On Caught** and **On Shoved**.

Orders from your Blueprints: **Go To**, **Chase**, **Give Up**, **Set Thought**, **Apply Profile**.

### Doors

A hunter walks into a closed door like anything else. If it gets stuck, it asks the thing in its way whether it may pass, by calling its function **HunterCanPass**, if it has one: a door Blueprint can have a function of that name, with an Actor input and a Boolean output, that opens the door and returns true, or returns false when it is locked. A hunter told no, or stuck on something with no such function, keeps out of that square for 15 seconds and finds another way. The grid ignores anything with a HunterCanPass function, so doorways stay on the map. **Ask Hunter Can Pass** asks from your own Blueprints.

Maze Generator's **Maze Door** already answers: locked, it says no; unlocked, it opens away from the hunter and says yes. A hunter that asked and is still stuck (say, on the open door's leaf) asks again only after 6 seconds, and finds another way meanwhile. A route that stops short of where the hunter is going is planned again every couple of seconds, so a door unlocked later is found.

### When the level changes

The grid is built a piece at a time as routes reach it, from the walls as they are. If walls move, call **Rebuild Hunter Grid**. Maze Generator's Room Level and Maze actors do this themselves whenever they build, through its **Tell Hunters Level Changed** node, which finds this plugin's `HunterGrid` subsystem by name and calls its `Rebuild` function. That is all the two plugins share.

### Settings

**Project Settings > Plugins > Hunter**:

| Setting | Default | What it does |
|---|---|---|
| Cell Size | 50 | How big each square is. Smaller is more exact and slower. |
| Origin | 0, 0 | Where the middle of square (0, 0) is. Move it to line the grid up with a level if routes miss narrow gaps. |
| Clearance | 22 | How far a route keeps from walls. |
| Agent Height | 176 | Places with a lower ceiling than this are left out. |
| Max Step Height / Max Slope | 45 / 44 | The biggest step and steepest slope a hunter walks up, like the same settings on a Character. |
| Max Drop | 500 | The furthest a hunter drops, off a ledge or through a hole. 0 for never. |
| Top Height / Bottom Height | 5000 / -2000 | The heights the grid looks between. |
| Ignore Tag | hunter_ignore | Things with this tag are left out. |

## Tests

`Tools > Session Frontend > Automation`, filter on `Hunter`.

## Licence

MIT. See the LICENSE file in the project root.
