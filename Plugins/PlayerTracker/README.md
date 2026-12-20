# Player Tracker

Player Tracker records where the player goes and what they do, and plays it back. It is a tool for looking at how a level is really played: where players wander, how long they take, what they find and in what order.

- Every position and every event is stamped with the **time** and the **place**.
- **Playback** shows a ghost walking the recorded path, a trail behind it, a marker at each event, and a window listing the events as they happen.
- It works from **Blueprints**. There is nothing to place in the level and no C++ to write.
- It is **self-contained**: it does not need the Maze Generator plugin, so it can be added to any Unreal Engine 5.9 project, on Mac or Windows.

![Playback in the Follow view](Docs/playback_follow.jpg)

*Playback in the Follow view: the ghost, its trail, a marker at each event, and the window listing the events. The roof is hidden while it plays.*

## Adding it to your own project

1. Close Unreal.
2. Copy the `PlayerTracker` folder into your project's `Plugins` folder. Make the `Plugins` folder if there is not one.
3. Open your project. Unreal asks to build the plugin; choose **Yes**. This needs Xcode on a Mac or Visual Studio on Windows, and the project must be a C++ project (add any C++ class from **Tools > New C++ Class** to turn a Blueprint project into one).

In this project it is already there.

## The four nodes

Right-click in any Blueprint graph and type the name. All four are in the **Player Tracker** category.

| Node | When to call it | What it does |
|---|---|---|
| **Start Tracking** | The player's **Event BeginPlay** | Starts recording where the player goes. |
| **Record Event** | Wherever something happens | Writes down a name and details, with the time and place. |
| **Stop Tracking** | When the run is over | Stops recording. |
| **Play Back** | When you want to watch | Replays the path and events in the level. |

## Step by step

### 1. Start tracking

1. Open your player Blueprint (or the Level Blueprint).
2. From **Event BeginPlay**, drag out a wire and add **Start Tracking**.
3. Leave **Actor** empty. Empty means "follow the player".
4. Tick **Save To Disk** if you want to keep the run to watch another day (see [Keeping runs on disk](#keeping-runs-on-disk)).
5. Type a **Session Name** if you want one, such as `Class 9B Tuesday` or `Playtest 3`. It is kept with the run so you can find it again.

### 2. Record events

Add **Record Event** wherever something worth knowing happens, in any Blueprint: the player, a door, a key, an enemy.

| Pin | What to put in it | Example |
|---|---|---|
| Name | A short name for what happened | `Opened door` |
| Details | Anything else worth saying. May be empty | `North door` |
| Where | The actor it happened at. Leave empty to use where the player is | the door (`Self` in the door's Blueprint) |

For example, in a door Blueprint: after the door opens, add **Record Event** with Name `Opened door`. In a key Blueprint: on overlap, **Record Event** with Name `Found key`.

### 3. Stop and play back

1. Decide what ends the run: reaching the goal, a key press, a timer.
2. From that event add **Stop Tracking**, then **Play Back**.

| Pin on Play Back | Default | What it does |
|---|---|---|
| Speed | 1 | 1 is the speed it was recorded at. 2 is twice as fast. |
| View | Follow | **Follow**: the camera follows the ghost from above and behind. **Top Down**: the camera looks straight down. **Player View**: you keep your own view and can walk about while the ghost replays. |

In Follow and Top Down the player cannot move until playback ends. Playback closes itself a few seconds after the end and gives the player their view back.

### What you see during playback

- A **blue ghost** walks the recorded path. Its cone points the way the player was facing.
- A **blue trail** is drawn behind it.
- A **yellow ball** with the event's name appears at each event as the ghost reaches it.
- A **window** in the top left shows the time, a progress bar, and a list of the events reached so far with their times and details. The newest is highlighted.

![Playback in the Top Down view](Docs/playback_top_down.jpg)

*The same run in the Top Down view, replayed from disk.*

## Keeping runs on disk

Tick **Save To Disk** on **Start Tracking** and the run is written to a file as it is played. It is written every ten seconds and again when tracking stops or the game closes, so a run is not lost if the player quits.

- Each run gets its own file, named after the level, the time it started and the start of its run id, for example `Level_1_2026-12-19_10-30-00_3f9a1c2e`. If the session has a name, the file name starts with it: `Playtest_3_Level_1_2026-12-19_10-30-00_3f9a1c2e`.
- The files are in the project's `Saved/PlayerTracker` folder. They are plain `.json` text, so you can open one to read the times and places.

To watch a saved run, open the level it was recorded in and call **Play Back From Disk**.

| Pin | Default | What it does |
|---|---|---|
| File Name | empty | The name of the run. Empty plays the newest one. |
| Speed, View | 1, Follow | The same as on Play Back. |

**Get Saved Recordings** gives the names of every saved run, newest first, for making a menu of runs to choose from.

To watch a run made on another computer, copy its `.json` file into your own `Saved/PlayerTracker` folder.

## Finding runs: player, session and run ids

Every run carries three ids, so runs can be searched and told apart even when they come from many computers.

| Id | What it identifies | When a new one is made |
|---|---|---|
| **Player Id** | The player | Once on each computer, then kept. All of a player's runs share it. |
| **Session Id** | One launch of the game | Each time the game starts (each time you press Play in the editor). Every run before the game closes shares it. |
| **Run Id** | One run, from Start Tracking to Stop Tracking | Every run. |

A session can also have a **Session Name**, given on **Start Tracking**. The id is always unique; the name is whatever helps you find the runs again, and several launches can share one name, for example a whole class playing in the same lesson. Once given, the name stays for the rest of that launch unless another Start Tracking gives a new one.

The ids are random, such as `3f9a1c2e-7b4d-4e0a-9c1f-2d5e8a6b7c90`. They say nothing about who the player is. To keep a real name as well, set **Player Name** on the tracker (from **Get Player Tracker**) before Start Tracking.

**Get Player Id** and **Get Session Id** give the current ones.

### Searching

**Find Saved Runs** takes a query and returns the matching runs, newest first. Right-click the Query pin and choose **Split Struct Pin**, then fill in only the parts you care about. A run must match every part that is filled in; an empty query returns every run.

| Query field | Finds |
|---|---|
| Player Id | Only that player's runs. |
| Session Id | Only runs from that launch of the game. |
| Session Name | Only runs from a session with that name. |
| Run Id | The one run with that id. |
| Player Name | Only runs by a player with that name. |
| Map Name | Only runs that went through that level. |
| Event Name | Only runs with an event whose name contains this text, such as `key`. |

Each result has the run's **Name**, its three ids, **Session Name**, **Player Name**, **Started At**, **Duration**, **Map Names** and **Event Count**. Give a result's **Name** to **Play Back From Disk** to watch it.

For example, to replay this player's most recent run in which a key was found: **Find Saved Runs** with Player Id from **Get Player Id** and Event Name `key`, take the first result, and connect its Name to **Play Back From Disk**.

## Roofs and ceilings

A roof would hide the ghost from above, and looking at a roof from an angle makes the ghost seem to be in the wrong place. So in the Follow and Top Down views, anything with the tag **`hide_in_playback`** is hidden while playback runs and shown again afterwards.

- A roof built by the Maze Generator plugin's **Room Level** already has the tag.
- For your own roof or ceiling: select it, find **Tags** in the Details panel (under **Actor** for the whole actor, or **Component Tags** on one component), and add `hide_in_playback`.

**Floors above the ghost.** In a building with more than one floor, the floors over the ghost's head would hide it as well, but they should come back when it climbs the stairs. A component with the tag **`hide_above_in_playback`** is hidden only while its own position is higher than the ghost, and shown once the ghost is level with it or above. Put the tag on every component that makes up the floor (its walls and its slab, say), each one placed at that floor's height. Parts attached to a tagged component are not hidden with it, so tag them too. The Maze Generator plugin's Room Level does this for its upper floors. Everything is shown again when playback ends.

## One map, several layouts

Some games change the layout without changing the map. In this project a teleporter swaps the floor plan inside the same map. A path walked in one layout means nothing in the next, and drawn there it would run through walls and out of the rooms.

So the tracker files each layout's path apart, and playback goes through the run one layout at a time: when the ghost reaches the point where the player changed layout, the level changes to that layout too, and the trail starts again. When playback ends the level is put back as it was, with the player where they were.

- The Maze Generator plugin's **Room Level** does all of this for you. Its doors, pickups, enemies and teleporters are put aside during playback and come back exactly as they were.
- In your own project, put a tag on any one actor that starts with **`tracker_area:`** followed by a name, such as `tracker_area:Floor2`, and change the tag when the layout changes. That alone keeps the paths apart; playback then shows only the layout that is showing now.
- To have playback change the layout as well, give that actor a function called **`ShowTrackerArea`** with one **String** input. It is called with the name of the layout to show, and once more with an empty name when playback is over, to put things back. It can return a Boolean: false means it does not know that layout.
- To play only the layout that is showing, untick **Follow Areas** on the playback.

In the recording, and in searches, such a layout is called by the map's name, a colon and the area: `Level_1:level_2`. Searching by **Map Name** `Level_1` still finds it.

## What is on screen

While a run is being recorded a small **Tracking** pill with a blinking red dot shows at the top of the screen, and during playback a **Playback** pill with a yellow dot. To hide them, untick **Show Status** on the playback, or set **Show Status** to false on the Player Tracker Subsystem. To restyle them, make a Widget Blueprint with **Player Tracker Status Widget** as its parent and set it as **Status Widget Class**.

## Trying it without any Blueprint

You can type commands while playing instead of making a Blueprint. There are two ways to type them:

- **In the game:** press **/** to open the console, or **F6** (on a Mac the F keys need **fn** held: **fn+F6**). (In this project both are set up for you. The usual key is **`**, which does not work on many keyboards, British ones included. In your own project add a key in **Project Settings > Engine > Input > Console Keys**.)
- **In the editor:** open **Window > Output Log**, press **Shift+F1** to free the mouse while playing, and type in the **Cmd** box at the bottom.

| Command | What it does |
|---|---|
| `Tracker.Start` | Start tracking the player. |
| `Tracker.Start save` | Start tracking and keep the run on disk. |
| `Tracker.Start save Playtest 3` | The same, and name the session "Playtest 3". |
| `Tracker.Event Found key` | Record an event called "Found key". |
| `Tracker.Stop` | Stop tracking. |
| `Tracker.Play` | Play back. |
| `Tracker.PlayFile` | Play back the newest run on disk. Add a name to choose one. |
| `Tracker.List` | List the runs on disk in the Output Log, with their ids. Narrow it with `player=`, `session=`, `name=`, `map=` or `event=`, for example `Tracker.List event=key` or `Tracker.List name=Playtest_3` (use `_` for a space). |
| `Tracker.Id` | Show this player's id and this session's id. |

## More nodes

| Node | What it does |
|---|---|
| Is Tracking | True while recording. |
| Stop Playback | Ends a playback early. |
| Get Recorded Events | The list of events so far, each with Time, Location, Name, Details and Map Name. Use it to make your own results screen. |
| Play Back From Disk | Replays a saved run. |
| Get Saved Recordings | The names of every saved run, newest first. |
| Find Saved Runs | Searches the saved runs by player, session, run, level or event. |
| Get Player Id / Get Session Id | The current player's and session's ids. |
| Save Recording | Saves the current recording now, under a name you give, for example `Run1`. |
| Load Recording | Loads a saved recording in place of the current one, ready for Play Back. |
| Get Player Tracker | The tracker itself, for its settings and its **Event Recorded** event. |
| Play Back With Class | Play Back using your own Blueprint child of Player Tracker Playback. |

The playback that **Play Back** returns has its own nodes: **Set Paused**, **Set Playback Time**, **Get Events Reached**, and the events **On Playback Event** (fires as the ghost reaches each event) and **On Playback Finished**.

## Settings

On the tracker (from **Get Player Tracker**):

| Setting | Default | What it does |
|---|---|---|
| Sample Interval | 0.1 | How often the position is written down, in seconds. Smaller is smoother. |
| Record Automatic Events | on | Adds "Tracking started", "Tracking stopped" and "Entered level" events for you. |
| Auto Save Interval | 10 | While saving to disk, how often the file is written, in seconds. |
| Player Name | empty | Who is playing. Kept in each recording. |

To change how playback looks, make a Blueprint child of **Player Tracker Playback**, change its defaults, and use it with **Play Back With Class**.

| Setting | Default | What it does |
|---|---|---|
| Loop | off | Start again when the end is reached. |
| Close When Finished / Close Delay | on / 4 | Remove everything this many seconds after the end. |
| Show Automatic Events | on | Show "Tracking started" and the like. |
| Show Window / Show Trail / Show Event Markers | on | Turn each part off. |
| Camera Distance | 900 | How far the camera is from the ghost. |
| Hide Tag | hide_in_playback | The tag that marks things to hide in the Follow and Top Down views. |
| Hide Above Tag | hide_above_in_playback | The tag that marks components to hide only while they are higher than the ghost. |
| Trail Height Offset | -70 | Moves the trail up or down. The default puts it near a character's feet. |
| Ghost Color / Trail Color / Event Color | blue / blue / yellow | The colours. |
| Widget Class | Player Tracker Widget | Your own Widget Blueprint child of Player Tracker Widget, to restyle the window. |

## Good to know

- **Several levels.** There is one tracker for the whole game, so the recording carries on when a new level opens, and the tracker picks the player up again by itself. Do not call Start Tracking again in the next level unless you untick **Clear Recording**, or the first level's recording is thrown away.
- **Playback shows one level.** Play Back shows the part recorded in the level you are in.
- **Time** is game time since Start Tracking. It does not move while the game is paused.
- **Following something else.** Connect any actor to **Actor** on Start Tracking to follow that instead of the player.
- **Nothing happens on Play Back?** The Output Log says *nothing was recorded in this level*: Start Tracking was not called, or it was called in another level.

## For programmers: where recordings are kept

The tracker saves and loads through a **Player Tracker Store**. The one supplied, `UPlayerTrackerFileStore`, writes `.json` files. To keep recordings somewhere else, such as a database or a server so that one player can watch another's run, make a child of `UPlayerTrackerStore`, override `SaveRecording`, `LoadRecording` and `ListRecordings`, and give it to the tracker with **Set Store**. Nothing else needs to change.

Searching goes through the store's `FindRecordings`. The file store answers it by reading each file in turn, which is fine for hundreds of runs. A database store should override it with a real query: the run id is the natural primary key, and the player id and session id are the columns to index.

The player id is kept in the game's user settings file (`GameUserSettings.ini`, section `PlayerTracker`). Deleting it there gives the computer a new id.

## Licence

MIT. See the `LICENSE` file in the project root.
