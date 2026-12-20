# Maze: a rapid level layout tool for Unreal Engine 5.9

This project is a **rapid level layout tool**. Its purpose is to help you design **rapid prototypes**: get a playable level on screen in minutes, so you can test an idea before spending time on art or detail.

You can lay out a level in two ways, and both use the same letters:

| Way | What you do |
|---|---|
| [Draw it in Excel](#part-1-draw-a-level-in-excel) | Type one letter in each cell and Unreal builds the walls, floors, doors and windows for you. |
| [Build it yourself](#part-2-build-your-own-level) | Make the level by hand in Unreal, then drop markers on the floor for the start, goal, pickups, enemies and teleporters. |

Everything works from Blueprints and the editor. You do not need to write any C++.

The project is also a worked example of **object-oriented design**. Enemies, missiles and pickups tell the player what they do, so the player never needs to know what kinds exist. [Class design](Documentation/Class%20Design.md) explains every class and why it is built the way it is.

![level_1 built in Unreal, seen from above with the roof off](Documentation/images/unreal_level_top.jpg)

*`level_1` built from its spreadsheet, seen from above with the roof off. The green and red beacons are the start and the goal; the small discs and posts are pickups, enemies and the teleporter.*

## Contents

- [Getting started](#getting-started)
- [Part 1: Draw a level in Excel](#part-1-draw-a-level-in-excel)
- [Part 2: Build your own level](#part-2-build-your-own-level)
- [Controls and look settings](#controls-and-look-settings)
- [Enemies, hits and pickups](#enemies-hits-and-pickups)
- [Doors, locks and keys](#doors-locks-and-keys)
- [Player Tracker: record and replay a run](#player-tracker-record-and-replay-a-run)
- [Hunters: enemies that come looking for you](#hunters-enemies-that-come-looking-for-you)
- [Quick reference](#quick-reference)
- [More documentation](#more-documentation)
- [Licence](#licence)

## Getting started

1. Install **Unreal Engine 5.9**. The project works on both Mac and Windows.
2. Clone or download this repository.
3. Open `Maze.uproject`. The first time, Unreal asks to build the project's plugins; choose **Yes**. This needs Xcode on a Mac or Visual Studio on Windows.
4. The project opens on `Level_1`. Press **Play** to walk around it.

The tool itself is the plugin in `Plugins/MazeGenerator`. To use it in another project, copy that folder into the other project's `Plugins` folder. The **Player Tracker** and **Hunter** plugins can be copied the same way, each on its own.

## Part 1: Draw a level in Excel

A floor plan is a grid of cells. Each cell is one tile of the level, one metre across. You type a letter or symbol in each cell to say what is there.

The project comes with a workbook, `Content/Levels/All Levels.xlsx`. It has one tab for each level and a README tab with the rules and a table that checks your plans as you type.

![The level 4 tab in Excel](Documentation/images/excel_level_4.png)

*The level 4 tab. The colours are added by the workbook to make the plan easy to read; only the letters matter.*

### The letters

| Type this | It means | Notes |
|---|---|---|
| `#` | Wall | One cell in the plan. Built 25 cm thick. |
| `.` | Floor | Room floor. |
| `:` | Corridor floor | Works like floor. Optional. |
| `D` | Doorway | Replaces a `#` in a straight wall, with floor on both sides. |
| `W` | Window | Replaces a `#` in a straight wall. You can see through it but not climb through. |
| `S` | Player start | Exactly one in each level. |
| `X` | Goal | At most one in each level. |
| `P1`, `P2`, ... | Pickup | The number picks the entry in Pickup Classes. Use the same number as often as you like. |
| `E1`, `E2`, ... | Enemy | The number picks the entry in Enemy Classes. Always give a number: `E` on its own means the goal. |
| `T1`, `T2`, ... | Teleporter | `T2` takes the player to level 2 and puts them on its `S`. |
| `O` | Hole | The letter O. On an upper floor it is a hole in the floor that you can look through and drop through. |
| `^` `v` `<` `>` | Stairs | One tile of stairs up to the next floor. The arrow points uphill. See [Step 6](#step-6-add-floors-and-stairs). |
| `FLOOR` | The next floor up | On a row of its own. Everything under it is the next floor. |
| (empty) | Nothing | Leave the cell truly empty, with no spaces. |

Letters can be capitals or lower case.

### Rules for a plan that works

- Every area of floor is closed in by `#` cells, including the corners.
- A `D` or `W` sits in a straight piece of wall, never on a corner.
- `S`, `X`, `P`, `E` and `T` go where floor would be. You do not need a dot as well.
- Every room can be reached from `S` through doorways or up stairs.
- Titles and notes are fine on the sheet if at least one empty row or column separates them from the plan.
- No merged cells and no formulas inside the plan.

### Step 1: draw the plan

1. Open `All Levels.xlsx` and choose a level tab, or copy one to start a new level (right-click the tab, **Move or Copy**, tick **Create a copy**) and rename it, for example *level 5*.
2. Draw the walls with `#`, then fill the rooms with `.`
3. Swap some wall cells for `D` (doorways) and `W` (windows).
4. Add one `S`, and the pickups, enemies and teleporters you want.
5. Look at the **Live checks** table on the README tab. It counts the S and X cells so you can see a mistake straight away.

### Step 2: save it as CSV

1. Click the tab of the level you want to save. CSV saves only the tab you are on.
2. Choose **File > Save As** and pick **CSV UTF-8 (Comma delimited) (.csv)**.
3. Name it after the level, ending in its number: `level_1.csv`, `level_2.csv`, ...
4. Save it in the project's `Content/Levels` folder. If Excel warns about losing features, choose to keep the CSV format.
5. Repeat for each level tab. Keep the `.xlsx` as your master copy.

> The number on the end of the name matters: it is how a teleporter finds the level. `T2` looks for the plan called `level_2` in the same folder.

### Step 3: bring it into Unreal

1. In Unreal, open the **Content Browser** and go to the **Levels** folder.
2. Drag the `.csv` file from Finder (Mac) or Explorer (Windows) **onto the Content Browser panel**. It becomes a blue **Room Floor Plan** asset with the same name. Copying the file into the folder outside Unreal is not enough.
3. Drag the Room Floor Plan asset from the Content Browser **into the level**. A **Room Level** appears, built from your plan.
4. Press **F** to frame it. Yellow discs show pickups, orange posts show enemies and blue discs show teleporters. These are only seen in the editor.

> If there is a mistake in the plan, the import stops and tells you the cell, for example *Cell H7: 'Q' is not a floor plan symbol*. Fix that cell, save the CSV and drag it in again.

![The same level from the side](Documentation/images/unreal_level_angle.jpg)

*The same level from the side. Each W is a window and each D is a doorway.*

### Step 4: say what the pickups and enemies are

Select the Room Level in the level and look at the **Details** panel, under **Rooms**.

| Setting | What to put in it |
|---|---|
| Pickup Classes | Add an entry for each kind of pickup. Entry 0 is used for every P1, entry 1 for every P2, and so on. For example entry 0 = `BP_Coin`. The list only offers **Maze Pickup** and Blueprints based on it (Maze Key is one). |
| Enemy Classes | The same for enemies: entry 0 is E1, entry 1 is E2. The list only offers **Maze Enemy** and Blueprints based on it. |
| Door Class | Optional. An actor to put in every doorway, such as your own door Blueprint. |
| Fit Doors To Doorways | On by default. Stretches each door to fill its doorway, however wide the doorway is. Turn it off if your door sizes itself. |
| Roof | Tick it to put a roof on. Leave it off while you are building so you can see in. |

Press **Play**. You start on the `S` cell as a walking character, with a map of the level in the corner.

![Inside the hall of level_1 in the editor](Documentation/images/unreal_level_close.jpg)

*Inside the hall of `level_1` in the editor. Orange posts mark enemies, and the blue disc at the far end is the T2 teleporter. In the game these are replaced by your own pickups and enemies.*

### Step 5: link levels with teleporters

1. Import all your plans into the same Content Browser folder: `level_1`, `level_2`, `level_3`, ...
2. Put a `T2` in level 1 where the way on should be, a `T3` in level 2, and so on. Add a `T1` in level 2 if you want a way back.
3. Drag only `level_1` into your Unreal level. Walking onto a blue pad builds the next plan in the same place and puts you on its `S`.

> All the plans are built by the same Room Level, so they share its Pickup Classes and Enemy Classes. P1 is the same kind of pickup in every level.

### Step 6: add floors and stairs

A level can have more floors above the ground floor. They are all drawn on the same sheet, one under the other.

1. Under the ground floor, type `FLOOR` in a cell on a row of its own. Everything below that row is the next floor up. You can write `FLOOR 2` to remind yourself which it is. Add another `FLOOR` row for a third floor.
2. Draw the upper floor under that row, **in the same columns** as the ground floor, so the two sit exactly on top of each other. The easy way: copy the ground floor's rows, paste them under the `FLOOR` row, then change the rooms.
3. On the **lower** floor, draw the stairs as a run of arrows that point uphill: `>` climbs to the right on the sheet, `<` to the left, `^` up the sheet and `v` (a small letter v) down it.
4. Use **at least 4 arrows** in a row. Each arrow is one tile, and fewer would be too steep to walk up. For wider stairs, draw the same run again in the next row.
5. Leave floor in front of the first arrow. On the floor above, there must be floor in the cell just past the last arrow: that is where you step off.
6. For a hole to look or drop through, type the letter `O` on the upper floor.

```
#,#,#,#,#,#,#,#,#
#,S,.,.,.,.,.,.,#
#,.,>,>,>,>,.,.,#      four arrows: stairs climbing to the right
#,.,.,.,.,.,.,.,#
#,#,#,#,#,#,#,#,#
FLOOR 2
#,#,#,#,#,#,#,#,#
#,.,.,.,.,.,.,.,#
#,.,.,.,.,.,.,.,#      the cells over the stairs are opened for you
#,.,O,.,.,.,.,X,#      O is a hole down to the ground floor
#,#,#,#,#,#,#,#,#
```

You do not draw anything over the stairs. The cells above them are cut out of the upper floor for you, with a rail round the opening, whatever you typed there.

![Stairs from below, and the opening upstairs](Documentation/images/unreal_stairs.jpg)

*Top: the stairs in `level_5`, drawn as two rows of four arrows. Bottom: the same stairs from upstairs. The opening and its rails are made for you.*

Good to know:

- The whole level has **one** `S` and at most one `X`, on whichever floors you like.
- Every floor needs its own walls. A pickup, enemy, door or window belongs to the floor it is drawn on.
- Only the top floor gets a roof. The other floors have the floor above as their ceiling, with lights under it.
- The map in the corner shows the floor you are standing on, and says which: *Floor 1 of 2*. Stairs are drawn as short bars; faint bars are stairs that come up from the floor below.
- Floors are 3.2 m apart: the Wall Height plus the thickness of a floor.

`Content/Levels/level_5.csv` is a two-floor level to try: drag it into the Content Browser, then into a level.

### Changing a plan later

Edit the tab in Excel and save the CSV again over the old one. Unreal notices and re-imports the plan, and every level that uses it rebuilds. If nothing happens, right-click the Room Floor Plan asset and choose **Reimport**.

### If something goes wrong

| What you see | What to do |
|---|---|
| A DataTable Options window when you drag the CSV in | Unreal did not recognise the file as a floor plan. Press Cancel and check the plan has walls, floor and only the letters in the table. |
| A message naming a cell | That cell has something that is not a floor plan letter. Fix it, save, and drag the CSV in again. |
| Nothing appears on a P or E cell in the game | There is no entry for that number in Pickup Classes or Enemy Classes. The Output Log says which. |
| A pickup sits in the floor, or faces the wrong way | In its Blueprint, hang the mesh on **Visuals** and move or turn Visuals. A pickup's touch area hangs on Visuals too, so it moves with the mesh. The pickup's own origin is the middle of the tile at floor level and cannot be moved. Maze Pickup, Maze Key, Maze Lock and Room Teleporter all have Visuals. |
| A teleporter does nothing | There is no plan with that number in the same folder. Check the name ends in the number, for example `level_2`. |
| *The stairs on floor 1 are too steep to walk up* | Floor Plan Problem on the Room Level says how many arrows the run needs. Add arrows to make it longer. |
| *Part of the level cannot be reached from the start* | A floor has no stairs up to it, or a room has no doorway. The level is still built, so you can look for the gap. |
| Arrows turn into plain floor | Stairs go on the floor they start from. Arrows on the top floor, or in a level with one floor, have nowhere to climb to. |
| A message about stepping off, naming a cell | On the floor above, the cell just past the last arrow is a wall or a hole. Make it floor. |
| The level looks different from the sheet | The top row of the sheet is the far side of the level. Use the map in the corner of the screen: it is the same way up as the sheet. |

## Part 2: Build your own level

You do not have to use a floor plan. Build the level any way you like in Unreal: your own meshes, a landscape, several floors, anything. Then use **Level Markers** to add the same things the letters add: the start, the goal, pickups, enemies and teleporters.

![Level Markers in the Unreal editor](Documentation/images/unreal_markers.jpg)

*Level Markers in a level made from plain boxes in the Unreal editor. Each marker shows its letters above it.*

### The two actors

| Actor | How many | What it is for |
|---|---|---|
| Level Marker | One for each thing | Stands for one letter. Put it on the floor where the thing should be and choose its Kind and Number. |
| Level Setup | One in the level | Holds the Pickup Classes and Enemy Classes lists, the same as on a Room Level. |

Both are in the **Place Actors** panel. Open it from **Window > Place Actors** and type *Level* in its search box.

### Step 1: build the level

Make the floors and walls however you like. Make sure there is a floor with collision wherever the player, pickups and enemies will be.

### Step 2: add a Level Setup

1. Drag a **Level Setup** into the level. It can go anywhere; it is not seen in the game.
2. In its Details panel, add entries to **Pickup Classes** (entry 0 is P1, entry 1 is P2, ...).
3. Do the same for **Enemy Classes** (entry 0 is E1, entry 1 is E2, ...).

### Step 3: place the markers, one at a time

Every marker is placed the same way. Start with the player's start so you can test straight away.

**The start (S)**

1. Open the **Place Actors** panel (**Window > Place Actors**) and type *Level Marker* in its search box.
2. Drag **Level Marker** from the panel into the viewport and let go over the floor where the player should begin.
3. With the marker still selected, press **End**. It drops straight down onto the floor below it.
4. In the **Details** panel find the **Level Marker** section and set **Kind** to **Start**. The marker turns green and shows **S** above it.
5. Press **E** for the rotate tool and turn the marker until its arrow points the way the player should face.
6. Press **Play**. You should begin on the marker. Press **Esc** to stop.

**A pickup (P1)**

1. Drag another **Level Marker** onto the floor and press **End**.
2. A new marker is already a pickup with Number 1, so it shows **P1**. Leave **Kind** as **Pickup**.
3. For a different kind of pickup, change **Number** to 2. It shows **P2** and uses entry 1 of Pickup Classes.
4. To make more of the same, hold **Alt** (**Option** on a Mac) and drag the marker with the move tool (**W**). A copy is left behind each time.

**An enemy (E1)**

1. Place a marker and press **End**, then set **Kind** to **Enemy**. It turns orange and shows **E1**.
2. Set **Number** to choose which entry of Enemy Classes to use (1 is entry 0).
3. Turn the marker so its arrow points the way the enemy should face.

**A teleporter (T2)**

1. Place a marker where the way out of the level should be and set **Kind** to **Teleporter**. It turns blue.
2. Set **Number** to the level it leads to. Number 2 shows **T2** and opens the map whose name ends in 2 (see Step 4).

**The goal (X)**

1. Place a marker and set **Kind** to **End**. It turns red and shows **X**. The Number is not used.
2. Leave room around it: the player reaches the goal by walking onto the marker.

**Check your work**

- Every marker shows its letters above it, in the same colours as the spreadsheet, and the letters turn to face you.
- The **Outliner** lists every Level Marker. Click one there and press **F** to fly to it.
- There is exactly one **S**. If there are several, the player starts on the first one found.
- Press **Play**: pickups and enemies appear on their markers and a blue pad appears on each teleporter.

> If a pickup or enemy does not appear, its Number has no entry in the list on the Level Setup. The **Output Log** says which marker.

| Kind | Letters | What happens when the game starts |
|---|---|---|
| Start | S | The player is put here, facing the way the marker's arrow faces, as a walking character. Use one. |
| End | X | The goal. Walking onto it fires the Goal Reached event (see Step 5). |
| Pickup | P1, P2, ... | The pickup from Pickup Classes appears on the marker. |
| Enemy | E1, E2, ... | The enemy from Enemy Classes appears just above the marker, facing the marker's way. |
| Teleporter | T1, T2, ... | A blue pad appears. Walking onto it opens the map with that number. |

> For a one-off, set the marker's own **Actor Class**. It is used in place of the list on the Level Setup.

### Step 4: link your maps with teleporters

1. Save each level as its own map, with a name that ends in the level number: `Level_1`, `Level_2`, `Level_3`.
2. In `Level_1`, place a Level Marker with Kind **Teleporter** and Number **2**.
3. Give `Level_2` its own **Start** marker. When the player walks onto the pad in `Level_1`, `Level_2` opens and they begin on its S.

If your maps have other names, set **Teleport Level Prefix** on the Level Setup. With the prefix *Castle*, T2 opens the map called *Castle2*.

### Step 5: do something at the goal

Nothing happens by itself when the player reaches X, so you decide. Make a Blueprint child of **Level Setup**, use it in your level, and add the **Goal Reached** event. From there you can show a message, open the next map or end the game. **Pickup Spawned** and **Enemy Spawned** events fire for each thing made, if you want to set them up.

### Good to know

- If you forget the Level Setup, one with default settings is made when the game starts. The start, goal and teleporters still work; pickups and enemies then need the marker's own Actor Class.
- The start and goal markers are seen in the game. Untick **Show Start And Goal In Game** on a marker to hide it. The other markers are only ever seen in the editor.
- The map in the corner of the screen needs a floor plan or a maze, so it is not shown in a level built by hand.
- You can mix the two ways: put Level Markers in a level that also has a Room Level. Keep to one S.

## Controls and look settings

Both kinds of level use the same walking character, and its controls need no setup.

| To do this | Keyboard and mouse | Gamepad or joystick |
|---|---|---|
| Walk | W A S D or the arrow keys | Left stick |
| Look around | Move the mouse | Right stick |
| Jump | Space | Bottom face button |
| Change view | V | Click the right stick in |
| Turn the view from above | Q and E | Left and right shoulder buttons |

### Choosing the view

The player can be seen four ways. In the views from outside the player has a body, so you can watch enemies chasing it.

| View | What you see | How it walks |
|---|---|---|
| First Person | Through the player's eyes. | W walks where you look. |
| Third Person | From behind the player. The mouse swings the camera round. | W walks away from the camera; the player turns to the way it walks. |
| Top Down | Straight down from above. | W walks up the screen. Q and E turn the view. |
| Isometric | From above and to one side, at an angle. | W walks up the screen. Q and E turn the view. |

- **For the whole project:** in **Edit > Project Settings > Plugins > Maze Generator**, set **View**. Every level starts in that view.
- **While playing:** press **V** to move to the next view.
- **For one character:** untick **Use Project View** on it and set its own **View**. Untick **Allow View Switching** to stop V changing it.
- **From a Blueprint:** **Set View**, **Next View** and **Get View**, and the **On View Changed** event.

In every view but first person, the roof and any floor above the player's head are hidden, so you can see down to the player; climb the stairs and the floor you reach comes back. A Room Level's roof and floors are already set up. In a level you build yourself, select your roof or ceiling and add the tag **hide_in_playback** under **Tags**, and give each part of an upper floor the tag **hide_above_in_playback**. Hidden parts still block, so nothing falls through. These are the same tags the Player Tracker uses.

Walls between the camera and the player open up in a soft circle, so the player and the enemies near it are always in view. Room Levels and Mazes do this by themselves. A wall needs the material **M_MazeWall** (in the Maze Generator plugin's Materials folder), or a material of your own with the **MF_MazeSeeThrough** function plugged into its Opacity Mask and its Blend Mode set to Masked. Untick **See Through Walls** on the character to turn it off; **See Through Size** sets how big the hole is.

The camera's distances, the isometric angle and the body's colour (**Body Color**) are on the character under **Maze Character > View**. To give the player a mesh of your own, make a Blueprint child of Maze Character, add the mesh, and untick **Show Default Body**.

### Your own player: BP_MazePlayer

The player is a **Maze Character**, made in C++, so there is no asset to open. To change its settings and keep them, make a Blueprint child of it and tell the game mode to use that instead. This project already has one, **Content/Player/BP_MazePlayer**; these are the steps to make your own.

1. In the Content Browser, open the folder to keep it in (for example **Player**), right-click and choose **Blueprint Class**.
2. Under **All Classes**, search for **MazeCharacter**, select it and click **Select**. Name the Blueprint **BP_MazePlayer**.
3. Open it and click **Class Defaults**. Under **Maze Character > View**, change what you like, for example **See Through Size** to 100 or **Body Color**. Click **Compile** and **Save**.
4. Open your game mode (in this project **Content/GameMode/MazeUIGameMode**) and click **Class Defaults**. Set **Default Pawn Class** to **BP_MazePlayer**, then **Compile** and **Save**.
5. Press **Play**. Every level that uses this game mode now gives the player BP_MazePlayer.

> To try values before you keep them, press **F8** while playing, select the player in the Outliner and change them in Details. They go back when you stop.

A Room Level, Maze or Level Setup also has a **Player Character Class**, but it is only used when the game mode does not give the player a character that can walk. With a Maze game mode, set **Default Pawn Class** instead.

### Changing how the view moves

If looking around feels too fast, too slow or too twitchy, change it once for the whole project. You do not need a Blueprint, and every level uses the same settings.

1. In Unreal choose **Edit > Project Settings**.
2. In the list on the left, scroll down to **Plugins** and click **Maze Generator**.
3. Change a setting in the **Look** section. It is saved straight away.
4. Press **Play** to try it. Change one setting at a time so you can tell what it did.

| Setting | Default | What it does |
|---|---|---|
| Mouse Sensitivity | 0.5 | How fast the mouse turns the view. Lower is slower. |
| Stick Turn Rate | 90 | How fast the stick turns left and right when pushed all the way, in degrees per second. 90 is a quarter turn each second. |
| Stick Look Up Rate | 50 | The same for looking up and down. |
| Stick Dead Zone | 0.2 | How far the stick must be pushed before anything happens, from 0 to 1. Also used for walking. |
| Stick Curve | 2 | 1 makes the stick answer evenly. Higher numbers make small pushes gentler, for finer aiming. A full push is always full speed. |
| Max Look Up / Max Look Down | 50 / 50 | How far the player can look up and down, in degrees. 90 is straight up or down. |
| Invert Look Up Down | off | Swaps up and down, for the mouse and the stick. |

### If something feels wrong

| What you see | What to change |
|---|---|
| The view moves by itself with the stick at rest | Raise Stick Dead Zone a little, for example to 0.3. |
| The stick is too fast or too slow | Lower or raise Stick Turn Rate and Stick Look Up Rate. |
| Small movements are hard to control | Raise Stick Curve to 3. |
| The player can look too far up or down, or not far enough | Change Max Look Up and Max Look Down. |
| Up and down are the wrong way round | Tick Invert Look Up Down. |
| From above you only see your own roof or upper floor | Tag it hide_in_playback (a roof) or hide_above_in_playback (an upper floor). |
| V does nothing | Allow View Switching is unticked on the character. |
| A wall hides the player | It has a Wall Material of its own. Give it M_MazeWall, or add MF_MazeSeeThrough to that material. |

> To give one character different settings from the rest, untick **Use Project Look Settings** on that character and fill in its own **Look** settings.

## Enemies, hits and pickups

The player does not need to know what kinds of enemy or pickup are in the level. **Each thing tells the player what it does**, and the player only decides its own side. Add a new kind of enemy and the player is left exactly as it was.

There are four base classes. Make a Blueprint child of each and change its numbers and its look.

| Class | What it is | What it tells the player |
|---|---|---|
| Maze Character | The player. The levels already give you one. | - |
| Maze Enemy | A walking enemy: a red capsule with its name and a health bar above it, until you give it a mesh. Put Blueprint children in Enemy Classes. | **Take Hit** with its Attack Power when it touches the player. |
| Maze Projectile | A missile an enemy fires with its **Fire** node. | **Take Hit** with its own Damage when it reaches the player. |
| Maze Pickup | A pickup. Put Blueprint children in Pickup Classes. | **Collect**, passing itself with its Value and Special Power. |

### What the player has

| On the player | What it is for |
|---|---|
| Take Hit (From, Damage, Description) | What enemies, missiles and traps call. Damage is from 0 to 1000. You do not override this. |
| Defend | Override to say how many points of a hit are blocked. Left alone it returns **Defence**. |
| Hit Taken | Runs after every hit with the damage, what was blocked and the health lost. Left alone it prints a message. |
| Collect (Pickup) | Runs when a pickup is collected. Read the pickup's Value and Special Power here. Left alone it prints a message. |
| Heal (Amount) | Gives health back. A health pickup calls this. |
| Died | Runs once when Health reaches 0. Left alone it prints a message. |
| Is Dead | True from when Health reaches 0 until Revive. |
| Can Move | Override to change when the player may walk and jump. Left alone it says no while dead. Looking around always works. |
| Revive (New Health) | Brings the player back with the health it started with, or New Health if given. Anything can call it. Then **Revived** runs. |
| Set Health | Sets Health directly. Reaching 0 kills, the same as a hit. |
| Get Health Fraction | Health from 0 to 1, for a Progress Bar in your own widget. |

| Setting | Starts as | What it does |
|---|---|---|
| Health | 100 | A percentage. It can go above 100. |
| Max Health | 0 | The most Heal can give. 0 means no limit. |
| Defence | 0 | Points blocked from every hit, 0 to 1000. |
| Damage Per Health Point | 10 | Points of damage that take 1 of health. At 10, an unblocked hit of 1000 takes 100. |
| Print Messages | on | Prints a line on screen for each event you have not overridden. |

### Step 1: make an enemy

1. Make a Blueprint with **Maze Enemy** as its parent, for example `BP_Rat`.
2. Set **Attack Power** (0 to 1000) and **Attack Description**, for example 150 and `Bite`.
3. Give it a mesh, and add it to **Enemy Classes** on the Room Level or Level Setup.
4. Press Play and walk into it. A message says what hit you and how much health you lost. It attacks again every **Attack Cooldown** seconds while you stay in contact.

### Step 2: let the player defend

1. Make a Blueprint with **Maze Character** as its parent and set it as the game mode's **Default Pawn Class** (see **Your own player: BP_MazePlayer**), or use BP_MazePlayer.
2. In the Blueprint's Functions list choose **Override** and pick **Defend**.
3. Return how many points to block. For example return 500 if the player holds a shield, otherwise 0.
4. To react to pickups, override **Collect** and add the pickup's **Value** to a score.

### Step 3: make a pickup that does something of its own

1. Make a Blueprint with **Maze Pickup** as its parent, for example `BP_Potion`, and set its **Value** to 25.
2. Override **Apply To**. Cast **By Whom** to Maze Character and call **Heal** with the Value.
3. The potion now decides what it does. The player needed no change.

### Hitting an enemy

An enemy has health of its own and is told about hits in the same way as the player. From whatever does the hitting (the player's sword, a trap, a missile), call **Take Hit** on the enemy with a damage from 0 to 1000. Its health bar goes down, and at 0 it dies and is removed. Override **Defend**, **Hit Taken** or **Died** on the enemy to change that. To hide the red capsule once the enemy has a mesh, untick **Show Default Body**.

### A health bar on screen

1. Make a Widget Blueprint (parent **User Widget**) and add a Progress Bar.
2. Bind the bar's **Percent**: **Get Owning Player Pawn** > **Cast To MazeCharacter** > **Get Health Fraction**. For the number itself, read **Health**.
3. Make a Blueprint with **Maze Game Mode** as its parent and set its **Player Widget Class** to your widget.
4. Choose that game mode in **World Settings > Game Mode Override**, or for every map in **Project Settings > Maps & Modes > Default GameMode**.

The game mode puts the widget on screen once when the level starts, and it stays whatever happens to the player's character.

> A missile works the same way as an enemy: make a Blueprint child of **Maze Projectile**, set its **Damage** and **Description**, and set it as the enemy's **Projectile Class**. Call **Fire** on the enemy, with the player as the target, whenever it should shoot.

## Doors, locks and keys

A locked door is a door built on **Maze Lock** and a key built on **Maze Key**. The lock keeps the rules, and a **Maze Door Mover** does the opening, so there are no nodes to wire.

### The ready-made door

The quickest door needs no Blueprint at all: **Maze Door** is a steel door in a frame, with a window, a handle and hinges. It is a Maze Lock with a Maze Door Mover already inside, so it stays shut until the right key is used and then swings open.

![The ready-made Maze Door](Documentation/images/maze_door.jpg)

*The ready-made Maze Door, shut and open. The pane uses a glass material set on the door.*

1. Select the Room Level and set **Door Class** to **Maze Door**. Every doorway gets one, laid out to fit however wide the doorway is.
2. To change it, make a Blueprint Class with **Maze Door** as its parent and use that as the Door Class instead. In its Class Defaults, under **Door**, set the colours, the window's size and height, which side the hinges are on, **Opening** (Swing, Slide Sideways or Slide Up) and **Leaves**: Single, Double, or Double If Wide for a pair of doors in wide doorways only.
3. For glass in the window, set **Glass Material** to a translucent material of your own. With none, the window is an open hole that still stops the player.
4. Set **Key Id** to match your key, as in step 2 below.

Colours look a good deal lighter in a brightly lit level than in the colour picker, so choose darker than you think. To make your own door from a mesh instead, follow step 1.

### Step 1: make the door

1. Make a Blueprint Class with **Maze Lock** as its parent, and name it `BP_Door`.
2. Select **Visuals** and add a **Static Mesh** under it. Set its mesh to the engine **Cube**. Do not size it: the level stretches it to fill each doorway.
3. Select that mesh and add a **Maze Door Mover** under it. Left alone it swings the door a quarter turn round its left edge.
4. In Class Defaults, set **Key Id** to a name, for example `Gold`.
5. Select the Room Level and set **Door Class** to `BP_Door`. Every `D` in the plan now gets this door.

### Step 2: make the key

1. Make a Blueprint Class with **Maze Key** as its parent, and name it `BP_GoldKey`.
2. Add a mesh under **Visuals**, and raise Visuals so the key sits above the floor.
3. Set its **Key Id** to `Gold`, exactly as on the door.
4. Add it to the Room Level's **Pickup Classes** and type its number in the plan: `P1` for the first entry.

Walking into the key puts it on the player's key ring. Walking up to the door tries every key on the ring, and if one fits the door opens.

### Other ways to open

Change **Mode** on the Maze Door Mover. Closing is always the same movement backwards.

| Mode | What it does | Settings to try |
|---|---|---|
| Rotate | Swings round a hinge. | **Hinge**: Left, Right, Top or Bottom. **Angle**: 90, or -90 to swing the other way. **Axis** Y with the hinge at the top lifts like a garage door. |
| Slide | Slides out of the way. | **Direction**: Up, Down, Left or Right. **Distance** 0 slides by the door's own size. |
| Scale | Shrinks away to nothing. | Tick **Shrink X**, **Y** or **Z**. **Shrink Towards** Bottom sinks it into the floor. |

### Good to know

- **One key opens one door.** The lock has **Consume Key** ticked, so the key is used up. Untick it on the door to let one key open every door.
- **Sounds and scores.** Select the mover and press **+** beside an event to get it in the graph. **On Started Opening** and **On Started Closing** fire as the door sets off, which is the moment for a sound. **On Opened** and **On Closed** fire when it has finished.
- **No key in the player's hand.** Add **Event Unlock Failed** to the door and print a message such as "You need the gold key".
- **It never opens into the player.** A swinging door opens away from whoever unlocked it, from either side. To always swing one way, untick **Open Away From Opener** on the mover.
- **Not only for locks.** Put a mover under any mesh and call **Open**, **Close** or **Toggle** on it yourself.

## Player Tracker: record and replay a run

The **Player Tracker** plugin records where the player goes and what they do, and plays it back. Use it to see how your level is really played: where players wander, how long they take, what they find and in what order. It works with both kinds of level, and in your own projects too.

![Playback in the Follow view](Plugins/PlayerTracker/Docs/playback_follow.jpg)

*Playback in the Follow view. A blue ghost walks the recorded path leaving a trail, a yellow marker appears at each event, and the window lists the events with their times. The roof is hidden while it plays.*

### The four nodes

Right-click in any Blueprint graph and type the name. There is nothing to place in the level.

| Node | When to call it | What it does |
|---|---|---|
| Start Tracking | The player's Event BeginPlay | Starts recording where the player goes. |
| Record Event | Wherever something happens | Writes down a name and details, stamped with the time and the place. |
| Stop Tracking | When the run is over | Stops recording. |
| Play Back | When you want to watch | Replays the path and the events in the level. |

### Step 1: start tracking

1. Open your player Blueprint (or the Level Blueprint).
2. From **Event BeginPlay**, drag out a wire and add **Start Tracking**.
3. Leave **Actor** empty. Empty means *follow the player*.
4. Tick **Save To Disk** to keep the run to watch another day.
5. Type a **Session Name** if you want one, such as *Playtest 3*. It is kept with the run so you can find it again.

### Step 2: record events

Add **Record Event** wherever something worth knowing happens, in any Blueprint: the player, a door, a key, an enemy.

| Pin | What to put in it | Example |
|---|---|---|
| Name | A short name for what happened | Opened door |
| Details | Anything else worth saying. May be empty | North door |
| Where | The actor it happened at. Leave empty to use where the player is | Self, in the door's Blueprint |

### Step 3: stop and play back

1. Decide what ends the run: reaching the goal, a key press, a timer.
2. From that event add **Stop Tracking**, then **Play Back**.
3. Choose a **Speed** (1 is the speed it was recorded at) and a **View**.

| View | What you see |
|---|---|
| Follow | The camera follows the ghost from above and behind. The player cannot move until playback ends. |
| Top Down | The camera looks straight down on the ghost. The player cannot move until playback ends. |
| Player View | You keep your own view and can walk about while the ghost replays. |

Playback closes itself a few seconds after the end and gives the player their view back.

![Playback in the Top Down view](Plugins/PlayerTracker/Docs/playback_top_down.jpg)

*The same run in the Top Down view, replayed from disk.*

### Keeping runs and finding them again

With **Save To Disk** ticked, each run is written to its own file as it is played, in the project's `Saved/PlayerTracker` folder. Open the level it was recorded in and use **Play Back From Disk** to watch it; leave **File Name** empty for the newest run.

Every run carries ids so runs can be told apart, even when they come from many computers.

| Id | What it identifies | When a new one is made |
|---|---|---|
| Player Id | The player | Once on each computer, then kept. |
| Session Id | One launch of the game | Each time the game starts, or each Play in the editor. |
| Run Id | One run, from Start Tracking to Stop Tracking | Every run. |

The ids are random and say nothing about who the player is. To keep a real name too, set **Player Name** on the tracker (from **Get Player Tracker**) before Start Tracking.

**Find Saved Runs** searches the saved runs. Right-click its Query pin, choose **Split Struct Pin**, and fill in only the parts you care about: a Player Id, a Session Id or Session Name, a level, or part of an event name such as *key*. Connect a result's **Name** to Play Back From Disk to watch that run.

### Roofs and ceilings

A roof would hide the ghost from above. In the Follow and Top Down views, anything with the tag `hide_in_playback` is hidden while playback runs and shown again afterwards. A Room Level's roof already has the tag. For your own roof or ceiling, select it and add `hide_in_playback` under **Tags** in the Details panel.

In a level with more than one floor, the floors above the ghost would hide it too. A part with the tag `hide_above_in_playback` is hidden only while it is higher than the ghost, and comes back as the ghost climbs up to it. A Room Level's upper floors already have the tag. For a floor you built yourself, put the tag on each of its components, placed at that floor's height.

### Trying it without a Blueprint

While playing, press **/** to open the console (or **F6**; on a Mac the F keys need **fn** held, so **fn+F6**) and type a command. In the editor you can also type in the **Cmd** box at the bottom of **Window > Output Log**; press **Shift+F1** first to free the mouse.

| Command | What it does |
|---|---|
| `Tracker.Start` | Start tracking the player. |
| `Tracker.Start save Playtest 3` | Start tracking, keep the run on disk, and name the session Playtest 3. |
| `Tracker.Event Found key` | Record an event called Found key. |
| `Tracker.Stop` | Stop tracking. |
| `Tracker.Play` | Play back. |
| `Tracker.PlayFile` | Play back the newest run on disk. |
| `Tracker.List` | List the runs on disk in the Output Log. |

### If something goes wrong

| What you see | What to do |
|---|---|
| Play Back does nothing | The Output Log says nothing was recorded in this level. Call Start Tracking first, in this level. |
| The ghost seems to be in the wrong place | You are looking at a roof from an angle. Give the roof the `hide_in_playback` tag. |
| Play Back From Disk shows nothing | The run was recorded in another level. Open that level and try again. |
| The level changes during playback | After a teleporter the run carries on in another floor plan, so playback changes the floor plan as the ghost goes and puts the level back at the end. |
| A Tracking or Playback pill is at the top of the screen | It shows that a run is being recorded or replayed. Untick Show Status to hide it. |
| The first level is missing after a teleporter | Start Tracking was called again in the next level. Call it once, or untick Clear Recording. |
| / and F6 do nothing in your own project | Add a key in Project Settings > Engine > Input > Console Keys. |

Every node and setting, and how to add the plugin to your own project, is in the [Player Tracker README](Plugins/PlayerTracker/README.md).

## Hunters: enemies that come looking for you

The **Hunter** plugin gives enemies senses and a mind of their own. A hunter **sees**, **hears** and **feels** the player, then **finds its way** to them round walls, through doors and up stairs, using **A\***. No two hunters are alike: a dim one forgets you the moment you turn a corner, a cunning one remembers where it last saw you, searches round there, and comes at you from the other side of its friends. It works in Room Levels, Mazes and levels you build by hand, with nothing to place in the level.

![Three hunters thinking out loud](Plugins/Hunter/Docs/hunters_thinking.jpg)

*Three hunters have just seen the player. Each says what it is thinking above its head, and the red lines are the routes they have planned.*

### Step 1: make a hunter

1. Open your enemy Blueprint: a child of **Maze Enemy**, or any Character.
2. In **Components**, click **Add** and add a **Hunter Senses**. This is what it notices with.
3. Add a **Hunter Seeker**. This is what it does about it.
4. Select the Hunter Seeker and set **Profile** to **HP_Dim**, **HP_Average** or **HP_Cunning**. If they are not in the list, tick **Show Plugin Content** in the Content Browser's settings.
5. Tick **Show Thought**, compile and play.

That is all. It stands about until it sees or hears you, chases you, searches when it loses you, and goes home when it gives up. A Maze Enemy attacks by itself when it touches you. If one gets in your way, walk into it: you shove it aside.

### Step 2: choose how clever

| | Dim | Average | Cunning |
|---|---|---|---|
| Sees | not far, a narrow view | normal | far, a wide view |
| Reacts | slowly | in a moment | at once |
| Out of sight | forgets you at once | remembers 5 seconds and searches | remembers 20 seconds and searches widely |
| Its route | wanders off the best way, plans only a little | some way of its own | the best way, round the far side of other hunters |

To make your own, duplicate a profile and change its numbers. Hunters that share a profile still take different routes: each has its own taste in routes.

### Step 3: let the player be heard

1. Open your player Blueprint and add a **Hunter Target** component.
2. Now running makes footsteps hunters can hear. Moving slowly is sneaking, and silent.
3. Lower its **Visibility** to make the player harder to see: crouching, in the dark, under a cloak.

Anything else can make a noise with the **Report Noise** node: a door slamming, a dropped coin, a shot. The noise does not know who is listening. Each hunter decides for itself whether it heard it.

### What a hunter is thinking

| It thinks | Because |
|---|---|
| Nothing to do. | Nothing to hunt. Set **When Idle** to make it wander or patrol instead. |
| What was that? | It has just seen something, and is taking it in. |
| I can see you! | It is chasing you. |
| You were here a moment ago... | It lost sight of you and is going to where you were. |
| I heard footsteps over there. | It is going to look. |
| Where are you hiding? | It is searching round where it lost you. |
| Never mind. | It has given up, and will go home. |
| That way's shut. Another way, then. | A locked door or something else is in its way. |

On the Hunter Seeker, tick **Show Route** to see its route and **Show Search** to watch A\* at work. On the Hunter Senses, tick **Show Senses** to see what it can see and hear.

### Doors and levels

- **Doors.** A hunter asks a **Maze Door** in its way whether it may pass. A locked door says no and the hunter goes another way; an unlocked one opens. For your own door, give its Blueprint a function called **HunterCanPass** with an Actor input and a Boolean output.
- **Levels.** Room Levels and Mazes tell hunters whenever their walls change. If your own Blueprint moves walls, call **Tell Hunters Level Changed** afterwards.

### Trying it without a Blueprint

| Command | What it does |
|---|---|
| Hunter.ShowGrid | Show where hunters think they can walk. |
| Hunter.ShowPath | Plan a route from you to where you are looking, and draw it with every cell A* looked at. |
| Hunter.ShowPath 1 7 | The same, with route personality 1 and taste number 7. Try other numbers for other routes. |

### If something goes wrong

| What you see | What to do |
|---|---|
| Nothing happens when it sees you | It needs both a Hunter Senses and a Hunter Seeker. |
| It never sees you | Its view may be blocked, or you are out of range. Tick Show Senses to see its cone. |
| It walks into a wall | Type Hunter.ShowGrid. If the floor there has no dots, the grid thinks nobody can stand there. |
| It stands still saying "Got you!" | It has caught you, and stands there rather than pinning you to the wall. |
| It stops at a door | The door is locked. Unlock it, or give the hunter another way. |
| They all take the same route | Raise Route Variety in the profile. |

Every setting, node and the A\* code itself are described in **[Plugins/Hunter/README.md](Plugins/Hunter/README.md)**.

## Quick reference

The letters are in [the table in Part 1](#the-letters).

### Room Level settings (floor plan levels)

| Setting | Default | What it does |
|---|---|---|
| Floor Plan | none | The Room Floor Plan asset to build. |
| Pickup Classes / Enemy Classes | empty | What P1, P2, ... and E1, E2, ... are. Entry 0 is number 1. |
| Teleport Floor Plans | empty | Where T1, T2, ... go, if you do not want to go by name. Needed for a packaged game. |
| Door Class | none | An actor to put in every doorway. |
| Fit Doors To Doorways | on | Stretches each door to fill its doorway. |
| Roof | off | Adds a roof, with lights under it. |
| Light Brightness / Light Color | 40 / white | The lights under the roof: how bright they are, and their colour. Pick a warm or cool colour to suit the sky. |
| Wall Thickness | 25 | How thick the walls are built. 100 fills the whole cell. |
| Wall Height / Door Height | 300 / 220 | In Unreal units (centimetres). |
| Window Bottom / Window Top | 100 / 220 | The height of the opening in a window. |
| Stair Rails / Stair Rail Height | on / 100 | Rails round the opening where stairs come up through a floor. |
| Step Height | 20 | How tall each step looks. The player walks on a smooth slope under the steps, so any height is easy to climb. |
| Use Maze Character | on | Gives the player a walking character on the S cell. |
| Show Map | on | Puts a map of the level in the corner of the screen. |

### Level Setup settings (levels you build yourself)

| Setting | Default | What it does |
|---|---|---|
| Pickup Classes / Enemy Classes | empty | What P1, P2, ... and E1, E2, ... markers are. Entry 0 is number 1. |
| Teleport Level Prefix | empty | The start of the name of the map a T marker opens. Empty uses this map's name without its number. |
| Move Player To Start | on | Puts the player on the S marker when the game starts. |
| Use Maze Character | on | Gives the player a walking character if they are not one already. |
| Player Character Class | Maze Character | Your own character Blueprint, used only when the game mode does not give the player a walking character. Otherwise set the game mode's Default Pawn Class. |

## More documentation

- [Level Building Guide (PDF)](Documentation/Level%20Building%20Guide.pdf): this guide as a printable handout, with two extra diagrams.
- [Class design](Documentation/Class%20Design.md): every class in the three plugins, how they fit together, and why they are built that way, with diagrams. Read this to learn structured, object-oriented design from the code.
- [Player Tracker](Plugins/PlayerTracker/README.md): a second, self-contained plugin that records where the player goes and what they do, and plays it back.
- [Hunter](Plugins/Hunter/README.md): a third self-contained plugin, of enemies that sense the player and find their way with A*, each in its own way.
- [Plugin reference](Plugins/MazeGenerator/README.md): every setting and Blueprint node, plus the plugin's other features, such as generated mazes and locks and keys.

## Licence

MIT. See [LICENSE](LICENSE). Copyright (c) 2026 Richard Leinfellner.
