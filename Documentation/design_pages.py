"""Turns "Class Design.md" into pages for the PDF guide.

build_guide.py calls design_story(). The text is read from the Markdown file, so the two stay in step:
edit Class Design.md and run build_guide.py again.

The Markdown file draws its diagrams with Mermaid, which a web page can show but a PDF cannot. So the
diagrams are drawn again here from the same Mermaid text. Sequence diagrams lay themselves out. Class
diagrams and flow charts need to be told where each box goes: see LAYOUTS at the bottom, one entry per
diagram in the order they appear. A box with no place in its layout is left out.
"""
import math
import os
import re

from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.units import mm
from reportlab.pdfbase.pdfmetrics import stringWidth
from reportlab.platypus import Flowable, KeepTogether, ListFlowable, ListItem, Paragraph, Preformatted, Spacer

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, "Class Design.md")

INK = colors.HexColor("#1f3a5f")
FILL = colors.HexColor("#f4f8fc")
BAND = colors.HexColor("#dfe8f3")
GROUP = colors.HexColor("#fbfbf6")
NOTE = colors.HexColor("#fff6d6")
GREY = colors.HexColor("#666666")


def spaced(name):
    """MazeGrid -> Maze Grid, so a box reads the way the text does."""
    return re.sub(r"(?<=[a-z])(?=[A-Z])", " ", name)


def wrap(text, font, size, max_width):
    """Breaks text into lines no wider than max_width."""
    lines, line = [], ""
    for word in re.findall(r"\S+\s*", text):
        if line and stringWidth((line + word).rstrip(), font, size) > max_width:
            lines.append(line.rstrip())
            line = word
        else:
            line += word
    if line.strip():
        lines.append(line.rstrip())
    return lines or [""]


# --------------------------------------------------------------------------------------- reading Mermaid

def parse_graph(lines):
    """Reads a Mermaid classDiagram or flowchart into boxes, edges, groups and notes."""
    boxes, edges, groups, notes, order = {}, [], [], [], []

    def box(name):
        if name not in boxes:
            boxes[name] = {"title": spaced(name), "sub": "", "lines": []}
            order.append(name)
        return boxes[name]

    current, group = None, None
    for raw in lines[1:]:
        line = raw.strip()
        if not line or line.startswith("direction"):
            continue
        if current is not None:
            if line == "}":
                current = None
            elif line.startswith("<<"):
                boxes[current]["sub"] = line.strip("<>")
            else:
                boxes[current]["lines"].append(line)
            continue
        match = re.match(r"class (\w+)\s*\{", line)
        if match:
            current = match.group(1)
            box(current)
            continue
        match = re.match(r"class (\w+)$", line)
        if match:
            box(match.group(1))
            continue
        match = re.match(r'note for (\w+) "(.*)"', line)
        if match:
            notes.append((match.group(1), match.group(2).replace("<br/>", " ")))
            continue
        match = re.match(r'subgraph (\w+)\["(.*)"\]', line)
        if match:
            group = {"title": match.group(2), "members": []}
            groups.append(group)
            continue
        if line == "end":
            group = None
            continue
        match = re.match(r'(\w+)\["([^"]*)"\]$', line)
        if match:   # A flow chart node: the first line of its label is the title.
            parts = match.group(2).split("<br/>")
            entry = box(match.group(1))
            entry["title"], entry["lines"] = parts[0], parts[1:]
            if group:
                group["members"].append(match.group(1))
            continue
        # Flow chart links, which may give a node its label as they go.
        match = re.match(r'(\w+)(?:\["([^"]*)"\])?\s*(-->|-\.\s*"([^"]*)"\s*\.->)\s*(\w+)(?:\["([^"]*)"\])?$', line)
        if match:
            for name, label in ((match.group(1), match.group(2)), (match.group(5), match.group(6))):
                entry = box(name)
                if label:
                    parts = label.split("<br/>")
                    entry["title"], entry["lines"] = parts[0], parts[1:]
            dashed = match.group(3).startswith("-.")
            edges.append({"a": match.group(1), "b": match.group(5), "kind": "uses" if dashed else "flow",
                          "label": (match.group(4) or "").replace("<br/>", " ")})
            continue
        # Class diagram links.
        match = re.match(r"(\w+)\s*(<\|--|o--|\.\.>)\s*(\w+)(?:\s*:\s*(.*))?$", line)
        if match:
            kind = {"<|--": "inherit", "o--": "has", "..>": "uses"}[match.group(2)]
            box(match.group(1))
            box(match.group(3))
            edges.append({"a": match.group(1), "b": match.group(3), "kind": kind, "label": match.group(4) or ""})
    return {"boxes": boxes, "edges": edges, "groups": groups, "notes": notes, "order": order}


def parse_sequence(lines):
    people, steps = [], []
    for raw in lines[1:]:
        line = raw.strip()
        match = re.match(r"participant (\w+) as (.*)", line)
        if match:
            people.append((match.group(1), match.group(2)))
            continue
        match = re.match(r"Note over ([\w,]+): (.*)", line)
        if match:
            steps.append(("note", match.group(1).split(","), match.group(2)))
            continue
        match = re.match(r"loop (.*)", line)
        if match:
            steps.append(("loop", None, match.group(1)))
            continue
        if line == "end":
            steps.append(("endloop", None, ""))
            continue
        match = re.match(r"(\w+)(-->>|->>)(\w+): (.*)", line)
        if match:
            steps.append(("reply" if match.group(2) == "-->>" else "call", (match.group(1), match.group(3)), match.group(4)))
    return people, steps


# --------------------------------------------------------------------------------------- drawing

class GraphDiagram(Flowable):
    """Boxes joined by lines: a class diagram or a flow chart."""

    TITLE, TEXT, PAD = 8.0, 7.0, 3.0

    def __init__(self, graph, layout, width):
        super().__init__()
        self.graph, self.width = graph, width
        self.columns = layout["columns"]
        self.places = layout["places"]
        self.box_width = min(layout.get("box", 0.76) * width / self.columns, width)
        self.gap = layout.get("gap", 11 * mm)
        self.measure()

    def lines_for(self, name):
        entry = self.graph["boxes"][name]
        inner = self.box_width - 2 * self.PAD
        title = wrap(entry["title"], "Helvetica-Bold", self.TITLE, inner)
        body = []
        for line in entry["lines"]:
            body += wrap(line, "Helvetica", self.TEXT, inner)
        return title, entry["sub"], body

    def measure(self):
        self.sizes = {}
        for name in self.places:
            title, sub, body = self.lines_for(name)
            head = len(title) * (self.TITLE + 2) + (self.TEXT + 1.5 if sub else 0) + 2 * self.PAD
            self.sizes[name] = (head, head + (len(body) * (self.TEXT + 2) + 2 * self.PAD if body else 0))
        rows = sorted({place[1] for place in self.places.values()})
        heights = {row: max(self.sizes[n][1] for n, place in self.places.items() if place[1] == row) for row in rows}
        self.group_pad = 5 * mm if self.graph["groups"] else 0
        top, self.row_top = self.group_pad + (4 * mm if self.graph["groups"] else 0), {}
        for row in rows:
            self.row_top[row] = top
            top += heights[row] + self.gap
        self.height = top - self.gap + self.group_pad
        self.rects = {}
        usable = self.width - self.box_width - 2 * self.group_pad
        for name, (column, row) in self.places.items():
            x = self.group_pad + (usable * column / (self.columns - 1) if self.columns > 1 else usable / 2)
            # Boxes in a row sit with their middles level.
            y = self.row_top[row] + (heights[row] - self.sizes[name][1]) / 2
            self.rects[name] = (x, y, self.box_width, self.sizes[name][1])

    def wrap(self, available_width, available_height):
        return self.width, self.height

    def flip(self, y):
        return self.height - y

    @staticmethod
    def edge_point(rect, towards):
        """Where a line from the middle of rect towards a point leaves the box."""
        x, y, w, h = rect
        cx, cy = x + w / 2, y + h / 2
        dx, dy = towards[0] - cx, towards[1] - cy
        if dx == 0 and dy == 0:
            return cx, cy
        scale = min((w / 2) / abs(dx) if dx else 1e9, (h / 2) / abs(dy) if dy else 1e9)
        return cx + dx * scale, cy + dy * scale

    def draw(self):
        c = self.canv
        # Groups go underneath.
        for group in self.graph["groups"]:
            members = [self.rects[m] for m in group["members"] if m in self.rects]
            if not members:
                continue
            left = min(r[0] for r in members) - self.group_pad * 0.8
            right = max(r[0] + r[2] for r in members) + self.group_pad * 0.8
            top = min(r[1] for r in members) - self.group_pad * 0.8 - 4 * mm
            bottom = max(r[1] + r[3] for r in members) + self.group_pad * 0.8
            c.setStrokeColor(colors.HexColor("#b9c4d1"))
            c.setFillColor(GROUP)
            c.setLineWidth(0.6)
            c.roundRect(left, self.flip(bottom), right - left, bottom - top, 4, stroke=1, fill=1)
            c.setFillColor(GREY)
            c.setFont("Helvetica-Bold", 7.5)
            c.drawString(left + 5, self.flip(top + 9), group["title"])

        # Lines, drawn before the boxes so the boxes cover their ends cleanly.
        pairs = {}
        for edge in self.graph["edges"]:
            if edge["a"] in self.rects and edge["b"] in self.rects:
                pairs.setdefault(frozenset((edge["a"], edge["b"])), []).append(edge)
        labels = []
        for shared in pairs.values():
            for index, edge in enumerate(shared):
                self.draw_edge(c, edge, (index - (len(shared) - 1) / 2) * 11, labels)

        for name, (x, y, w, h) in self.rects.items():
            title, sub, body = self.lines_for(name)
            head = self.sizes[name][0]
            c.setStrokeColor(INK)
            c.setLineWidth(0.8)
            c.setFillColor(FILL)
            c.rect(x, self.flip(y + h), w, h, stroke=1, fill=1)
            c.setFillColor(BAND)
            c.rect(x, self.flip(y + head), w, head, stroke=1, fill=1)
            c.setFillColor(INK)
            c.setFont("Helvetica-Bold", self.TITLE)
            text_y = y + self.PAD + self.TITLE - 1
            for line in title:
                c.drawCentredString(x + w / 2, self.flip(text_y), line)
                text_y += self.TITLE + 2
            if sub:
                c.setFont("Helvetica-Oblique", self.TEXT - 0.5)
                c.setFillColor(GREY)
                c.drawCentredString(x + w / 2, self.flip(text_y - 1), sub)
            c.setFillColor(colors.black)
            c.setFont("Helvetica", self.TEXT)
            text_y = y + head + self.PAD + self.TEXT - 1
            for line in body:
                c.drawString(x + self.PAD, self.flip(text_y), line)
                text_y += self.TEXT + 2

        # Labels last, on a white patch, so a line never runs through the words.
        for x, y, text, room in labels:
            lines = wrap(text, "Helvetica-Oblique", 6.5, room)
            width = max(stringWidth(line, "Helvetica-Oblique", 6.5) for line in lines) + 4
            top = y - len(lines) * 7.5 / 2
            c.setFillColor(colors.white)
            c.rect(x - width / 2, self.flip(top + len(lines) * 7.5 + 1), width, len(lines) * 7.5 + 2, stroke=0, fill=1)
            c.setFillColor(GREY)
            c.setFont("Helvetica-Oblique", 6.5)
            for number, line in enumerate(lines):
                c.drawCentredString(x, self.flip(top + 6 + number * 7.5), line)

    def draw_edge(self, c, edge, offset, labels):
        ra, rb = self.rects[edge["a"]], self.rects[edge["b"]]
        ca = (ra[0] + ra[2] / 2, ra[1] + ra[3] / 2)
        cb = (rb[0] + rb[2] / 2, rb[1] + rb[3] / 2)
        length = math.hypot(cb[0] - ca[0], cb[1] - ca[1]) or 1
        # Two lines between the same pair of boxes are moved apart.
        if abs(ca[1] - cb[1]) > abs(ca[0] - cb[0]):
            shift = (offset, 0)
        else:
            shift = (0, offset)
        ca, cb = (ca[0] + shift[0], ca[1] + shift[1]), (cb[0] + shift[0], cb[1] + shift[1])
        start = self.edge_point((ra[0] + shift[0], ra[1] + shift[1], ra[2], ra[3]), cb)
        finish = self.edge_point((rb[0] + shift[0], rb[1] + shift[1], rb[2], rb[3]), ca)
        ux, uy = (finish[0] - start[0]) / (math.hypot(finish[0] - start[0], finish[1] - start[1]) or 1), \
                 (finish[1] - start[1]) / (math.hypot(finish[0] - start[0], finish[1] - start[1]) or 1)

        c.setStrokeColor(INK)
        c.setLineWidth(0.8)
        c.setDash(3, 2) if edge["kind"] == "uses" else c.setDash()
        head = 6.5
        line_start, line_finish = start, finish
        if edge["kind"] in ("inherit", "has"):   # The symbol sits at the first box, so the line starts after it.
            line_start = (start[0] + ux * head * (1.0 if edge["kind"] == "inherit" else 1.6),
                          start[1] + uy * head * (1.0 if edge["kind"] == "inherit" else 1.6))
        c.line(line_start[0], self.flip(line_start[1]), line_finish[0], self.flip(line_finish[1]))
        c.setDash()

        def shape(points, fill):
            path = c.beginPath()
            path.moveTo(points[0][0], self.flip(points[0][1]))
            for px, py in points[1:]:
                path.lineTo(px, self.flip(py))
            path.close()
            c.setFillColor(fill)
            c.drawPath(path, stroke=1, fill=1)

        nx, ny = -uy, ux
        if edge["kind"] == "inherit":   # A hollow triangle pointing at the parent.
            base = (start[0] + ux * head, start[1] + uy * head)
            shape([start, (base[0] + nx * head * 0.55, base[1] + ny * head * 0.55),
                   (base[0] - nx * head * 0.55, base[1] - ny * head * 0.55)], colors.white)
        elif edge["kind"] == "has":     # A diamond at the owner.
            middle = (start[0] + ux * head * 0.8, start[1] + uy * head * 0.8)
            shape([start, (middle[0] + nx * head * 0.4, middle[1] + ny * head * 0.4),
                   (start[0] + ux * head * 1.6, start[1] + uy * head * 1.6),
                   (middle[0] - nx * head * 0.4, middle[1] - ny * head * 0.4)], colors.white)
        else:                           # An arrow at the far end.
            base = (finish[0] - ux * head, finish[1] - uy * head)
            if edge["kind"] == "flow":
                shape([finish, (base[0] + nx * head * 0.4, base[1] + ny * head * 0.4),
                       (base[0] - nx * head * 0.4, base[1] - ny * head * 0.4)], INK)
            else:
                for side in (1, -1):
                    c.line(finish[0], self.flip(finish[1]), base[0] + nx * head * 0.45 * side,
                           self.flip(base[1] + ny * head * 0.45 * side))
        if edge["label"]:
            # A label on a line that runs sideways has only the gap between the two boxes to fit in.
            sideways = abs(finish[0] - start[0]) > abs(finish[1] - start[1]) * 2
            room = max(abs(finish[0] - start[0]) - 16, 22) if sideways else 78
            labels.append(((start[0] + finish[0]) / 2, (start[1] + finish[1]) / 2, edge["label"], room))


class SequenceDiagram(Flowable):
    """Who tells whom what, in order from top to bottom."""

    SIZE = 7.5

    def __init__(self, people, steps, width):
        super().__init__()
        self.people, self.steps, self.width = people, steps, width
        count = len(people)
        self.head_width = min(42 * mm, width / count - 4 * mm)
        self.xs = {key: self.head_width / 2 + index * (width - self.head_width) / max(count - 1, 1)
                   for index, (key, _) in enumerate(people)}
        self.head_lines = {key: wrap(label, "Helvetica-Bold", self.SIZE, self.head_width - 6) for key, label in people}
        self.head_height = max(len(lines) for lines in self.head_lines.values()) * (self.SIZE + 2) + 7
        self.rows, y = [], self.head_height + 8
        for kind, who, text in steps:
            if kind in ("call", "reply"):
                a, b = self.xs[who[0]], self.xs[who[1]]
                if who[0] == who[1]:
                    room = self.width - a - 16
                    if room < 60:      # No room to the right of the last lifeline: write to its left.
                        room = a - 16
                    lines = wrap(text, "Helvetica", self.SIZE, room)
                    height = max(len(lines) * (self.SIZE + 2), 12) + 6
                else:
                    lines = wrap(text, "Helvetica", self.SIZE, max(abs(a - b) - 10, 80))
                    height = len(lines) * (self.SIZE + 2) + 9
            elif kind == "note":
                lines, height = [text], 16
            elif kind == "loop":
                lines, height = [text], 13
            else:
                lines, height = [], 5
            self.rows.append((kind, who, lines, y, height))
            y += height
        self.height = y + 6

    def wrap(self, available_width, available_height):
        return self.width, self.height

    def draw(self):
        c = self.canv
        flip = lambda value: self.height - value
        c.setStrokeColor(colors.HexColor("#9aa7b6"))
        c.setLineWidth(0.6)
        c.setDash(2, 2)
        for key, _ in self.people:
            c.line(self.xs[key], flip(self.head_height), self.xs[key], flip(self.height - 2))
        c.setDash()
        for key, _ in self.people:
            x = self.xs[key] - self.head_width / 2
            c.setStrokeColor(INK)
            c.setFillColor(BAND)
            c.setLineWidth(0.8)
            c.rect(x, flip(self.head_height), self.head_width, self.head_height, stroke=1, fill=1)
            c.setFillColor(INK)
            c.setFont("Helvetica-Bold", self.SIZE)
            lines = self.head_lines[key]
            text_y = (self.head_height - len(lines) * (self.SIZE + 2)) / 2 + self.SIZE
            for line in lines:
                c.drawCentredString(self.xs[key], flip(text_y), line)
                text_y += self.SIZE + 2

        loop_top = None
        for kind, who, lines, y, height in self.rows:
            if kind == "note":
                left = min(self.xs[k] for k in who) - self.head_width / 2
                right = max(self.xs[k] for k in who) + self.head_width / 2
                c.setFillColor(NOTE)
                c.setStrokeColor(colors.HexColor("#d9c77a"))
                c.setLineWidth(0.5)
                c.rect(left, flip(y + height - 3), right - left, height - 5, stroke=1, fill=1)
                c.setFillColor(colors.black)
                c.setFont("Helvetica-Oblique", self.SIZE)
                c.drawCentredString((left + right) / 2, flip(y + height - 7), lines[0])
            elif kind == "loop":
                loop_top = y
                c.setFillColor(GREY)
                c.setFont("Helvetica-Oblique", self.SIZE - 0.5)
                c.drawString(4, flip(y + 9), "repeat: " + lines[0])
            elif kind == "endloop" and loop_top is not None:
                c.setStrokeColor(colors.HexColor("#9aa7b6"))
                c.setDash(4, 2)
                c.setLineWidth(0.6)
                c.rect(1, flip(y + 2), self.width - 2, y + 2 - loop_top, stroke=1, fill=0)
                c.setDash()
                loop_top = None
            elif kind in ("call", "reply"):
                a, b = self.xs[who[0]], self.xs[who[1]]
                c.setStrokeColor(INK)
                c.setFillColor(INK)
                c.setLineWidth(0.8)
                if who[0] == who[1]:
                    # Something it does itself: a small hook beside its own line.
                    right = self.width - a - 16 >= 60
                    side = 1 if right else -1
                    c.setFillColor(colors.white)
                    path = c.beginPath()
                    path.moveTo(a, flip(y + 3))
                    path.lineTo(a + 9 * side, flip(y + 3))
                    path.lineTo(a + 9 * side, flip(y + height - 5))
                    path.lineTo(a + 2 * side, flip(y + height - 5))
                    c.drawPath(path, stroke=1, fill=0)
                    self.arrow(c, a + 1 * side, flip(y + height - 5), -side)
                    c.setFillColor(colors.black)
                    c.setFont("Helvetica", self.SIZE)
                    text_y = y + 3 + self.SIZE
                    for line in lines:
                        if right:
                            c.drawString(a + 13, flip(text_y), line)
                        else:
                            c.drawRightString(a - 13, flip(text_y), line)
                        text_y += self.SIZE + 2
                else:
                    line_y = y + height - 4
                    c.setDash(3, 2) if kind == "reply" else c.setDash()
                    c.line(a, flip(line_y), b, flip(line_y))
                    c.setDash()
                    self.arrow(c, b, flip(line_y), 1 if b > a else -1)
                    c.setFillColor(colors.black)
                    c.setFont("Helvetica", self.SIZE)
                    text_y = y + self.SIZE + 1
                    middle = min(max((a + b) / 2, 4), self.width - 4)
                    for line in lines:
                        half = stringWidth(line, "Helvetica", self.SIZE) / 2
                        c.drawCentredString(min(max(middle, half + 2), self.width - half - 2), flip(text_y), line)
                        text_y += self.SIZE + 2

    @staticmethod
    def arrow(c, x, y, direction):
        path = c.beginPath()
        path.moveTo(x, y)
        path.lineTo(x - 6 * direction, y + 2.6)
        path.lineTo(x - 6 * direction, y - 2.6)
        path.close()
        c.setFillColor(INK)
        c.drawPath(path, stroke=0, fill=1)


# --------------------------------------------------------------------------------------- reading Markdown

def inline(text):
    """Markdown inside a line -> the markup a Paragraph understands."""
    text = text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    text = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", text)
    text = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", text)
    text = re.sub(r"`([^`]+)`", r'<font face="Courier" size="9.5">\1</font>', text)
    text = re.sub(r"(?<![\w*])\*([^*\n]+)\*(?![\w*])", r"<i>\1</i>", text)
    return text


def design_story(width, st):
    """The flowables for the class design pages. st holds build_guide's styles and table()."""
    with open(SOURCE, encoding="utf-8") as handle:
        lines = handle.read().split("\n")

    code = ParagraphStyle("DesignCode", fontName="Courier", fontSize=8.5, leading=11, leftIndent=10,
                          backColor=colors.HexColor("#f3f3f3"), borderPadding=6, spaceBefore=4, spaceAfter=10)
    key = ParagraphStyle("DiagramKey", parent=st["SMALL"], fontSize=8, leading=10, alignment=1, spaceBefore=3, spaceAfter=10)

    heading = ParagraphStyle("DesignH2", parent=st["H2"], keepWithNext=True)

    story, index, diagram = [], 0, 0
    paragraph = []

    def keep(parts):
        """Adds a diagram, taking the heading just above it along so the two are never on different pages."""
        if story and isinstance(story[-1], Paragraph) and story[-1].style.name in ("DesignH2", st["H3"].name):
            parts.insert(0, story.pop())
        story.append(KeepTogether(parts))

    def flush():
        text = " ".join(paragraph)
        paragraph.clear()
        # A paragraph that only points at other files in the repository is no use on paper.
        if text and "](../" not in text:
            story.append(Paragraph(inline(text), st["BODY"]))

    while index < len(lines):
        line = lines[index]
        if line.startswith("```"):
            flush()
            language = line[3:].strip()
            block = []
            index += 1
            while index < len(lines) and not lines[index].startswith("```"):
                block.append(lines[index])
                index += 1
            index += 1
            if language == "mermaid":
                layout = LAYOUTS[diagram] if diagram < len(LAYOUTS) else None
                diagram += 1
                kind = block[0].strip().split()[0]
                if kind == "sequenceDiagram":
                    people, steps = parse_sequence(block)
                    keep([Spacer(1, 4), SequenceDiagram(people, steps, width),
                          Paragraph("Read from the top down. A solid arrow tells or asks; a dashed arrow answers.", key)])
                elif layout:
                    graph = parse_graph(block)
                    parts = [Spacer(1, 4), GraphDiagram(graph, layout, width)]
                    for owner, text in graph["notes"]:
                        parts.append(Paragraph("<i>%s: %s</i>" % (spaced(owner), inline(text)), key))
                    if kind == "classDiagram":
                        parts.append(Paragraph("Triangle: is a kind of. &nbsp; Diamond: has a. &nbsp; Dashed arrow: uses or tells.", key))
                    else:
                        parts.append(Spacer(1, 8))
                    keep(parts)
            else:
                story.append(Preformatted("\n".join(block), code))
            continue
        if line.startswith("# "):
            index += 1      # The guide gives this part its own title.
            continue
        if line.startswith("## "):
            flush()
            story.append(Paragraph(inline(line[3:]), heading))
        elif line.startswith("### "):
            flush()
            story.append(Paragraph(inline(line[4:]), st["H3"]))
        elif line.startswith("|"):
            flush()
            rows = []
            while index < len(lines) and lines[index].startswith("|"):
                cells = [cell.strip() for cell in lines[index].strip().strip("|").split("|")]
                if not all(re.fullmatch(r":?-+:?", cell) for cell in cells):
                    rows.append(cells)
                index += 1
            # Share the width out by how much each column has to say.
            longest = [max(len(re.sub(r"[*`]", "", row[col])) for row in rows) for col in range(len(rows[0]))]
            weights = [min(max(value, 9), 60) for value in longest]
            widths = [width * weight / sum(weights) for weight in weights]
            story.append(st["table"]([[inline(cell) for cell in row] for row in rows], widths))
            story.append(Spacer(1, 8))
            continue
        elif line.startswith("> "):
            flush()
            quote = []
            while index < len(lines) and lines[index].startswith(">"):
                quote.append(lines[index].lstrip("> ").strip())
                index += 1
            story.append(Paragraph(inline(" ".join(quote)), st["TIP"]))
            continue
        elif re.match(r"\d+\. ", line):
            flush()
            items = []
            while index < len(lines) and re.match(r"\d+\. ", lines[index]):
                items.append(re.sub(r"^\d+\. ", "", lines[index]))
                index += 1
            story.append(ListFlowable([ListItem(Paragraph(inline(item), st["BODY"]), leftIndent=18) for item in items],
                                      bulletType="1", leftIndent=18, bulletFontSize=10.5))
            continue
        elif line.startswith("- "):
            flush()
            items = []
            while index < len(lines) and lines[index].startswith("- "):
                items.append(lines[index][2:])
                index += 1
            # The list of links at the top is a web page's contents list, no use on paper.
            if not all(re.fullmatch(r"\[[^\]]+\]\(#[^)]+\)", item) for item in items):
                story.append(ListFlowable([ListItem(Paragraph(inline(item), st["BODY"]), leftIndent=14) for item in items],
                                          bulletType="bullet", leftIndent=14, bulletFontSize=8))
            continue
        elif not line.strip():
            flush()
        else:
            paragraph.append(line.strip())
        index += 1
    flush()
    return story


# Where each box goes in the class diagrams and flow charts, in the order the diagrams appear.
# Each place is (column, row); columns run from 0 to columns - 1 and may be fractions. None marks a
# sequence diagram, which needs no layout.
LAYOUTS = [
    # The big picture.
    {"columns": 6, "box": 0.82, "gap": 9 * mm, "places": {
        "Maze": (0, 0), "Rooms": (1, 0), "Hand": (2, 0), "Map": (0, 1), "Things": (1, 1), "Player": (2, 2),
        "Rec": (3.2, 0), "Store": (4, 1), "Play": (3.2, 2),
        "Senses": (5.2, 0), "Seeker": (5.2, 1), "Grid": (5.2, 2)}},
    # 1. Mazes.
    {"columns": 4, "places": {
        "MazeMarker": (0, 0), "MazeActor": (1, 0), "MazeAlgorithm": (2.5, 0),
        "MazeLibrary": (0, 1), "MazeGrid": (1, 1),
        "RecursiveBacktracker": (1.2, 2), "Prim": (2.1, 2), "Kruskal": (3, 2)}},
    # 2. Room levels.
    {"columns": 4, "places": {
        "RoomTeleporter": (0.75, 0), "RoomDoorwayMarker": (2.25, 0),
        "RoomFloorPlan": (0, 1), "RoomLevelActor": (1.5, 1), "RoomLayoutGenerator": (3, 1),
        "RoomLayout": (1.5, 2), "Scatter": (3, 2)}},
    # Two ways in, one thing in the middle.
    {"columns": 3, "box": 0.7, "gap": 5 * mm, "places": {
        "A": (0, 0.5), "B": (0, 1.5), "L": (1, 1), "W": (2, 0), "M": (2, 1), "T": (2, 2)}},
    # 3. Levels built by hand.
    {"columns": 3, "box": 0.72, "places": {"LevelMarker": (0, 0), "LevelSetup": (1, 0), "RoomTeleporter": (2, 0)}},
    # 4. Pickups, locks and keys.
    {"columns": 4, "box": 0.66, "places": {
        "MazePickup": (0, 0), "MazeCharacter": (1.2, 0), "MazeLock": (3, 0),
        "MazeKey": (0, 1), "MazeKeyRing": (1.2, 1), "MazeLockSequence": (2.05, 1), "MazeDoor": (3, 1),
        "MazeDoorMover": (2.05, 2)}},
    # 5. Player, enemies and missiles.
    {"columns": 4, "places": {
        "MazeCharacter": (1.5, 0), "MazeEnemy": (0, 1), "MazeProjectile": (1.5, 1), "MazePickup": (3, 1),
        "MazeEnemyStatusWidget": (0, 2)}},
    None,   # An enemy hits the player.
    None,   # A pickup is collected.
    # 6. The player's screen and settings.
    {"columns": 4, "places": {
        "UserWidget": (0, 0), "MazeGameMode": (1, 0), "MazeCharacter": (2, 0), "MazeInputSettings": (3, 0),
        "MazeMapWidget": (1.5, 1), "MazeGrid": (0.5, 2), "RoomLayout": (1.5, 2), "MazeMapData": (2.5, 2)}},
    # 7. Player Tracker.
    {"columns": 4, "places": {
        "PlayerTrackerLibrary": (0, 0), "PlayerTrackerSubsystem": (1.4, 0), "StatusWidget": (3, 0),
        "PlayerTrackerWidget": (0, 1), "PlayerTracker": (1.4, 1), "PlayerTrackerStore": (3, 1),
        "PlayerTrackerPlayback": (0, 2), "Recording": (1.4, 2), "FileStore": (3, 2)}},
    None,   # How a run flows through it.
    None,   # How two plugins talk.
    # 9. Hunters.
    {"columns": 4, "box": 0.9, "places": {
        "HunterProfile": (0, 0), "MazeEnemy": (1.5, 0), "HunterTargetComponent": (3, 0),
        "HunterSeekerComponent": (0.75, 1), "HunterSensesComponent": (2, 1), "HunterSensing": (3, 1),
        "HunterGrid": (0.75, 2), "HunterPathFinder": (2.1, 2)}},
    None,   # The player makes a noise.
    # 10. Views.
    {"columns": 4, "box": 0.9, "places": {
        "MazeInputSettings": (0, 0), "MazeCharacter": (1.5, 0), "CameraBoom": (3, 0),
        "RoomLevelActor": (0, 1.5), "MPC_MazeView": (2.25, 1),
        "M_MazeWall": (0.75, 2.4), "MF_MazeSeeThrough": (2.25, 2.4)}},
]
