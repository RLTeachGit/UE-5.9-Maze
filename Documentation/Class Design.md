# Class design: how the plugins are put together, and why

This document is for anyone who wants to learn structured, object-oriented design from a working example. It goes through every class in the two plugins, shows how they fit together, and explains **why** each part is built the way it is.

You do not need to read C++ to follow it. Every class here is one you can see and use in the Unreal editor, and each idea is tied to something you can try in a Blueprint.

- [The ideas in one page](#the-ideas-in-one-page)
- [The big picture](#the-big-picture)
- [1. Mazes: data, rules and display kept apart](#1-mazes-data-rules-and-display-kept-apart)
- [2. Room levels: the same shape again](#2-room-levels-the-same-shape-again)
- [3. Levels you build by hand: one job, two front ends](#3-levels-you-build-by-hand-one-job-two-front-ends)
- [4. Pickups, locks and keys: inheritance and composition](#4-pickups-locks-and-keys-inheritance-and-composition)
- [5. Player, enemies and missiles: tell, don't ask](#5-player-enemies-and-missiles-tell-dont-ask)
- [6. The player's screen and settings](#6-the-players-screen-and-settings)
- [7. Player Tracker: a plugin that knows nothing about mazes](#7-player-tracker-a-plugin-that-knows-nothing-about-mazes)
- [8. How two plugins talk without knowing each other](#8-how-two-plugins-talk-without-knowing-each-other)
- [Every class at a glance](#every-class-at-a-glance)
- [Design rules to take away](#design-rules-to-take-away)

## The ideas in one page

The same handful of ideas appear again and again in the code. Once you can spot them here, you can use them in your own projects.

| Idea | In one sentence | Where to see it |
|---|---|---|
| **One class, one job** | A class should have a single reason to change. | Maze Grid holds the maze. Maze Algorithm carves it. Maze Actor shows it. |
| **Keep data apart from display** | The thing that knows the facts should not be the thing that draws them. | Maze Grid and Maze Actor. Room Layout and Room Level. A recording and its playback. |
| **Swap the rule, keep the rest** | Put a rule that might change behind a base class, so a new rule is a new child class. | Maze Algorithm, Room Layout Generator, Player Tracker Store. |
| **Tell, don't ask** | An object tells another what it is doing to it, instead of the other asking what kind of thing it is. | An enemy tells the player "take a hit of 300". The player never asks "what kind of enemy are you?" |
| **Is-a (inheritance)** | A child class is a special kind of its parent and can be used wherever the parent can. | A Maze Key is a Maze Pickup. A Lock Sequence is a Maze Lock. |
| **Has-a (composition)** | Give an object a part that does a job, instead of making it inherit that job. | A player has a Key Ring. |
| **Announce, don't call** | When something happens, announce it and let anyone interested listen. | Every "On ..." event: On Unlocked, On Picked Up, On Health Changed. |
| **Sensible defaults, overridable** | The base class does something reasonable, and a child changes only what it needs. | Defend returns the Defence setting unless you override it. |
| **Depend on little** | The less one part knows about another, the easier each is to change and reuse. | The Player Tracker has never heard of a maze. |

## The big picture

There are two plugins. **Maze Generator** builds levels and fills them. **Player Tracker** records a play session and replays it. Neither needs the other.

```mermaid
flowchart TB
    subgraph MG["Maze Generator plugin"]
        direction TB
        Maze["Mazes<br/>grid, algorithms, actor"]
        Rooms["Room levels<br/>floor plan, layout, actor"]
        Hand["Levels built by hand<br/>markers, level setup"]
        Things["Things in the level<br/>pickups, keys, locks,<br/>enemies, missiles, teleporters"]
        Player["The player<br/>character, game mode, settings"]
        Map["Overhead map"]
    end
    subgraph PT["Player Tracker plugin"]
        direction TB
        Rec["Recording<br/>tracker, samples, events"]
        Store["Storage<br/>store, file store"]
        Play["Playback<br/>ghost, trail, window"]
    end
    Maze --> Map
    Rooms --> Map
    Rooms --> Things
    Hand --> Things
    Things --> Player
    Rec --> Store
    Store --> Play
    Rec --> Play
    Play -. "a tag and a function name,<br/>nothing more" .-> Rooms
```

Read the arrows as "uses". Notice how few there are between the groups, and that only one dotted line joins the two plugins. That is deliberate: see [section 8](#8-how-two-plugins-talk-without-knowing-each-other).

## 1. Mazes: data, rules and display kept apart

A maze could have been one big class that stores the cells, carves the passages and builds the walls. Instead it is three, and each has one job.

```mermaid
classDiagram
    class MazeGrid {
        cells and walls
        Initialize()
        CarvePassage()
        GetWallSegments()
    }
    class MazeAlgorithm {
        <<base class>>
        Generate(Grid, Random)
    }
    class RecursiveBacktracker
    class Prim
    class Kruskal
    class MazeActor {
        Width, Height, Seed
        Algorithm
        GenerateMaze()
    }
    class MazeLibrary {
        <<function library>>
        save, load, measure
    }
    class MazeMarker {
        pad and beacon
    }
    MazeAlgorithm <|-- RecursiveBacktracker
    MazeAlgorithm <|-- Prim
    MazeAlgorithm <|-- Kruskal
    MazeActor o-- MazeGrid : has a
    MazeActor ..> MazeAlgorithm : uses one
    MazeAlgorithm ..> MazeGrid : carves
    MazeLibrary ..> MazeGrid : reads and writes
    MazeActor ..> MazeMarker : baked levels use
```

| Class | Its one job |
|---|---|
| **Maze Grid** | Knows the maze: a rectangle of cells and which walls are open. It holds no meshes and knows nothing about Unreal levels. |
| **Maze Algorithm** | Knows one way of carving a maze. It is given a grid and opens walls in it. |
| **Recursive Backtracker, Prim, Kruskal** | Three ready-made algorithms. Each is a child of Maze Algorithm. |
| **Maze Actor** | Shows a grid in the level: walls, floor, start and end markers. It owns a grid and picks an algorithm. |
| **Maze Library** | Helper nodes that work on a grid: save it, load it, measure it. |
| **Maze Marker** | A coloured pad and beacon, used when a maze is baked into a plain level. |

### Why it is built this way

**The grid is plain data, so everything else can share it.** The overhead map, the save file, the tests and the wall builder all read the same grid. None of them has to load a level to do it. If the grid lived inside the actor, the map could not draw a maze without an actor in the world.

**The algorithm is a swappable rule.** Maze Actor has a setting called **Algorithm**. It holds a *class*, not a fixed piece of code. The actor does not know or care which algorithm it has: it calls Generate and gets a carved grid back. This is why you can write your own algorithm as a Blueprint child of Maze Algorithm and it appears in the dropdown with no change to the actor.

> **Try it.** Make a Blueprint with Maze Algorithm as its parent, override Generate, and call Carve Passage a few times. Pick it on a Maze Actor. You have added a feature to the maze without touching the maze.

**The same seed always gives the same maze.** Every algorithm takes its random numbers from the one stream it is handed. That makes a maze repeatable, which makes it testable: a test can ask for seed 7 and know exactly what it should get.

## 2. Room levels: the same shape again

Room levels are built the same way as mazes. Seeing one design used twice is the best evidence that it is a pattern and not an accident.

```mermaid
classDiagram
    class RoomFloorPlan {
        <<asset>>
        the letters from a spreadsheet
    }
    class RoomLayout {
        tiles, rooms, doorways
        spawn points
        AddRoom()
        ConnectRooms()
    }
    class RoomLayoutGenerator {
        <<base class>>
        Generate(Layout, Settings, Random)
    }
    class Scatter
    class RoomLevelActor {
        Floor Plan or Generator
        Pickup Classes, Enemy Classes
        GenerateLevel()
        TeleportToLevel()
    }
    class RoomTeleporter {
        Number
    }
    class RoomDoorwayMarker
    RoomLayoutGenerator <|-- Scatter
    RoomLevelActor o-- RoomLayout : has a
    RoomLevelActor ..> RoomFloorPlan : reads
    RoomLevelActor ..> RoomLayoutGenerator : or uses one
    RoomFloorPlan ..> RoomLayout : fills in
    RoomLayoutGenerator ..> RoomLayout : fills in
    RoomLevelActor ..> RoomTeleporter : makes
    RoomLevelActor ..> RoomDoorwayMarker : baked levels use
```

| Class | Its one job |
|---|---|
| **Room Floor Plan** | An asset holding the letters typed in a spreadsheet. It is the designer's drawing, stored. |
| **Room Layout** | Knows the plan as tiles: which are floor, where the rooms and doorways are, where things spawn, where stairs climb. No meshes. A level with more floors is one layout holding another layout for each floor above. |
| **Room Layout Generator** | Knows one way of inventing a layout. **Scatter** is the one supplied. |
| **Room Level Actor** | Shows a layout in the level, and fills it with pickups, enemies and teleporters when the game starts. |
| **Room Teleporter** | A pad that asks its level to move the player to another floor plan. |
| **Room Doorway Marker** | Marks a doorway when a level is baked into a plain level. |

### Why it is built this way

**Two ways in, one thing in the middle.** A layout can come from a spreadsheet (Room Floor Plan) or be invented (Room Layout Generator). Both produce the same Room Layout, and the actor builds walls from that without knowing which route was taken. Adding a third route, such as loading a layout from a web page, would not change the wall-building code at all.

```mermaid
flowchart LR
    A["Spreadsheet<br/>(Room Floor Plan)"] --> L["Room Layout<br/>the facts"]
    B["Generator<br/>(Scatter, or your own)"] --> L
    L --> W["Room Level Actor<br/>walls, floors, roof"]
    L --> M["Maze Map Widget<br/>overhead map"]
    L --> T["Tests"]
```

**A second floor is another layout, not a new kind of thing.** When floors were added, no "building" class was written. The ground floor's Room Layout simply holds one more Room Layout for each floor above, and every question that already worked for one floor (is this tile floor? where are the doorways?) works for each of them unchanged. Only the questions that span floors are new: where the stairs are, and whether the whole level can be reached from the start. The actor builds a level by doing for each floor what it already did for one, a floor's height further up. Reusing a class you already trust, by letting an object hold more of its own kind, is often cheaper and safer than inventing a new one.

**The teleporter asks, it does not do.** A Room Teleporter does not load a level itself. It tells the Room Level "the player wants level 2" and the Room Level decides how. So the knowledge of how levels are swapped lives in one place.

## 3. Levels you build by hand: one job, two front ends

A level built by hand has no spreadsheet, so something else must say where the start, goal, pickups and enemies go.

```mermaid
classDiagram
    class LevelMarker {
        Kind: Start, Goal, Pickup, Enemy, Teleporter
        Number
        Actor Class
    }
    class LevelSetup {
        Pickup Classes, Enemy Classes
        SpawnPickupsAndEnemies()
        Goal Reached event
    }
    class RoomLevelActor
    LevelSetup ..> LevelMarker : finds and runs
    LevelSetup ..> RoomTeleporter : makes
    note for LevelSetup "Does for markers what<br/>Room Level does for letters"
```

| Class | Its one job |
|---|---|
| **Level Marker** | A marker you place on the floor. It does the job one letter does in a spreadsheet. |
| **Level Setup** | Reads all the markers when the game starts and makes the right thing on each. |

### Why it is built this way

**The same vocabulary in both worlds.** `S`, `X`, `P1`, `E1` and `T2` mean the same whether typed in a cell or chosen on a marker. A designer learns one set of ideas and can move between the two ways of working. Level Setup and Room Level both have **Pickup Classes** and **Enemy Classes** lists that work identically.

**The lists hold classes of the right kind.** Pickup Classes only accepts Maze Pickup and its children. Enemy Classes only accepts Maze Enemy and its children. The editor's dropdown therefore shows only things that will actually work. Choosing the narrowest type that fits turns a possible mistake at play time into something you simply cannot select.

## 4. Pickups, locks and keys: inheritance and composition

This group shows the two ways of building on existing code, side by side.

```mermaid
classDiagram
    class MazePickup {
        Pickup Name, Value, Special Power
        PickUp(ByWhom)
        ApplyTo(ByWhom)
        On Picked Up
    }
    class MazeKey {
        Key Id
        Mode: Carry or Trigger
    }
    class MazeLock {
        Key Id
        TryUnlock()
        AcceptsKey()
        On Unlocked
    }
    class MazeLockSequence {
        Locks, in order
    }
    class MazeKeyRing {
        <<component>>
        AddKey(), HasKey()
        On Keys Changed
    }
    class MazeDoorMover {
        <<component>>
        Mode: Rotate, Slide or Scale
        Open(), Close()
        On Opened, On Closed
    }
    class MazeDoor {
        colours, window, hinge side
        SetOpeningSize()
    }
    class MazeCharacter
    MazeLock <|-- MazeDoor : is a
    MazeDoor o-- MazeDoorMover : has a
    MazeDoorMover ..> MazeLock : listens to
    MazePickup <|-- MazeKey : is a
    MazeLock <|-- MazeLockSequence : is a
    MazeCharacter o-- MazeKeyRing : has a
    MazeKey ..> MazeKeyRing : joins
    MazeLock ..> MazeKeyRing : checks
    MazeLockSequence o-- MazeLock : watches several
```

| Class | Its one job |
|---|---|
| **Maze Pickup** | Something that can be collected. Knows whether it has been taken and what it does when it is. |
| **Maze Key** | A pickup that also opens locks. |
| **Maze Lock** | Something that stays locked until the right key is used. It keeps the rules only. |
| **Maze Lock Sequence** | Several locks that must be opened in order. |
| **Maze Key Ring** | The keys someone is carrying. |
| **Maze Door Mover** | Opens and closes the mesh it hangs under, and says when it has finished. |
| **Maze Door** | A lock that looks like a door: frame, window, handle, and a mover to swing it. |

### Why it is built this way

**Is-a: a key is a pickup.** Everything a pickup can do, a key can do: be touched, be collected, show on the map, announce Picked Up. So Maze Key *inherits* from Maze Pickup and adds only what is new. The test of whether inheritance is right is the phrase "is a kind of". A key **is a kind of** pickup. Pickup Classes accepts keys for exactly this reason.

**Is-a, used twice: a sequence is a lock.** A Lock Sequence opens when its locks open. Because it **is** a lock, anything that works with a lock works with a sequence: a door Blueprint, an Unlocked event, even another sequence. One sequence can be a step in a bigger one, with no extra code.

**Has-a: a player has a key ring.** The player does not inherit from "thing that carries keys". It is *given a part* that does that job. This is composition. The test is the phrase "has a". A player **has a** key ring. A component can be put on anything: a player, an enemy that steals keys, a chest. Inheritance could not do that, because a class has only one parent.

> **Rule of thumb.** If you can say "A is a kind of B", consider inheritance. If you can only say "A has a B" or "A uses a B", use a component or a reference.

**The lock knows the rules, not the looks.** Maze Lock has no door mesh. It announces **On Unlocked**, and a Blueprint child decides what that looks like: a door swings, a bridge lowers, a light turns green. One class of rules serves any number of appearances.

**The look is a part too.** Maze Door Mover is a component that swings, slides or shrinks a mesh. It listens for the lock's Unlocked and Locked announcements; the lock has never heard of it. So the rules (Maze Lock) and the movement (Maze Door Mover) are separate parts you combine: the same mover opens a door on a lock, a gate on a trigger box, or a lid on a chest. It announces **On Started Opening**, **On Opened**, **On Started Closing** and **On Closed** in turn, so whatever owns it can react without the mover knowing who that is.

**Both ideas in one class.** Maze Door is the ready-made door, and it is built from the two rules above. It **is a** Maze Lock, so everything that works with a lock works with it: keys, sequences, Door Class. It **has a** Maze Door Mover, so opening is a part it was given, not code it had to write. The class itself adds only what is new: how a door looks.

**The pickup decides what it does.** Maze Pickup has an overridable **Apply To**. Left alone, it tells the player "collect me". A potion overrides it to tell the player "heal by my Value" instead. The player is not changed to learn about potions. This idea is big enough to have its own section, next.

## 5. Player, enemies and missiles: tell, don't ask

This is the most important design in the project, and the one most worth copying.

### The problem

Suppose the player decided what every enemy does to it. The player's code would look like this:

```text
when something touches me:
    if it is a Rat      then lose 15 health
    if it is an Ogre    then lose 80 health, unless I have a shield
    if it is a Fireball then lose 40 health
    if it is a Potion   then gain 25 health
    ...
```

Every new enemy means opening the player and adding a line. The player grows without limit, and it has to know about everything in the game. Two people cannot add enemies at the same time without editing the same file.

### The answer

Turn it round. Each thing **tells** the player what it is doing, using the same message every time.

```mermaid
classDiagram
    class MazeCharacter {
        Health, Defence
        Damage Per Health Point
        Is Dead
        TakeHit(From, Damage, Description)
        Collect(Pickup)
        Heal(Amount)
        Revive()
        Defend()
        CanMove()
    }
    class MazeEnemy {
        Enemy Name
        Attack Power, Attack Description
        Health
        Attack(Target)
        Fire(Target)
        TakeHit(From, Damage, Description)
    }
    class MazeProjectile {
        Damage, Description, Speed
        ApplyTo(Target)
    }
    class MazePickup {
        Value, Special Power
        ApplyTo(ByWhom)
    }
    class MazeEnemyStatusWidget {
        Label, Fraction
    }
    MazeEnemy ..> MazeCharacter : tells TakeHit
    MazeProjectile ..> MazeCharacter : tells TakeHit
    MazePickup ..> MazeCharacter : tells Collect or Heal
    MazeEnemy ..> MazeProjectile : fires
    MazeEnemy o-- MazeEnemyStatusWidget : shows name and health
```

All the arrows point **at** the player. The player has no arrows going out: it does not know that Maze Enemy, Maze Projectile or any of their children exist.

### What happens when an enemy hits the player

```mermaid
sequenceDiagram
    participant E as Rat (a Maze Enemy)
    participant P as Player (Maze Character)
    participant UI as Your health bar
    E->>P: TakeHit(From = me, Damage = 150, "Bite")
    Note over P: The player's side starts here
    P->>P: Defend(...) returns 50
    P->>P: 150 - 50 = 100 unblocked
    P->>P: 100 / Damage Per Health Point = 10 health lost
    P->>P: Hit Taken(...) prints a message
    P-->>UI: On Health Changed (90, -10)
    P-->>E: returns 10 (health lost)
    E->>E: Attack Landed (for a sound or animation)
```

The enemy supplies the three facts only it knows: who it is, how hard it hits, and what to call the hit. The player supplies the facts only it knows: how well it defends and how tough it is. Neither needs the other's secrets.

### What happens when a pickup is collected

```mermaid
sequenceDiagram
    participant C as Coin (a Maze Pickup)
    participant Po as Potion (overrides Apply To)
    participant P as Player (Maze Character)
    Note over C,P: A plain pickup
    C->>C: PickUp(Player)
    C->>C: ApplyTo(Player), not overridden
    C->>P: Collect(me)
    P->>P: reads my Value and Special Power
    Note over Po,P: A pickup that decides for itself
    Po->>Po: PickUp(Player)
    Po->>Po: ApplyTo(Player), overridden
    Po->>P: Heal(my Value)
```

### Why it is built this way

**New things cost nothing to the player.** A new enemy is a Blueprint child of Maze Enemy with a different Attack Power. A new missile is a child of Maze Projectile. A new pickup is a child of Maze Pickup. In none of these cases is the player opened. This is sometimes called being *open to extension but closed to change*.

**Each side owns its own decisions.** The split is strict:

| Decided by the thing doing it | Decided by the player |
|---|---|
| How much damage (0 to 1000) | How much is blocked (**Defend**) |
| What the hit is called | How damage becomes lost health (**Damage Per Health Point**) |
| When to attack, and how often | What to do when hit, healed or killed |
| What a pickup is worth and what it does | What collecting means: score, inventory |

**One message instead of many.** `Take Hit (From, Damage, Description)` is the same whether a rat, an ogre, a fireball or a spike trap sends it. A shared message like this is called an *interface*, in the everyday sense of the word: an agreed way of talking. Agree the message first and the two sides can be built by different people.

**Defaults that work, overrides when you need them.** The events on the player (Defend, Hit Taken, Collect, Healed, Died, Revived, Can Move) each do something sensible if left alone, usually printing a message. That means the system works on the first day with no Blueprint at all, and you override one event at a time as your game needs it. A base class that demands you fill in ten things before anything runs is much harder to start with.

**The same handler on both sides.** An enemy can be hit too, and it uses the same shape: `Take Hit`, `Defend`, `Hit Taken`, `Died`. A player's sword Blueprint calls Take Hit on an enemy exactly as an enemy calls it on the player. Learn it once, use it everywhere.

**State you can read, rules you can change.** The player has **Is Dead**, a simple fact anyone can read. Separately it has **Can Move**, a rule that by default says "not while dead". Keeping the fact and the rule apart means a ghost mode can override Can Move without pretending the player is alive.

> **Try it.** Make two Blueprint children of Maze Enemy with different Attack Power. Add both to Enemy Classes. Walk into each. The player handles both correctly, and you did not open the player once.

## 6. The player's screen and settings

```mermaid
classDiagram
    class MazeGameMode {
        Player Widget Class
        Spawn Player At Maze Start
    }
    class MazeCharacter
    class MazeInputSettings {
        <<project settings>>
        Look settings
    }
    class MazeMapWidget {
        draws walls, player, markers
    }
    class MazeMapData {
        layout of a baked level
    }
    MazeGameMode ..> MazeCharacter : gives the player one
    MazeGameMode ..> UserWidget : puts yours on screen
    MazeCharacter ..> MazeInputSettings : reads
    MazeMapWidget ..> MazeGrid : reads
    MazeMapWidget ..> RoomLayout : reads
    MazeMapWidget ..> MazeMapData : reads
```

| Class | Its one job |
|---|---|
| **Maze Game Mode** | Starts the game: gives the player a character, puts them at the start, and shows your screen widget. |
| **Maze Input Settings** | Holds the look settings for the whole project, in Project Settings. |
| **Maze Map Widget** | Draws the overhead map. |
| **Maze Map Data** | Keeps a layout for the map when the level has been baked and the grid is gone. |

### Why it is built this way

**Things that outlive the player belong above the player.** Your health bar is created by the game mode, not by the character. If the character made it, respawning the character would make a second bar. Ask of any object: *how long should this live?* Then give it an owner that lives at least that long.

**Settings shared by everyone live in one place.** Mouse sensitivity is a project setting, not a value on each character. Change it once and every level follows. A character can still opt out and use its own, which is the "sensible default, overridable" idea again.

**The map reads data, never the level.** Maze Map Widget draws from a grid or a layout. It does not look at walls in the world. That is why it can draw a maze, a room level and a baked level with the same code: all three hand it the same kind of data. Floors cost it almost nothing for the same reason: it asks the layout for the floor the player is standing on and draws that one as it always did.

## 7. Player Tracker: a plugin that knows nothing about mazes

The Player Tracker records where a player goes and what happens, and replays it. It is a separate plugin with no link to Maze Generator, so it can be dropped into any project.

```mermaid
classDiagram
    class PlayerTrackerLibrary {
        <<function library>>
        StartTracking()
        RecordEvent()
        StopTracking()
        PlayBack()
    }
    class PlayerTrackerSubsystem {
        one per game
        keeps the tracker
    }
    class PlayerTracker {
        the recording in progress
        StartTracking(), RecordEvent()
        On Event Recorded
    }
    class Recording {
        <<data>>
        samples: where and when
        events: what and when
        run, session and player ids
    }
    class PlayerTrackerStore {
        <<base class>>
        Save(), Load(), List(), Find()
    }
    class FileStore {
        one .json file per run
    }
    class PlayerTrackerPlayback {
        ghost, trail, markers
        Play(), SetPaused(), SetPlaybackTime()
    }
    class PlayerTrackerWidget {
        the playback window
    }
    class StatusWidget {
        Tracking and Playback pills
    }
    PlayerTrackerLibrary ..> PlayerTrackerSubsystem : asks for the tracker
    PlayerTrackerSubsystem o-- PlayerTracker : has one
    PlayerTracker o-- Recording : fills in
    PlayerTracker ..> PlayerTrackerStore : saves through
    PlayerTrackerStore <|-- FileStore
    PlayerTrackerPlayback ..> Recording : reads
    PlayerTrackerPlayback o-- PlayerTrackerWidget : shows
    PlayerTrackerSubsystem o-- StatusWidget : shows
```

| Class | Its one job |
|---|---|
| **Player Tracker Library** | The four nodes a Blueprint uses. A simple front door to everything behind it. |
| **Player Tracker Subsystem** | Keeps the one tracker alive for the whole game and moves it on each frame. |
| **Player Tracker** | Does the recording. |
| **Recording** (with Sample, Event, Run Info, Query) | Plain data: the path, the events, and who and when. |
| **Player Tracker Store** | Somewhere recordings are kept. **File Store** keeps them as files. |
| **Player Tracker Playback** | Replays a recording in the level. |
| **Player Tracker Widget, Status Widget** | The playback window and the Tracking and Playback pills. |

### How a run flows through it

```mermaid
sequenceDiagram
    participant BP as Your Blueprint
    participant L as Library (the nodes)
    participant T as Player Tracker
    participant S as Store
    participant PB as Playback
    BP->>L: Start Tracking
    L->>T: StartTracking(player)
    loop every few frames
        T->>T: add a sample (where, when)
    end
    BP->>L: Record Event("Found key")
    L->>T: add an event (what, where, when)
    BP->>L: Stop Tracking
    T->>S: Save(recording)
    BP->>L: Play Back
    L->>PB: make one, give it the recording
    PB->>PB: move ghost, draw trail, list events
```

### Why it is built this way

**A simple front door.** Most Blueprints use four nodes and never meet the classes behind them. A small, friendly layer in front of a bigger system is called a *facade*. It lets the inside change freely, because nothing outside depends on the details.

**The recording is plain data.** A recording is a list of samples and events with some ids. Because it is only data, it can be saved to a file, sent to a server, searched, tested, or replayed in a different session. The recorder writes it and the playback reads it, and they never need to meet.

**Storage is a swappable rule.** The tracker saves through a Player Tracker Store without knowing what kind it is. Today that is files. A database store would be a new child class and one call to Set Store. Nothing in the recorder or the playback would change. This is the same idea as Maze Algorithm, used for a completely different purpose, which is what makes it a pattern.

**One tracker for the whole game.** The subsystem keeps a single tracker that survives a change of map, so a recording carries on through a teleporter. One shared object is right here because there truly is one play session. Use this sparingly: a shared object is convenient, but everything can reach it, so it is easy to overuse.

**Recording and replaying are separate classes.** They could have been one. Apart, each is smaller and has one job, and you can restyle playback with a Blueprint child without any risk to recording.

## 8. How two plugins talk without knowing each other

There is one place where the two plugins must cooperate. A Room Level can swap its floor plan inside one map. A path recorded in one floor plan must not be drawn through the walls of the next, and during playback the level should change to match.

The obvious way is for the Player Tracker to refer to Room Level Actor. That would chain the two plugins together: you could no longer use the tracker without the mazes.

Instead they agree on a few tiny conventions and nothing else.

```mermaid
sequenceDiagram
    participant RL as Room Level (Maze Generator)
    participant A as Any actor with the tag
    participant PT as Player Tracker
    Note over RL,PT: Recording
    RL->>RL: puts the tag tracker_area:level_2 on itself
    PT->>A: is there an actor with a tracker_area tag?
    A-->>PT: yes, the area is level_2
    PT->>PT: files this part of the path under level_2
    Note over RL,PT: Playback
    PT->>A: do you have a function called ShowTrackerArea?
    A-->>PT: yes
    PT->>A: ShowTrackerArea("level_1")
    RL->>RL: shows that floor plan
    PT->>A: ShowTrackerArea("") when playback ends
    RL->>RL: puts everything back
```

| Convention | Who sets it | Who reads it |
|---|---|---|
| A **tag** starting `tracker_area:` followed by a name | Whatever knows which layout is showing | The Player Tracker |
| A **function** named `ShowTrackerArea` with one text input | Whatever can change the layout | The Player Tracker, during playback |
| The **tags** `hide_in_playback` and `hide_above_in_playback` | Whatever would block the view from overhead: a roof, or the parts of an upper floor | The Player Tracker, during playback. The first is hidden throughout; the second only while it is higher than the ghost |

### Why it is built this way

**Each plugin depends on an agreement, not on the other plugin.** The tracker looks for a tag and a function name. It does not care what kind of actor has them. Room Level supplies both, and so could an actor in your own project, written entirely in Blueprint.

**The same trick solved upper floors.** Playing back a run in a two-floor level, the upper floor hid the ghost downstairs. The tracker was not taught about floors. Room Level puts each upper floor's parts in components of their own, at that floor's height, with a tag; the tracker hides any tagged component that is above the ghost. Neither side needed to know more about the other than one word.

**It degrades gently.** With no tagged actor, the tracker simply records one path per map. With a tag but no function, paths are kept apart but playback does not change the level. Each extra piece of cooperation is optional. A design where the absence of one part breaks everything is fragile; a design where it just does a little less is robust.

**The cost is that nothing checks the spelling.** A tag and a function name are matched as text, so a typing mistake fails quietly. That is the trade: looser coupling in exchange for less checking. It is worth it between two plugins that must stay independent, and usually not worth it inside one.

## Every class at a glance

### Maze Generator

| Class | Kind | Built on | Its one job |
|---|---|---|---|
| Maze Grid | Data | Object | The maze as cells and walls |
| Maze Algorithm | Rule (base) | Object | One way of carving a maze |
| Recursive Backtracker, Prim, Kruskal | Rule | Maze Algorithm | Three carving methods |
| Maze Actor | Display | Actor | Shows a grid in the level |
| Maze Library | Helpers | Function library | Save, load and measure mazes |
| Maze Marker | Display | Actor | A pad and beacon for a cell |
| Room Floor Plan | Data (asset) | Object | The letters from a spreadsheet |
| Room Layout | Data | Object | The plan as tiles, rooms and doorways |
| Room Layout Generator | Rule (base) | Object | One way of inventing a layout |
| Scatter | Rule | Room Layout Generator | Scatters rooms and joins them |
| Room Level Actor | Display and setup | Actor | Shows a layout and fills it |
| Room Teleporter | Thing in level | Actor | Takes the player to another level |
| Room Doorway Marker | Display | Actor | Marks a doorway in a baked level |
| Level Marker | Thing in level | Actor | One letter, placed by hand |
| Level Setup | Setup | Actor | Runs the markers when the game starts |
| Maze Pickup | Thing in level | Actor | Something that can be collected |
| Maze Key | Thing in level | Maze Pickup | A pickup that opens locks |
| Maze Lock | Thing in level | Actor | Locked until the right key is used |
| Maze Lock Sequence | Thing in level | Maze Lock | Locks that open in order |
| Maze Key Ring | Part | Component | The keys someone carries |
| Maze Door Mover | Part | Scene component | Opens and closes a door mesh |
| Maze Door | Thing in level | Maze Lock | A ready-made door with a window |
| Maze Character | Player | Character | Walks, looks, has health, is told things |
| Maze Enemy | Thing in level | Character | Attacks the player and can be hit |
| Maze Projectile | Thing in level | Actor | A missile that tells the player on landing |
| Maze Enemy Status Widget | Display | User Widget | The name and health bar over an enemy |
| Maze Game Mode | Setup | Game Mode | Starts the game and shows your widget |
| Maze Input Settings | Settings | Developer Settings | Look settings for the project |
| Maze Map Widget | Display | User Widget | The overhead map |
| Maze Map Data | Data | Info actor | A baked level's layout, for the map |

### Player Tracker

| Class | Kind | Built on | Its one job |
|---|---|---|---|
| Player Tracker Library | Front door | Function library | The nodes a Blueprint uses |
| Player Tracker Subsystem | Keeper | Game instance subsystem | Holds the one tracker |
| Player Tracker | Worker | Object | Records the path and events |
| Recording, Sample, Event, Run Info, Query | Data | Structs | What was recorded, and how to search it |
| Player Tracker Store | Rule (base) | Object | Somewhere recordings are kept |
| Player Tracker File Store | Rule | Player Tracker Store | Keeps them as files |
| Player Tracker Playback | Display | Actor | Replays a recording in the level |
| Player Tracker Widget | Display | User Widget | The playback window |
| Player Tracker Status Widget | Display | User Widget | The Tracking and Playback pills |

"Kind" is the useful column. Nearly every class is one of a few kinds: **data** that knows facts, a **rule** that can be swapped, a **display** that shows data, a **thing in the level**, or **setup** that starts things off. When you design your own system, sort your ideas into these kinds first. A class that seems to be two kinds at once is usually two classes.

## Design rules to take away

1. **Give each class one job.** If you need the word "and" to describe a class, consider splitting it.
2. **Keep the facts apart from what shows them.** Data that knows nothing about the screen can be saved, tested, mapped and reused.
3. **Put a rule that might change behind a base class.** Then a new rule is a new child, and nothing else moves.
4. **Tell, don't ask.** Let each object announce what it is doing. Avoid code that asks "what kind of thing are you?" and branches on the answer.
5. **Use "is a kind of" for inheritance and "has a" for parts.** A key is a kind of pickup. A player has a key ring.
6. **Announce what happened and let others listen.** Events let a sound, a score and a health bar all react without the source knowing any of them.
7. **Make the default work, and make it overridable.** A system that runs before anything is customised is far easier to start with.
8. **Pick the narrowest type that fits.** A list of Maze Enemy classes cannot be given a coin by mistake.
9. **Give each object an owner that lives as long as it should.** A health bar belongs to the game, not to a character that may be replaced.
10. **Depend on as little as you can.** Two parts joined by a small agreement can each be changed, tested and reused alone.

For how to *use* these classes, see the [main guide](../README.md) and the two plugin references: [Maze Generator](../Plugins/MazeGenerator/README.md) and [Player Tracker](../Plugins/PlayerTracker/README.md).
