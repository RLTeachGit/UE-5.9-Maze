"""Builds "Level Building Guide.pdf" in this folder.

Run:  python3 Documentation/build_guide.py
Needs: pip install reportlab pillow

Part 4 is made from "Class Design.md" by design_pages.py, which also draws its diagrams.

Pictures come from Documentation/images. Any that are missing are left out, so the guide
still builds; add the picture and run this again to include it.
"""
import csv
import os

from PIL import Image as PILImage
from reportlab.lib import colors
from reportlab.lib.enums import TA_CENTER
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle, getSampleStyleSheet
from reportlab.lib.units import mm
from design_pages import design_story
from reportlab.platypus import (Flowable, Image, KeepTogether, ListFlowable, ListItem, PageBreak,
                                Paragraph, SimpleDocTemplate, Spacer, Table, TableStyle)

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
IMAGES = os.path.join(HERE, "images")
OUTPUT = os.path.join(HERE, "Level Building Guide.pdf")

# Colours for each symbol, close to the ones in the spreadsheet.
WALL = colors.HexColor("#3c3c3c")
SYMBOL_COLOURS = {
    "#": WALL, "D": colors.HexColor("#8b5a2b"), "W": colors.HexColor("#9dc3e6"),
    "S": colors.HexColor("#4caf50"), "X": colors.HexColor("#e53935"),
    "P": colors.HexColor("#ffee58"), "E": colors.HexColor("#f6b73c"), "T": colors.HexColor("#4fa8ff"),
}
LIGHT_TEXT = {"#", "D", "S", "X"}

styles = getSampleStyleSheet()
BODY = ParagraphStyle("Body", parent=styles["BodyText"], fontSize=10.5, leading=15, spaceAfter=6)
SMALL = ParagraphStyle("Small", parent=BODY, fontSize=9, leading=12, textColor=colors.HexColor("#555555"))
CAPTION = ParagraphStyle("Caption", parent=SMALL, alignment=TA_CENTER, spaceBefore=4, spaceAfter=10)
H1 = ParagraphStyle("H1", parent=styles["Heading1"], fontSize=20, leading=24, spaceBefore=0, spaceAfter=10,
                    textColor=colors.HexColor("#1f3a5f"))
H3 = ParagraphStyle("H3", parent=styles["Heading3"], fontSize=11.5, leading=15, spaceBefore=8, spaceAfter=3,
                    textColor=colors.HexColor("#1f3a5f"), keepWithNext=True)
H2 = ParagraphStyle("H2", parent=styles["Heading2"], fontSize=14, leading=18, spaceBefore=12, spaceAfter=6,
                    textColor=colors.HexColor("#1f3a5f"), keepWithNext=True)
TITLE = ParagraphStyle("Title", parent=styles["Title"], fontSize=30, leading=36, textColor=colors.HexColor("#1f3a5f"))
CELL = ParagraphStyle("Cell", parent=BODY, fontSize=9.5, leading=12.5, spaceAfter=0)
CELL_BOLD = ParagraphStyle("CellBold", parent=CELL, fontName="Helvetica-Bold")
TIP = ParagraphStyle("Tip", parent=BODY, backColor=colors.HexColor("#eef4fb"), borderPadding=(6, 8, 6, 8),
                     leftIndent=8, rightIndent=8, spaceBefore=8, spaceAfter=12)


def p(text, style=BODY):
    return Paragraph(text, style)


def steps(items):
    """A numbered list."""
    return ListFlowable([ListItem(p(text), leftIndent=18) for text in items], bulletType="1", leftIndent=18,
                        bulletFontSize=10.5)


def bullets(items):
    return ListFlowable([ListItem(p(text), leftIndent=14) for text in items], bulletType="bullet", leftIndent=14,
                        bulletFontSize=8)


def table(rows, widths, header=True):
    data = []
    for index, row in enumerate(rows):
        style = CELL_BOLD if header and index == 0 else CELL
        data.append([cell if isinstance(cell, Flowable) else Paragraph(str(cell), style) for cell in row])
    result = Table(data, colWidths=widths, repeatRows=1 if header else 0)
    commands = [
        ("GRID", (0, 0), (-1, -1), 0.5, colors.HexColor("#c8c8c8")),
        ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
        ("TOPPADDING", (0, 0), (-1, -1), 3), ("BOTTOMPADDING", (0, 0), (-1, -1), 3),
    ]
    if header:
        commands.append(("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#dfe8f3")))
    result.setStyle(TableStyle(commands))
    return result


class Swatch(Flowable):
    """One spreadsheet cell, drawn the way it looks in the workbook."""

    def __init__(self, symbol, size=6 * mm):
        super().__init__()
        self.symbol = symbol
        self.width = self.height = size

    def draw(self):
        draw_cell(self.canv, 0, 0, self.width, self.symbol, border=True)


def draw_cell(canvas, x, y, size, symbol, border=False):
    key = symbol[:1].upper()
    fill = SYMBOL_COLOURS.get(key)
    if fill is not None:
        canvas.setFillColor(fill)
        canvas.rect(x, y, size, size, stroke=0, fill=1)
    if border:
        canvas.setStrokeColor(colors.HexColor("#9a9a9a"))
        canvas.setLineWidth(0.5)
        canvas.rect(x, y, size, size, stroke=1, fill=0)
    if symbol in (".", ":"):
        canvas.setFillColor(colors.HexColor("#8a8a8a"))
        canvas.circle(x + size / 2, y + size / 2, size * 0.06, stroke=0, fill=1)
        if symbol == ":":
            canvas.circle(x + size / 2, y + size * 0.72, size * 0.06, stroke=0, fill=1)
    elif symbol and symbol != "#":
        canvas.setFillColor(colors.white if key in LIGHT_TEXT else colors.black)
        font = size * (0.55 if len(symbol) == 1 else 0.42)
        canvas.setFont("Helvetica-Bold", font)
        canvas.drawCentredString(x + size / 2, y + size / 2 - font * 0.35, symbol)


class PlanDiagram(Flowable):
    """A floor plan drawn from one of the project's own .csv files."""

    def __init__(self, csv_path, max_width, max_height=95 * mm):
        super().__init__()
        with open(csv_path, encoding="utf-8-sig") as handle:
            rows = [[cell.strip() for cell in row] for row in csv.reader(handle)]
        rows = [row for row in rows if any(row)]
        self.rows = rows
        columns = max(len(row) for row in rows)
        self.cell = min(max_width / columns, max_height / len(rows))
        self.width = columns * self.cell
        self.height = len(rows) * self.cell
        self.hAlign = "CENTER"

    def draw(self):
        for line, row in enumerate(self.rows):
            for column, symbol in enumerate(row):
                if symbol:
                    draw_cell(self.canv, column * self.cell, self.height - (line + 1) * self.cell, self.cell, symbol)


class HandBuiltDiagram(Flowable):
    """A sketch of a level built by hand, with markers on it."""

    def __init__(self, width=150 * mm, height=70 * mm):
        super().__init__()
        self.width, self.height = width, height
        self.hAlign = "CENTER"

    def marker(self, x, y, symbol):
        c = self.canv
        c.setFillColor(SYMBOL_COLOURS[symbol[:1]])
        c.setStrokeColor(colors.HexColor("#333333"))
        c.setLineWidth(0.8)
        c.circle(x, y, 4.2 * mm, stroke=1, fill=1)
        c.setFillColor(colors.white if symbol[:1] in LIGHT_TEXT else colors.black)
        c.setFont("Helvetica-Bold", 8.5)
        c.drawCentredString(x, y - 3, symbol)

    def draw(self):
        c = self.canv
        w, h = self.width, self.height
        # Any shape of level: this one is an L-shaped room and a round tower, joined by a bridge.
        c.setFillColor(colors.HexColor("#ece7df"))
        c.setStrokeColor(WALL)
        c.setLineWidth(3)
        path = c.beginPath()
        points = [(0.03, 0.10), (0.48, 0.10), (0.48, 0.42), (0.30, 0.42), (0.30, 0.92), (0.03, 0.92)]
        path.moveTo(points[0][0] * w, points[0][1] * h)
        for px, py in points[1:]:
            path.lineTo(px * w, py * h)
        path.close()
        c.drawPath(path, stroke=1, fill=1)
        c.circle(0.80 * w, 0.52 * h, 0.36 * h, stroke=1, fill=1)
        c.setLineWidth(0)
        c.rect(0.47 * w, 0.20 * h, 0.14 * w, 0.14 * h, stroke=0, fill=1)   # the bridge
        c.setLineWidth(3)
        c.line(0.48 * w, 0.20 * h, 0.615 * w, 0.20 * h)
        c.line(0.48 * w, 0.34 * h, 0.60 * w, 0.34 * h)

        self.marker(0.10 * w, 0.80 * h, "S")
        self.marker(0.22 * w, 0.58 * h, "P1")
        self.marker(0.12 * w, 0.26 * h, "P2")
        self.marker(0.36 * w, 0.26 * h, "E1")
        self.marker(0.74 * w, 0.66 * h, "E2")
        self.marker(0.88 * w, 0.40 * h, "T2")
        self.marker(0.80 * w, 0.30 * h, "X")

        # The Level Setup actor.
        c.setFillColor(colors.HexColor("#1f3a5f"))
        c.roundRect(0.36 * w, 0.70 * h, 0.24 * w, 0.20 * h, 4, stroke=0, fill=1)
        c.setFillColor(colors.white)
        c.setFont("Helvetica-Bold", 9)
        c.drawCentredString(0.48 * w, 0.815 * h, "Level Setup")
        c.setFont("Helvetica", 7.5)
        c.drawCentredString(0.48 * w, 0.745 * h, "P1 = Coin, E1 = Guard ...")


def picture(name, max_width, max_height, caption=None):
    """A picture from the images folder, or nothing if it is not there."""
    # A name with a folder in it is taken from the project folder, so pictures kept with a plugin are not copied.
    path = os.path.join(IMAGES, name) if os.path.dirname(name) == "" else os.path.join(os.path.dirname(IMAGES), "..", name)
    if not os.path.exists(path):
        return []
    with PILImage.open(path) as image:
        width, height = image.size
    scale = min(max_width / width, max_height / height)
    result = Image(path, width=width * scale, height=height * scale)
    result.hAlign = "CENTER"
    return [result] + ([p(caption, CAPTION)] if caption else [])


def symbol_table(width):
    rows = [["", "Type this", "It means", "Notes"]]
    for symbol, typed, meaning, notes in [
        ("#", "#", "Wall", "One cell in the plan. Built 25 cm thick."),
        (".", ".", "Floor", "Room floor."),
        (":", ":", "Corridor floor", "Works like floor. Optional."),
        ("D", "D", "Doorway", "Replaces a # in a straight wall, with floor on both sides."),
        ("W", "W", "Window", "Replaces a # in a straight wall. You can see through it but not climb through."),
        ("S", "S", "Player start", "Exactly one in each level."),
        ("X", "X", "Goal", "At most one in each level."),
        ("P1", "P1, P2, ...", "Pickup", "The number picks the entry in Pickup Classes. Use the same number as often as you like."),
        ("E1", "E1, E2, ...", "Enemy", "The number picks the entry in Enemy Classes. Always give a number: E on its own means the goal."),
        ("T2", "T1, T2, ...", "Teleporter", "T2 takes the player to level 2 and puts them on its S."),
        ("O", "O", "Hole", "The letter O. On an upper floor it is a hole in the floor that you can look through and drop through."),
        (">", "^ v &lt; &gt;", "Stairs", "One tile of stairs up to the next floor. The arrow points uphill. See Step 6."),
        ("", "FLOOR", "The next floor up", "On a row of its own. Everything under it is the next floor."),
        ("", "(empty)", "Nothing", "Leave the cell truly empty, with no spaces."),
    ]:
        rows.append([Swatch(symbol), typed, meaning, notes])
    return table(rows, [11 * mm, 26 * mm, 30 * mm, width - 67 * mm])


def build():
    page_width, page_height = A4
    margin = 20 * mm
    width = page_width - 2 * margin
    story = []

    # ------------------------------------------------------------------ Cover
    story += [Spacer(1, 30 * mm), p("Level Building Guide", TITLE),
              p("Maze Generator plugin for Unreal Engine 5.9", ParagraphStyle("Sub", parent=BODY, alignment=TA_CENTER, fontSize=13)),
              Spacer(1, 10 * mm)]
    story.append(PlanDiagram(os.path.join(PROJECT, "Content", "Levels", "level_1.csv"), width * 0.9, 80 * mm))
    story += [Spacer(1, 10 * mm),
              p("There are two ways to make a level, and both use the same letters.", ParagraphStyle("C", parent=BODY, alignment=TA_CENTER)),
              Spacer(1, 4 * mm),
              table([["Part 1", "Draw it in Excel", "Type one letter in each cell and Unreal builds the walls, floors, doors and windows for you."],
                     ["Part 2", "Build it yourself", "Make the level by hand in Unreal, then drop markers on the floor for the start, goal, pickups, enemies and teleporters."],
                     ["Controls", "Look settings", "The controls, and how to change how fast the mouse and joystick look around."],
                     ["Combat", "Enemies and pickups", "Enemies, missiles and pickups that tell the player what they do."],
                     ["Doors", "Locks and keys", "A locked door that swings, slides or shrinks open, and the key for it."],
                     ["Tracking", "Player Tracker", "Record where the player goes and what they do, then play it back."],
                     ["Hunters", "Enemies that hunt", "Enemies that see and hear the player and find their way to them, each in its own way."],
                     ["Part 3", "Quick reference", "Every letter and setting."],
                     ["Part 4", "Class design", "Every class, how they fit together and why they are built that way."]],
                    [20 * mm, 38 * mm, width - 58 * mm], header=False),
              PageBreak()]

    # ----------------------------------------------------------------- Part 1
    story += [p("Part 1: Draw a level in Excel", H1),
              p("A floor plan is a grid of cells. Each cell is one tile of the level, one metre across. "
                "You type a letter or symbol in each cell to say what is there."),
              p("The project comes with a workbook, <b>Content/Levels/All Levels.xlsx</b>. It has one tab for each level "
                "and a README tab with the rules and a table that checks your plans as you type.")]
    story += picture("excel_level_4.png", width, 88 * mm,
                     "The level 4 tab. The colours are added by the workbook to make the plan easy to read; only the letters matter.")
    story += [p("The letters", H2), symbol_table(width),
              p("Letters can be capitals or lower case.", SMALL)]

    story += [p("Rules for a plan that works", H2),
              bullets([
                  "Every area of floor is closed in by <b>#</b> cells, including the corners.",
                  "A <b>D</b> or <b>W</b> sits in a straight piece of wall, never on a corner.",
                  "<b>S</b>, <b>X</b>, <b>P</b>, <b>E</b> and <b>T</b> go where floor would be. You do not need a dot as well.",
                  "Every room can be reached from <b>S</b> through doorways or up stairs.",
                  "Titles and notes are fine on the sheet if at least one empty row or column separates them from the plan.",
                  "No merged cells and no formulas inside the plan.",
              ]),
              p("Step 1: draw the plan", H2),
              steps([
                  "Open <b>All Levels.xlsx</b> and choose a level tab, or copy one to start a new level "
                  "(right-click the tab, <b>Move or Copy</b>, tick <b>Create a copy</b>) and rename it, for example <i>level 5</i>.",
                  "Draw the walls with <b>#</b>, then fill the rooms with <b>.</b>",
                  "Swap some wall cells for <b>D</b> (doorways) and <b>W</b> (windows).",
                  "Add one <b>S</b>, and the pickups, enemies and teleporters you want.",
                  "Look at the <b>Live checks</b> table on the README tab. It counts the S and X cells so you can see a mistake straight away.",
              ]),
              p("Step 2: save it as CSV", H2),
              steps([
                  "Click the tab of the level you want to save. CSV saves only the tab you are on.",
                  "Choose <b>File &gt; Save As</b> and pick <b>CSV UTF-8 (Comma delimited) (.csv)</b>.",
                  "Name it after the level, ending in its number: <b>level_1.csv</b>, <b>level_2.csv</b>, ...",
                  "Save it in the project's <b>Content/Levels</b> folder. If Excel warns about losing features, choose to keep the CSV format.",
                  "Repeat for each level tab. Keep the .xlsx as your master copy.",
              ]),
              p("The number on the end of the name matters: it is how a teleporter finds the level. "
                "<b>T2</b> looks for the plan called <b>level_2</b> in the same folder.", TIP),
              p("Step 3: bring it into Unreal", H2),
              steps([
                  "In Unreal, open the <b>Content Browser</b> and go to the <b>Levels</b> folder.",
                  "Drag the .csv file from Finder (or Explorer) <b>onto the Content Browser panel</b>. "
                  "It becomes a blue <b>Room Floor Plan</b> asset with the same name. "
                  "Copying the file into the folder outside Unreal is not enough.",
                  "Drag the Room Floor Plan asset from the Content Browser <b>into the level</b>. A <b>Room Level</b> appears, built from your plan.",
                  "Press <b>F</b> to frame it. Yellow discs show pickups, orange posts show enemies and blue discs show teleporters. These are only seen in the editor.",
              ]),
              p("If there is a mistake in the plan, the import stops and tells you the cell, for example "
                "<i>Cell H7: 'Q' is not a floor plan symbol</i>. Fix that cell, save the CSV and drag it in again.", TIP)]
    story += picture("unreal_level_top.jpg", width, 80 * mm,
                     "level_1 built in Unreal, seen from above with the roof off. It is the same way up as the sheet. "
                     "The green and red beacons are the start and the goal; the small discs and posts are pickups, enemies and the teleporter.")
    story += picture("unreal_level_angle.jpg", width * 0.8, 70 * mm, "The same level from the side. Each W is a window and each D is a doorway.")

    story += [p("Step 4: say what the pickups and enemies are", H2),
              p("Select the Room Level in the level and look at the <b>Details</b> panel, under <b>Rooms</b>."),
              table([["Setting", "What to put in it"],
                     ["Pickup Classes", "Add an entry for each kind of pickup. Entry 0 is used for every P1, entry 1 for every P2, and so on. For example entry 0 = BP_Coin. The list only offers Maze Pickup and Blueprints based on it (Maze Key is one)."],
                     ["Enemy Classes", "The same for enemies: entry 0 is E1, entry 1 is E2. The list only offers Maze Enemy and Blueprints based on it."],
                     ["Door Class", "Optional. An actor to put in every doorway, such as your own door Blueprint."],
                     ["Fit Doors To Doorways", "On by default. Stretches each door to fill its doorway, however wide the doorway is. Turn it off if your door sizes itself."],
                     ["Roof", "Tick it to put a roof on. Leave it off while you are building so you can see in."]],
                    [38 * mm, width - 38 * mm]),
              Spacer(1, 4 * mm),
              p("Press <b>Play</b>. You start on the <b>S</b> cell as a walking character, with a map of the level in the corner."),
              *picture("unreal_level_close.jpg", width * 0.8, 62 * mm,
                       "Inside the hall of level_1 in the editor. Orange posts mark enemies, and the blue disc at the far end is the T2 teleporter. "
                       "In the game these are replaced by your own pickups and enemies."),
              p("Step 5: link levels with teleporters", H2),
              steps([
                  "Import all your plans into the same Content Browser folder: <b>level_1</b>, <b>level_2</b>, <b>level_3</b>, ...",
                  "Put a <b>T2</b> in level 1 where the way on should be, a <b>T3</b> in level 2, and so on. Add a <b>T1</b> in level 2 if you want a way back.",
                  "Drag only <b>level_1</b> into your Unreal level. Walking onto a blue pad builds the next plan in the same place and puts you on its <b>S</b>.",
              ]),
              p("All the plans are built by the same Room Level, so they share its Pickup Classes and Enemy Classes. "
                "P1 is the same kind of pickup in every level.", TIP),
              p("Step 6: add floors and stairs", H2),
              p("A level can have more floors above the ground floor. They are all drawn on the same sheet, one under the other."),
              steps([
                  "Under the ground floor, type <b>FLOOR</b> in a cell on a row of its own. Everything below that row is the next floor up. "
                  "You can write <b>FLOOR 2</b> to remind yourself which it is. Add another <b>FLOOR</b> row for a third floor.",
                  "Draw the upper floor under that row, <b>in the same columns</b> as the ground floor, so the two sit exactly on top of each other. "
                  "The easy way: copy the ground floor's rows, paste them under the <b>FLOOR</b> row, then change the rooms.",
                  "On the <b>lower</b> floor, draw the stairs as a run of arrows that point uphill: <b>&gt;</b> climbs to the right on the sheet, "
                  "<b>&lt;</b> to the left, <b>^</b> up the sheet and <b>v</b> (a small letter v) down it.",
                  "Use <b>at least 4 arrows</b> in a row. Each arrow is one tile, and fewer would be too steep to walk up. "
                  "For wider stairs, draw the same run again in the next row.",
                  "Leave floor in front of the first arrow. On the floor above, there must be floor in the cell just past the last arrow: that is where you step off.",
                  "For a hole to look or drop through, type the letter <b>O</b> on the upper floor.",
              ]),
              p("You do not draw anything over the stairs. The cells above them are cut out of the upper floor for you, "
                "with a rail round the opening, whatever you typed there.", TIP),
              *picture("unreal_stairs.jpg", width * 0.8, 95 * mm,
                       "Top: the stairs in level_5, drawn as two rows of four arrows. Bottom: the same stairs from upstairs. "
                       "The opening and its rails are made for you."),
              p("Good to know:"),
              bullets([
                  "The whole level has <b>one S</b> and at most one <b>X</b>, on whichever floors you like.",
                  "Every floor needs its own walls. A pickup, enemy, door or window belongs to the floor it is drawn on.",
                  "Only the top floor gets a roof. The other floors have the floor above as their ceiling, with lights under it.",
                  "The map in the corner shows the floor you are standing on, and says which: <i>Floor 1 of 2</i>. "
                  "Stairs are drawn as short bars; faint bars are stairs that come up from the floor below.",
                  "Floors are 3.2 m apart: the Wall Height plus the thickness of a floor.",
              ]),
              p("<b>Content/Levels/level_5.csv</b> is a two-floor level to try: drag it into the Content Browser, then into a level."),
              p("Changing a plan later", H2),
              p("Edit the tab in Excel and save the CSV again over the old one. Unreal notices and re-imports the plan, "
                "and every level that uses it rebuilds. If nothing happens, right-click the Room Floor Plan asset and choose <b>Reimport</b>."),
              KeepTogether([p("If something goes wrong", H2),
              table([["What you see", "What to do"],
                     ["A DataTable Options window when you drag the CSV in", "Unreal did not recognise the file as a floor plan. Press Cancel and check the plan has walls, floor and only the letters in the table."],
                     ["A message naming a cell", "That cell has something that is not a floor plan letter. Fix it, save, and drag the CSV in again."],
                     ["Nothing appears on a P or E cell in the game", "There is no entry for that number in Pickup Classes or Enemy Classes. The Output Log says which."],
                     ["A pickup sits in the floor, or faces the wrong way", "In its Blueprint, hang the mesh on Visuals and move or turn Visuals. A pickup's touch area hangs on Visuals too, so it moves with the mesh. The pickup's own origin is the middle of the tile at floor level and cannot be moved. Maze Pickup, Maze Key, Maze Lock and Room Teleporter all have Visuals."],
                     ["A teleporter does nothing", "There is no plan with that number in the same folder. Check the name ends in the number, for example level_2."],
                     ["<i>The stairs on floor 1 are too steep to walk up</i>", "Floor Plan Problem on the Room Level says how many arrows the run needs. Add arrows to make it longer."],
                     ["<i>Part of the level cannot be reached from the start</i>", "A floor has no stairs up to it, or a room has no doorway. The level is still built, so you can look for the gap."],
                     ["Arrows turn into plain floor", "Stairs go on the floor they start from. Arrows on the top floor, or in a level with one floor, have nowhere to climb to."],
                     ["A message about stepping off, naming a cell", "On the floor above, the cell just past the last arrow is a wall or a hole. Make it floor."],
                     ["The level looks different from the sheet", "The top row of the sheet is the far side of the level. Use the map in the corner of the screen: it is the same way up as the sheet."]],
                    [62 * mm, width - 62 * mm])]),
              PageBreak()]

    # ----------------------------------------------------------------- Part 2
    story += [p("Part 2: Build your own level", H1),
              p("You do not have to use a floor plan. Build the level any way you like in Unreal: your own meshes, "
                "a landscape, several floors, anything. Then use <b>Level Markers</b> to add the same things the letters add: "
                "the start, the goal, pickups, enemies and teleporters."),
              HandBuiltDiagram(width * 0.6, 42 * mm),
              p("A level built by hand. Each circle is a Level Marker placed on the floor; one Level Setup says what P1, E1 and the rest are.", CAPTION)]
    story += picture("unreal_markers.jpg", width * 0.85, 56 * mm,
                     "Level Markers in a level made from plain boxes in the Unreal editor. Each marker shows its letters above it.")
    story += [p("The two actors", H2),
              table([["Actor", "How many", "What it is for"],
                     ["Level Marker", "One for each thing", "Stands for one letter. Put it on the floor where the thing should be and choose its Kind and Number."],
                     ["Level Setup", "One in the level", "Holds the Pickup Classes and Enemy Classes lists, the same as on a Room Level."]],
                    [32 * mm, 34 * mm, width - 66 * mm]),
              p("Both are in the <b>Place Actors</b> panel. Open it from <b>Window &gt; Place Actors</b> and type <i>Level</i> in its search box.", SMALL),
              p("Step 1: build the level", H2),
              p("Make the floors and walls however you like. Make sure there is a floor with collision wherever the player, pickups and enemies will be."),
              p("Step 2: add a Level Setup", H2),
              steps([
                  "Drag a <b>Level Setup</b> into the level. It can go anywhere; it is not seen in the game.",
                  "In its Details panel, add entries to <b>Pickup Classes</b> (entry 0 is P1, entry 1 is P2, ...).",
                  "Do the same for <b>Enemy Classes</b> (entry 0 is E1, entry 1 is E2, ...).",
              ]),
              p("Step 3: place the markers, one at a time", H2),
              p("Every marker is placed the same way. Start with the player's start so you can test straight away."),
              p("The start (S)", H3),
              steps([
                  "Open the <b>Place Actors</b> panel (<b>Window &gt; Place Actors</b>) and type <i>Level Marker</i> in its search box.",
                  "Drag <b>Level Marker</b> from the panel into the viewport and let go over the floor where the player should begin.",
                  "With the marker still selected, press <b>End</b>. It drops straight down onto the floor below it.",
                  "In the <b>Details</b> panel find the <b>Level Marker</b> section and set <b>Kind</b> to <b>Start</b>. "
                  "The marker turns green and shows <b>S</b> above it.",
                  "Press <b>E</b> for the rotate tool and turn the marker until its arrow points the way the player should face.",
                  "Press <b>Play</b>. You should begin on the marker. Press <b>Esc</b> to stop.",
              ]),
              p("A pickup (P1)", H3),
              steps([
                  "Drag another <b>Level Marker</b> onto the floor and press <b>End</b>.",
                  "A new marker is already a pickup with Number 1, so it shows <b>P1</b>. Leave <b>Kind</b> as <b>Pickup</b>.",
                  "For a different kind of pickup, change <b>Number</b> to 2. It shows <b>P2</b> and uses entry 1 of Pickup Classes.",
                  "To make more of the same, hold <b>Alt</b> and drag the marker with the move tool (<b>W</b>). A copy is left behind each time.",
              ]),
              p("An enemy (E1)", H3),
              steps([
                  "Place a marker and press <b>End</b>, then set <b>Kind</b> to <b>Enemy</b>. It turns orange and shows <b>E1</b>.",
                  "Set <b>Number</b> to choose which entry of Enemy Classes to use (1 is entry 0).",
                  "Turn the marker so its arrow points the way the enemy should face.",
              ]),
              p("A teleporter (T2)", H3),
              steps([
                  "Place a marker where the way out of the level should be and set <b>Kind</b> to <b>Teleporter</b>. It turns blue.",
                  "Set <b>Number</b> to the level it leads to. Number 2 shows <b>T2</b> and opens the map whose name ends in 2 (see Step 4).",
              ]),
              p("The goal (X)", H3),
              steps([
                  "Place a marker and set <b>Kind</b> to <b>End</b>. It turns red and shows <b>X</b>. The Number is not used.",
                  "Leave room around it: the player reaches the goal by walking onto the marker.",
              ]),
              p("Check your work", H3),
              bullets([
                  "Every marker shows its letters above it, in the same colours as the spreadsheet, and the letters turn to face you.",
                  "The <b>Outliner</b> lists every Level Marker. Click one there and press <b>F</b> to fly to it.",
                  "There is exactly one <b>S</b>. If there are several, the player starts on the first one found.",
                  "Press <b>Play</b>: pickups and enemies appear on their markers and a blue pad appears on each teleporter.",
              ]),
              p("If a pickup or enemy does not appear, its Number has no entry in the list on the Level Setup. "
                "The <b>Output Log</b> says which marker.", TIP),
              table([["Kind", "Letters", "What happens when the game starts"],
                     ["Start", "S", "The player is put here, facing the way the marker's arrow faces, as a walking character. Use one."],
                     ["End", "X", "The goal. Walking onto it fires the Goal Reached event (see below)."],
                     ["Pickup", "P1, P2, ...", "The pickup from Pickup Classes appears on the marker."],
                     ["Enemy", "E1, E2, ...", "The enemy from Enemy Classes appears just above the marker, facing the marker's way."],
                     ["Teleporter", "T1, T2, ...", "A blue pad appears. Walking onto it opens the map with that number."]],
                    [26 * mm, 26 * mm, width - 52 * mm]),
              Spacer(1, 3 * mm),
              p("For a one-off, set the marker's own <b>Actor Class</b>. It is used in place of the list on the Level Setup.", TIP),
              p("Step 4: link your maps with teleporters", H2),
              steps([
                  "Save each level as its own map, with a name that ends in the level number: <b>Level_1</b>, <b>Level_2</b>, <b>Level_3</b>.",
                  "In Level_1, place a Level Marker with Kind <b>Teleporter</b> and Number <b>2</b>.",
                  "Give Level_2 its own <b>Start</b> marker. When the player walks onto the pad in Level_1, Level_2 opens and they begin on its S.",
              ]),
              p("If your maps have other names, set <b>Teleport Level Prefix</b> on the Level Setup. With the prefix <i>Castle</i>, T2 opens the map called <i>Castle2</i>.", SMALL),
              p("Step 5: do something at the goal", H2),
              p("Nothing happens by itself when the player reaches X, so you decide. Make a Blueprint child of <b>Level Setup</b>, use it in your level, "
                "and add the <b>Goal Reached</b> event. From there you can show a message, open the next map or end the game. "
                "<b>Pickup Spawned</b> and <b>Enemy Spawned</b> events fire for each thing made, if you want to set them up."),
              p("Good to know", H2),
              bullets([
                  "If you forget the Level Setup, one with default settings is made when the game starts. The start, goal and teleporters still work; pickups and enemies then need the marker's own Actor Class.",
                  "The start and goal markers are seen in the game. Untick <b>Show Start And Goal In Game</b> on a marker to hide it. The other markers are only ever seen in the editor.",
                  "The map in the corner of the screen needs a floor plan or a maze, so it is not shown in a level built by hand.",
                  "You can mix the two ways: put Level Markers in a level that also has a Room Level. Keep to one S.",
              ]),
              PageBreak()]

    # ----------------------------------------------------------------- Controls
    story += [p("Controls and look settings", H1),
              p("Both kinds of level use the same walking character, and its controls need no setup."),
              table([["To do this", "Keyboard and mouse", "Gamepad or joystick"],
                     ["Walk", "W A S D or the arrow keys", "Left stick"],
                     ["Look around", "Move the mouse", "Right stick"],
                     ["Jump", "Space", "Bottom face button"],
                     ["Change view", "V", "Click the right stick in"],
                     ["Turn the view from above", "Q and E", "Left and right shoulder buttons"]],
                    [32 * mm, (width - 32 * mm) / 2, (width - 32 * mm) / 2]),
              p("Choosing the view", H2),
              p("The player can be seen four ways. In the views from outside the player has a body, so you can watch enemies chasing it."),
              table([["View", "What you see", "How it walks"],
                     ["First Person", "Through the player's eyes.", "W walks where you look."],
                     ["Third Person", "From behind the player. The mouse swings the camera round.", "W walks away from the camera; the player turns to the way it walks."],
                     ["Top Down", "Straight down from above.", "W walks up the screen. Q and E turn the view."],
                     ["Isometric", "From above and to one side, at an angle.", "W walks up the screen. Q and E turn the view."]],
                    [28 * mm, (width - 28 * mm) / 2, (width - 28 * mm) / 2]),
              bullets([
                  "<b>For the whole project:</b> in <b>Edit &gt; Project Settings &gt; Plugins &gt; Maze Generator</b>, set <b>View</b>. Every level starts in that view.",
                  "<b>While playing:</b> press <b>V</b> to move to the next view.",
                  "<b>For one character:</b> untick <b>Use Project View</b> on it and set its own <b>View</b>. Untick <b>Allow View Switching</b> to stop V changing it.",
                  "<b>From a Blueprint:</b> <b>Set View</b>, <b>Next View</b> and <b>Get View</b>, and the <b>On View Changed</b> event.",
              ]),
              p("In every view but first person, the roof and any floor above the player's head are hidden, so you can see down to the player; "
                "climb the stairs and the floor you reach comes back. A Room Level's roof and floors are already set up. In a level you build yourself, "
                "select your roof or ceiling and add the tag <b>hide_in_playback</b> under <b>Tags</b>, and give each part of an upper floor the tag "
                "<b>hide_above_in_playback</b>. Hidden parts still block, so nothing falls through. These are the same tags the Player Tracker uses."),
              p("Walls between the camera and the player open up in a soft circle, so the player and the enemies near it are always in view. "
                "Room Levels and Mazes do this by themselves. A wall needs the material <b>M_MazeWall</b> (in the Maze Generator plugin's Materials folder), "
                "or a material of your own with the <b>MF_MazeSeeThrough</b> function plugged into its Opacity Mask and its Blend Mode set to Masked. "
                "Untick <b>See Through Walls</b> on the character to turn it off; <b>See Through Size</b> sets how big the hole is."),
              p("The camera's distances, the isometric angle and the body's colour (<b>Body Color</b>) are on the character under "
                "<b>Maze Character &gt; View</b>. To give the player a mesh of your own, make a Blueprint child of Maze Character, add the mesh, "
                "and untick <b>Show Default Body</b>."),
              p("Your own player: BP_MazePlayer", H2),
              p("The player is a <b>Maze Character</b>, made in C++, so there is no asset to open. To change its settings and keep them, "
                "make a Blueprint child of it and tell the game mode to use that instead. This project already has one, "
                "<b>Content/Player/BP_MazePlayer</b>; these are the steps to make your own."),
              steps([
                  "In the Content Browser, open the folder to keep it in (for example <b>Player</b>), right-click and choose <b>Blueprint Class</b>.",
                  "Under <b>All Classes</b>, search for <b>MazeCharacter</b>, select it and click <b>Select</b>. Name the Blueprint <b>BP_MazePlayer</b>.",
                  "Open it and click <b>Class Defaults</b>. Under <b>Maze Character &gt; View</b>, change what you like, for example "
                  "<b>See Through Size</b> to 100 or <b>Body Color</b>. Click <b>Compile</b> and <b>Save</b>.",
                  "Open your game mode (in this project <b>Content/GameMode/MazeUIGameMode</b>) and click <b>Class Defaults</b>. "
                  "Set <b>Default Pawn Class</b> to <b>BP_MazePlayer</b>, then <b>Compile</b> and <b>Save</b>.",
                  "Press <b>Play</b>. Every level that uses this game mode now gives the player BP_MazePlayer.",
              ]),
              p("To try values before you keep them, press <b>F8</b> while playing, select the player in the Outliner and change them in Details. "
                "They go back when you stop.", TIP),
              p("A Room Level, Maze or Level Setup also has a <b>Player Character Class</b>, but it is only used when the game mode does not give the "
                "player a character that can walk. With a Maze game mode, set <b>Default Pawn Class</b> instead."),
              p("Changing how the view moves", H2),
              p("If looking around feels too fast, too slow or too twitchy, change it once for the whole project. "
                "You do not need a Blueprint, and every level uses the same settings."),
              steps([
                  "In Unreal choose <b>Edit &gt; Project Settings</b>.",
                  "In the list on the left, scroll down to <b>Plugins</b> and click <b>Maze Generator</b>.",
                  "Change a setting in the <b>Look</b> section. It is saved straight away.",
                  "Press <b>Play</b> to try it. Change one setting at a time so you can tell what it did.",
              ]),
              table([["Setting", "Default", "What it does"],
                     ["Mouse Sensitivity", "0.5", "How fast the mouse turns the view. Lower is slower."],
                     ["Stick Turn Rate", "90", "How fast the stick turns left and right when pushed all the way, in degrees per second. 90 is a quarter turn each second."],
                     ["Stick Look Up Rate", "50", "The same for looking up and down."],
                     ["Stick Dead Zone", "0.2", "How far the stick must be pushed before anything happens, from 0 to 1. Also used for walking."],
                     ["Stick Curve", "2", "1 makes the stick answer evenly. Higher numbers make small pushes gentler, for finer aiming. A full push is always full speed."],
                     ["Max Look Up / Max Look Down", "50 / 50", "How far the player can look up and down, in degrees. 90 is straight up or down."],
                     ["Invert Look Up Down", "off", "Swaps up and down, for the mouse and the stick."]],
                    [52 * mm, 20 * mm, width - 72 * mm]),
              p("If something feels wrong", H2),
              table([["What you see", "What to change"],
                     ["The view moves by itself with the stick at rest", "Raise Stick Dead Zone a little, for example to 0.3."],
                     ["The stick is too fast or too slow", "Lower or raise Stick Turn Rate and Stick Look Up Rate."],
                     ["Small movements are hard to control", "Raise Stick Curve to 3."],
                     ["The player can look too far up or down, or not far enough", "Change Max Look Up and Max Look Down."],
                     ["Up and down are the wrong way round", "Tick Invert Look Up Down."],
                     ["From above you only see your own roof or upper floor", "Tag it hide_in_playback (a roof) or hide_above_in_playback (an upper floor)."],
                     ["V does nothing", "Allow View Switching is unticked on the character."],
                     ["A wall hides the player", "It has a Wall Material of its own. Give it M_MazeWall, or add MF_MazeSeeThrough to that material."]],
                    [70 * mm, width - 70 * mm]),
              Spacer(1, 3 * mm),
              p("To give one character different settings from the rest, untick <b>Use Project Look Settings</b> on that character "
                "and fill in its own <b>Look</b> settings.", TIP),
              PageBreak()]

    # ----------------------------------------------------------------- Enemies, hits and pickups
    story += [p("Enemies, hits and pickups", H1),
              p('The player does not need to know what kinds of enemy or pickup are in the level. <b>Each thing tells the player what it does</b>, and the player only decides its own side. Add a new kind of enemy and the player is left exactly as it was.'),
              p('There are four base classes. Make a Blueprint child of each and change its numbers and its look.'),
              table([['Class', 'What it is', 'What it tells the player'],
                     ['Maze Character', 'The player. The levels already give you one.', '-'],
                     ['Maze Enemy', 'A walking enemy: a red capsule with its name and a health bar above it, until you give it a mesh. Put Blueprint children in Enemy Classes.', '<b>Take Hit</b> with its Attack Power when it touches the player.'],
                     ['Maze Projectile', 'A missile an enemy fires with its <b>Fire</b> node.', '<b>Take Hit</b> with its own Damage when it reaches the player.'],
                     ['Maze Pickup', 'A pickup. Put Blueprint children in Pickup Classes.', '<b>Collect</b>, passing itself with its Value and Special Power.']],
                    [34 * mm, 62 * mm, width - 96 * mm]),
              p("What the player has", H2),
              table([['On the player', 'What it is for'],
                     ['Take Hit (From, Damage, Description)', 'What enemies, missiles and traps call. Damage is from 0 to 1000. You do not override this.'],
                     ['Defend', 'Override to say how many points of a hit are blocked. Left alone it returns <b>Defence</b>.'],
                     ['Hit Taken', 'Runs after every hit with the damage, what was blocked and the health lost. Left alone it prints a message.'],
                     ['Collect (Pickup)', "Runs when a pickup is collected. Read the pickup's Value and Special Power here. Left alone it prints a message."],
                     ['Heal (Amount)', 'Gives health back. A health pickup calls this.'],
                     ['Died', 'Runs once when Health reaches 0. Left alone it prints a message.'],
                     ['Is Dead', 'True from when Health reaches 0 until Revive.'],
                     ['Can Move', 'Override to change when the player may walk and jump. Left alone it says no while dead. Looking around always works.'],
                     ['Revive (New Health)', 'Brings the player back with the health it started with, or New Health if given. Anything can call it. Then Revived runs.'],
                     ['Set Health', 'Sets Health directly. Reaching 0 kills, the same as a hit.'],
                     ['Get Health Fraction', 'Health from 0 to 1, for a Progress Bar in your own widget.']],
                    [62 * mm, width - 62 * mm]),
              Spacer(1, 3 * mm),
              table([['Setting', 'Starts as', 'What it does'],
                     ['Health', '100', 'A percentage. It can go above 100.'],
                     ['Max Health', '0', 'The most Heal can give. 0 means no limit.'],
                     ['Defence', '0', 'Points blocked from every hit, 0 to 1000.'],
                     ['Damage Per Health Point', '10', 'Points of damage that take 1 of health. At 10, an unblocked hit of 1000 takes 100.'],
                     ['Print Messages', 'on', 'Prints a line on screen for each event you have not overridden.']],
                    [48 * mm, 20 * mm, width - 68 * mm]),
              p("Step 1: make an enemy", H2), steps(['Make a Blueprint with <b>Maze Enemy</b> as its parent, for example BP_Rat.', 'Set <b>Attack Power</b> (0 to 1000) and <b>Attack Description</b>, for example 150 and Bite.', 'Give it a mesh, and add it to <b>Enemy Classes</b> on the Room Level or Level Setup.', 'Press Play and walk into it. A message says what hit you and how much health you lost. It attacks again every <b>Attack Cooldown</b> seconds while you stay in contact.']),
              p("Step 2: let the player defend", H2), steps(['Make a Blueprint with <b>Maze Character</b> as its parent and set it as the game mode\'s <b>Default Pawn Class</b> (see <b>Your own player: BP_MazePlayer</b>), or use BP_MazePlayer.', "In the Blueprint's Functions list choose <b>Override</b> and pick <b>Defend</b>.", 'Return how many points to block. For example return 500 if the player holds a shield, otherwise 0.', "To react to pickups, override <b>Collect</b> and add the pickup's <b>Value</b> to a score."]),
              p("Step 3: make a pickup that does something of its own", H2), steps(['Make a Blueprint with <b>Maze Pickup</b> as its parent, for example BP_Potion, and set its <b>Value</b> to 25.', 'Override <b>Apply To</b>. Cast <b>By Whom</b> to Maze Character and call <b>Heal</b> with the Value.', 'The potion now decides what it does. The player needed no change.']),
              p("Hitting an enemy", H2),
              p("An enemy has health of its own and is told about hits in the same way as the player. From whatever does the hitting "
                "(the player's sword, a trap, a missile), call <b>Take Hit</b> on the enemy with a damage from 0 to 1000. Its health bar goes "
                "down, and at 0 it dies and is removed. Override <b>Defend</b>, <b>Hit Taken</b> or <b>Died</b> on the enemy to change that. "
                "To hide the red capsule once the enemy has a mesh, untick <b>Show Default Body</b>."),
              p("A health bar on screen", H2),
              steps(["Make a Widget Blueprint (parent <b>User Widget</b>) and add a Progress Bar.",
                     "Bind the bar's <b>Percent</b>: <b>Get Owning Player Pawn</b> > <b>Cast To MazeCharacter</b> > <b>Get Health Fraction</b>. For the number itself, read <b>Health</b>.",
                     "Make a Blueprint with <b>Maze Game Mode</b> as its parent and set its <b>Player Widget Class</b> to your widget.",
                     "Choose that game mode in <b>World Settings > Game Mode Override</b>, or for every map in <b>Project Settings > Maps & Modes > Default GameMode</b>."]),
              p("The game mode puts the widget on screen once when the level starts, and it stays whatever happens to the player's character."),
              Spacer(1, 3 * mm),
              p("A missile works the same way as an enemy: make a Blueprint child of <b>Maze Projectile</b>, set its <b>Damage</b> and <b>Description</b>, and set it as the enemy's <b>Projectile Class</b>. Call <b>Fire</b> on the enemy, with the player as the target, whenever it should shoot.", TIP),
              PageBreak()]

    # ----------------------------------------------------------------- Doors, locks and keys
    story += [p("Doors, locks and keys", H1),
              p('A locked door is a door built on <b>Maze Lock</b> and a key built on <b>Maze Key</b>. The lock keeps the rules, and a <b>Maze Door Mover</b> does the opening, so there are no nodes to wire.'),
              p("The ready-made door", H2),
              p('The quickest door needs no Blueprint at all: <b>Maze Door</b> is a steel door in a frame, with a window, a handle and hinges. It is a Maze Lock with a Maze Door Mover already inside, so it stays shut until the right key is used and then swings open.')]
    story += picture("maze_door.jpg", width * 0.6, 90 * mm, 'The ready-made Maze Door, shut and open. The pane uses a glass material set on the door.')
    story += [steps(['Select the Room Level and set <b>Door Class</b> to <b>Maze Door</b>. Every doorway gets one, laid out to fit however wide the doorway is.', "To change it, make a Blueprint Class with <b>Maze Door</b> as its parent and use that as the Door Class instead. In its Class Defaults, under <b>Door</b>, set the colours, the window's size and height, which side the hinges are on, <b>Opening</b> (Swing, Slide Sideways or Slide Up) and <b>Leaves</b>: Single, Double, or Double If Wide for a pair of doors in wide doorways only.", 'For glass in the window, set <b>Glass Material</b> to a translucent material of your own. With none, the window is an open hole that still stops the player.', 'Set <b>Key Id</b> to match your key, as in step 2 below.']),
              p('Colours look a good deal lighter in a brightly lit level than in the colour picker, so choose darker than you think. To make your own door from a mesh instead, follow step 1.'),
              p("Step 1: make the door", H2),
              steps(['Make a Blueprint Class with <b>Maze Lock</b> as its parent, and name it <font face="Courier">BP_Door</font>.', 'Select <b>Visuals</b> and add a <b>Static Mesh</b> under it. Set its mesh to the engine <b>Cube</b>. Do not size it: the level stretches it to fill each doorway.', 'Select that mesh and add a <b>Maze Door Mover</b> under it. Left alone it swings the door a quarter turn round its left edge.', 'In Class Defaults, set <b>Key Id</b> to a name, for example <font face="Courier">Gold</font>.', 'Select the Room Level and set <b>Door Class</b> to <font face="Courier">BP_Door</font>. Every <font face="Courier">D</font> in the plan now gets this door.']),
              p("Step 2: make the key", H2),
              steps(['Make a Blueprint Class with <b>Maze Key</b> as its parent, and name it <font face="Courier">BP_GoldKey</font>.', 'Add a mesh under <b>Visuals</b>, and raise Visuals so the key sits above the floor.', 'Set its <b>Key Id</b> to <font face="Courier">Gold</font>, exactly as on the door.', "Add it to the Room Level's <b>Pickup Classes</b> and type its number in the plan: <font face='Courier'>P1</font> for the first entry."]),
              p("Walking into the key puts it on the player's key ring. Walking up to the door tries every key on the ring, and if one fits the door opens."),
              p("Other ways to open", H2),
              p("Change <b>Mode</b> on the Maze Door Mover. Closing is always the same movement backwards."),
              table([['Mode', 'What it does', 'Settings to try'], ['Rotate', 'Swings round a hinge.', '<b>Hinge</b>: Left, Right, Top or Bottom. <b>Angle</b>: 90, or -90 to swing the other way. <b>Axis</b> Y with the hinge at the top lifts like a garage door.'], ['Slide', 'Slides out of the way.', "<b>Direction</b>: Up, Down, Left or Right. <b>Distance</b> 0 slides by the door's own size."], ['Scale', 'Shrinks away to nothing.', 'Tick <b>Shrink X</b>, <b>Y</b> or <b>Z</b>. <b>Shrink Towards</b> Bottom sinks it into the floor.']], [width * 0.14, width * 0.28, width * 0.58]),
              p("Good to know", H2),
              bullets(['<b>One key opens one door.</b> The lock has <b>Consume Key</b> ticked, so the key is used up. Untick it on the door to let one key open every door.', '<b>Sounds and scores.</b> Select the mover and press <b>+</b> beside an event to get it in the graph. <b>On Started Opening</b> and <b>On Started Closing</b> fire as the door sets off, which is the moment for a sound. <b>On Opened</b> and <b>On Closed</b> fire when it has finished.', '<b>No key in the player\'s hand.</b> Add <b>Event Unlock Failed</b> to the door and print a message such as "You need the gold key".', '<b>It never opens into the player.</b> A swinging door opens away from whoever unlocked it, from either side. To always swing one way, untick <b>Open Away From Opener</b> on the mover.', '<b>Not only for locks.</b> Put a mover under any mesh and call <b>Open</b>, <b>Close</b> or <b>Toggle</b> on it yourself.']),
              PageBreak()]

    # ----------------------------------------------------------------- Player Tracker
    story += [p("Player Tracker: record and replay a run", H1),
              p("The <b>Player Tracker</b> plugin records where the player goes and what they do, and plays it back. "
                "Use it to see how your level is really played: where players wander, how long they take, "
                "what they find and in what order. It works with both kinds of level, and in your own projects too.")]
    story += picture("Plugins/PlayerTracker/Docs/playback_follow.jpg", width * 0.85, 66 * mm,
                     "Playback in the Follow view. A blue ghost walks the recorded path leaving a trail, a yellow marker appears "
                     "at each event, and the window lists the events with their times. The roof is hidden while it plays.")
    story += [p("The four nodes", H2),
              p("Right-click in any Blueprint graph and type the name. There is nothing to place in the level."),
              table([["Node", "When to call it", "What it does"],
                     ["Start Tracking", "The player's Event BeginPlay", "Starts recording where the player goes."],
                     ["Record Event", "Wherever something happens", "Writes down a name and details, stamped with the time and the place."],
                     ["Stop Tracking", "When the run is over", "Stops recording."],
                     ["Play Back", "When you want to watch", "Replays the path and the events in the level."]],
                    [32 * mm, 50 * mm, width - 82 * mm]),
              p("Step 1: start tracking", H2),
              steps([
                  "Open your player Blueprint (or the Level Blueprint).",
                  "From <b>Event BeginPlay</b>, drag out a wire and add <b>Start Tracking</b>.",
                  "Leave <b>Actor</b> empty. Empty means <i>follow the player</i>.",
                  "Tick <b>Save To Disk</b> to keep the run to watch another day.",
                  "Type a <b>Session Name</b> if you want one, such as <i>Playtest 3</i>. It is kept with the run so you can find it again.",
              ]),
              KeepTogether([p("Step 2: record events", H2),
              p("Add <b>Record Event</b> wherever something worth knowing happens, in any Blueprint: the player, a door, a key, an enemy."),
              table([["Pin", "What to put in it", "Example"],
                     ["Name", "A short name for what happened", "Opened door"],
                     ["Details", "Anything else worth saying. May be empty", "North door"],
                     ["Where", "The actor it happened at. Leave empty to use where the player is", "Self, in the door's Blueprint"]],
                    [22 * mm, width - 82 * mm, 60 * mm])]),
              p("Step 3: stop and play back", H2),
              steps([
                  "Decide what ends the run: reaching the goal, a key press, a timer.",
                  "From that event add <b>Stop Tracking</b>, then <b>Play Back</b>.",
                  "Choose a <b>Speed</b> (1 is the speed it was recorded at) and a <b>View</b>.",
              ]),
              table([["View", "What you see"],
                     ["Follow", "The camera follows the ghost from above and behind. The player cannot move until playback ends."],
                     ["Top Down", "The camera looks straight down on the ghost. The player cannot move until playback ends."],
                     ["Player View", "You keep your own view and can walk about while the ghost replays."]],
                    [28 * mm, width - 28 * mm]),
              Spacer(1, 3 * mm),
              p("Playback closes itself a few seconds after the end and gives the player their view back.", SMALL)]
    story += picture("Plugins/PlayerTracker/Docs/playback_top_down.jpg", width * 0.8, 44 * mm,
                     "The same run in the Top Down view, replayed from disk.")
    story += [p("Keeping runs and finding them again", H2),
              p("With <b>Save To Disk</b> ticked, each run is written to its own file as it is played, in the project's "
                "<b>Saved/PlayerTracker</b> folder. Open the level it was recorded in and use <b>Play Back From Disk</b> to watch it; "
                "leave <b>File Name</b> empty for the newest run."),
              p("Every run carries ids so runs can be told apart, even when they come from many computers."),
              table([["Id", "What it identifies", "When a new one is made"],
                     ["Player Id", "The player", "Once on each computer, then kept."],
                     ["Session Id", "One launch of the game", "Each time the game starts, or each Play in the editor."],
                     ["Run Id", "One run, from Start Tracking to Stop Tracking", "Every run."]],
                    [26 * mm, 72 * mm, width - 98 * mm]),
              Spacer(1, 3 * mm),
              p("The ids are random and say nothing about who the player is. To keep a real name too, set <b>Player Name</b> "
                "on the tracker (from <b>Get Player Tracker</b>) before Start Tracking.", SMALL),
              p("<b>Find Saved Runs</b> searches the saved runs. Right-click its Query pin, choose <b>Split Struct Pin</b>, and fill in "
                "only the parts you care about: a Player Id, a Session Id or Session Name, a level, or part of an event name such as "
                "<i>key</i>. Connect a result's <b>Name</b> to Play Back From Disk to watch that run."),
              p("Roofs and ceilings", H2),
              p("A roof would hide the ghost from above. In the Follow and Top Down views, anything with the tag "
                "<b>hide_in_playback</b> is hidden while playback runs and shown again afterwards. A Room Level's roof already has the tag. "
                "For your own roof or ceiling, select it and add <b>hide_in_playback</b> under <b>Tags</b> in the Details panel."),
              p("In a level with more than one floor, the floors above the ghost would hide it too. A part with the tag "
                "<b>hide_above_in_playback</b> is hidden only while it is higher than the ghost, and comes back as the ghost climbs up to it. "
                "A Room Level's upper floors already have the tag. For a floor you built yourself, put the tag on each of its components, placed at that floor's height."),
              p("Trying it without a Blueprint", H2),
              p("While playing, press <b>/</b> to open the console (or <b>F6</b>; on a Mac the F keys need <b>fn</b> held, so <b>fn+F6</b>) and type a command. In the editor you can also type in the "
                "<b>Cmd</b> box at the bottom of <b>Window &gt; Output Log</b>; press <b>Shift+F1</b> first to free the mouse."),
              table([["Command", "What it does"],
                     ["Tracker.Start", "Start tracking the player."],
                     ["Tracker.Start save Playtest 3", "Start tracking, keep the run on disk, and name the session Playtest 3."],
                     ["Tracker.Event Found key", "Record an event called Found key."],
                     ["Tracker.Stop", "Stop tracking."],
                     ["Tracker.Play", "Play back."],
                     ["Tracker.PlayFile", "Play back the newest run on disk."],
                     ["Tracker.List", "List the runs on disk in the Output Log."]],
                    [58 * mm, width - 58 * mm]),
              p("If something goes wrong", H2),
              table([["What you see", "What to do"],
                     ["Play Back does nothing", "The Output Log says nothing was recorded in this level. Call Start Tracking first, in this level."],
                     ["The ghost seems to be in the wrong place", "You are looking at a roof from an angle. Give the roof the hide_in_playback tag."],
                     ["Play Back From Disk shows nothing", "The run was recorded in another level. Open that level and try again."],
                     ["The level changes during playback", "After a teleporter the run carries on in another floor plan, so playback changes the floor plan as the ghost goes and puts the level back at the end."],
                     ["A Tracking or Playback pill is at the top of the screen", "It shows that a run is being recorded or replayed. Untick Show Status to hide it."],
                     ["The first level is missing after a teleporter", "Start Tracking was called again in the next level. Call it once, or untick Clear Recording."],
                     ["/ and F6 do nothing in your own project", "Add a key in Project Settings > Engine > Input > Console Keys."]],
                    [62 * mm, width - 62 * mm]),
              Spacer(1, 3 * mm),
              p("Every node and setting, and how to add the plugin to your own project, is in <b>Plugins/PlayerTracker/README.md</b>.", SMALL),
              PageBreak()]

    # ----------------------------------------------------------------- Hunters
    story += [p("Hunters: enemies that come looking for you", H1),
              p("The <b>Hunter</b> plugin gives enemies senses and a mind of their own. A hunter <b>sees</b>, <b>hears</b> and <b>feels</b> "
                "the player, then <b>finds its way</b> to them round walls, through doors and up stairs, using <b>A*</b>. No two hunters are alike: "
                "a dim one forgets you the moment you turn a corner, a cunning one remembers where it last saw you, searches round there, and "
                "comes at you from the other side of its friends. It works in Room Levels, Mazes and levels you build by hand, with nothing to place in the level.")]
    story += picture("Plugins/Hunter/Docs/hunters_thinking.jpg", width, 60 * mm,
                     "Three hunters have just seen the player. Each says what it is thinking above its head, and the red lines are the routes they have planned.")
    story += [p("Step 1: make a hunter", H2),
              steps([
                  "Open your enemy Blueprint: a child of <b>Maze Enemy</b>, or any Character.",
                  "In <b>Components</b>, click <b>Add</b> and add a <b>Hunter Senses</b>. This is what it notices with.",
                  "Add a <b>Hunter Seeker</b>. This is what it does about it.",
                  "Select the Hunter Seeker and set <b>Profile</b> to <b>HP_Dim</b>, <b>HP_Average</b> or <b>HP_Cunning</b>. If they are not in the list, "
                  "tick <b>Show Plugin Content</b> in the Content Browser's settings.",
                  "Tick <b>Show Thought</b>, compile and play.",
              ]),
              p("That is all. It stands about until it sees or hears you, chases you, searches when it loses you, and goes home when it gives up. "
                "A Maze Enemy attacks by itself when it touches you. If one gets in your way, walk into it: you shove it aside."),
              p("Step 2: choose how clever", H2),
              table([["", "Dim", "Average", "Cunning"],
                     ["Sees", "not far, a narrow view", "normal", "far, a wide view"],
                     ["Reacts", "slowly", "in a moment", "at once"],
                     ["Out of sight", "forgets you at once", "remembers 5 seconds and searches", "remembers 20 seconds and searches widely"],
                     ["Its route", "wanders off the best way, plans only a little", "some way of its own", "the best way, round the far side of other hunters"]],
                    [26 * mm, (width - 26 * mm) / 3, (width - 26 * mm) / 3, (width - 26 * mm) / 3]),
              p("To make your own, duplicate a profile and change its numbers. Hunters that share a profile still take different routes: each has its own taste in routes."),
              p("Step 3: let the player be heard", H2),
              steps([
                  "Open your player Blueprint and add a <b>Hunter Target</b> component.",
                  "Now running makes footsteps hunters can hear. Moving slowly is sneaking, and silent.",
                  "Lower its <b>Visibility</b> to make the player harder to see: crouching, in the dark, under a cloak.",
              ]),
              p("Anything else can make a noise with the <b>Report Noise</b> node: a door slamming, a dropped coin, a shot. The noise does not know "
                "who is listening. Each hunter decides for itself whether it heard it."),
              KeepTogether([p("What a hunter is thinking", H2),
              table([["It thinks", "Because"],
                     ["Nothing to do.", "Nothing to hunt. Set When Idle to make it wander or patrol instead."],
                     ["What was that?", "It has just seen something, and is taking it in."],
                     ["I can see you!", "It is chasing you."],
                     ["You were here a moment ago...", "It lost sight of you and is going to where you were."],
                     ["I heard footsteps over there.", "It is going to look."],
                     ["Where are you hiding?", "It is searching round where it lost you."],
                     ["Never mind.", "It has given up, and will go home."],
                     ["That way's shut. Another way, then.", "A locked door or something else is in its way."]],
                    [62 * mm, width - 62 * mm])]),
              p("On the Hunter Seeker, tick <b>Show Route</b> to see its route and <b>Show Search</b> to watch A* at work. "
                "On the Hunter Senses, tick <b>Show Senses</b> to see what it can see and hear."),
              p("Doors and levels", H2),
              bullets([
                  "<b>Doors.</b> A hunter asks a <b>Maze Door</b> in its way whether it may pass. A locked door says no and the hunter goes another way; "
                  "an unlocked one opens. For your own door, give its Blueprint a function called <b>HunterCanPass</b> with an Actor input and a Boolean output.",
                  "<b>Levels.</b> Room Levels and Mazes tell hunters whenever their walls change. If your own Blueprint moves walls, call "
                  "<b>Tell Hunters Level Changed</b> afterwards.",
              ]),
              p("Trying it without a Blueprint", H2),
              p("Open the console with <b>/</b> (or <b>fn+F6</b> on a Mac) and type a command."),
              table([["Command", "What it does"],
                     ["Hunter.ShowGrid", "Show where hunters think they can walk."],
                     ["Hunter.ShowPath", "Plan a route from you to where you are looking, and draw it with every cell A* looked at."],
                     ["Hunter.ShowPath 1 7", "The same, with route personality 1 and taste number 7. Try other numbers for other routes."]],
                    [42 * mm, width - 42 * mm]),
              KeepTogether([p("If something goes wrong", H2),
              table([["What you see", "What to do"],
                     ["Nothing happens when it sees you", "It needs both a Hunter Senses and a Hunter Seeker."],
                     ["It never sees you", "Its view may be blocked, or you are out of range. Tick Show Senses to see its cone."],
                     ["It walks into a wall", "Type Hunter.ShowGrid. If the floor there has no dots, the grid thinks nobody can stand there."],
                     ["It stands still saying \"Got you!\"", "It has caught you, and stands there rather than pinning you to the wall."],
                     ["It stops at a door", "The door is locked. Unlock it, or give the hunter another way."],
                     ["They all take the same route", "Raise Route Variety in the profile."]],
                    [62 * mm, width - 62 * mm])]),
              Spacer(1, 3 * mm),
              p("Every setting, node and the A* code itself are described in <b>Plugins/Hunter/README.md</b>.", SMALL),
              PageBreak()]

    # ----------------------------------------------------------------- Part 3
    story += [p("Part 3: Quick reference", H1),
              p("The letters", H2), symbol_table(width),
              p("Room Level settings (floor plan levels)", H2),
              table([["Setting", "Default", "What it does"],
                     ["Floor Plan", "none", "The Room Floor Plan asset to build."],
                     ["Pickup Classes / Enemy Classes", "empty", "What P1, P2, ... and E1, E2, ... are. Entry 0 is number 1."],
                     ["Teleport Floor Plans", "empty", "Where T1, T2, ... go, if you do not want to go by name. Needed for a packaged game."],
                     ["Door Class", "none", "An actor to put in every doorway."],
                     ["Fit Doors To Doorways", "on", "Stretches each door to fill its doorway."],
                     ["Roof", "off", "Adds a roof, with lights under it."],
                     ["Light Brightness / Light Color", "40 / white", "The lights under the roof: how bright they are, and their colour. Pick a warm or cool colour to suit the sky."],
                     ["Wall Thickness", "25", "How thick the walls are built. 100 fills the whole cell."],
                     ["Wall Height / Door Height", "300 / 220", "In Unreal units (centimetres)."],
                     ["Window Bottom / Window Top", "100 / 220", "The height of the opening in a window."],
                     ["Stair Rails / Stair Rail Height", "on / 100", "Rails round the opening where stairs come up through a floor."],
                     ["Step Height", "20", "How tall each step looks. The player walks on a smooth slope under the steps, so any height is easy to climb."],
                     ["Use Maze Character", "on", "Gives the player a walking character on the S cell."],
                     ["Show Map", "on", "Puts a map of the level in the corner of the screen."]],
                    [58 * mm, 22 * mm, width - 80 * mm]),
              KeepTogether([p("Level Setup settings (levels you build yourself)", H2),
              table([["Setting", "Default", "What it does"],
                     ["Pickup Classes / Enemy Classes", "empty", "What P1, P2, ... and E1, E2, ... markers are. Entry 0 is number 1."],
                     ["Teleport Level Prefix", "empty", "The start of the name of the map a T marker opens. Empty uses this map's name without its number."],
                     ["Move Player To Start", "on", "Puts the player on the S marker when the game starts."],
                     ["Use Maze Character", "on", "Gives the player a walking character if they are not one already."],
                     ["Player Character Class", "Maze Character", "Your own character Blueprint, used only when the game mode does not give the player a walking character. Otherwise set the game mode's Default Pawn Class."]],
                    [58 * mm, 28 * mm, width - 86 * mm])]),
              Spacer(1, 3 * mm),
              p("More detail on every setting and Blueprint node is in <b>Plugins/MazeGenerator/README.md</b>.", SMALL)]

    # ----------------------------------------------------------------- Class design
    story += [PageBreak(), p("Part 4: Class design", H1)]
    story += design_story(width, {"BODY": BODY, "SMALL": SMALL, "H2": H2, "H3": H3, "TIP": TIP, "table": table})

    def footer(canvas, document):
        canvas.setFont("Helvetica", 8)
        canvas.setFillColor(colors.HexColor("#777777"))
        canvas.drawString(margin, 11 * mm, "Level Building Guide")
        canvas.drawRightString(page_width - margin, 11 * mm, "Page %d" % document.page)

    document = SimpleDocTemplate(OUTPUT, pagesize=A4, leftMargin=margin, rightMargin=margin, topMargin=18 * mm,
                                 bottomMargin=18 * mm, title="Level Building Guide", author="Maze Generator plugin")
    document.build(story, onFirstPage=lambda c, d: None, onLaterPages=footer)
    print("Wrote", OUTPUT)


if __name__ == "__main__":
    build()
