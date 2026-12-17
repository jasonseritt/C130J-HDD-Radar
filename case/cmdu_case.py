"""
C-130J CMDU-style ornament case for the 2.4" CYD board (CadQuery, parametric).

Coordinates (mm):
  X = across the board (0 = board centre). Features are written as seen from the
      front with -X on the LEFT; because +Z points away from the viewer, the
      parts are mirrored (x -> -x) at the end so they come out right-handed.
  Y = up the board (0 = USB-C edge of the PCB, 73.9 = top edge)
  Z = depth (0 = front of the display glass, + = towards the back)

Parts:
  front  - bezel shell, prints FACE DOWN (front on the bed), no supports
  back   - lid with snap tongue + corner posts, prints PLATE DOWN
  fit_*  - small test prints: snap fit, and screen window/pocket
"""
import cadquery as cq

# ---------------- board (Jason's measurements) ----------------
BW, BH = 43.15, 73.9          # PCB
SW1_EXTRA = 1.0               # SW1 hangs off a side edge slightly
GLASS_Y0, GLASS_H = 6.0, 60.0 # glass bottom edge from USB edge, glass height
ACT_W, ACT_H = 36.5, 49.0     # lit area
ACT_TOP_INSET = 3.0           # lit area top below glass top (bottom border is the larger one)
STACK = 4.7                   # glass front -> back of PCB
TALLEST = 9.3                 # glass front -> tallest part on back (USB-C)
USB_LEFT, USB_RIGHT = 14.0, 19.0   # connector body from board left/right edge (front view)

# ---------------- case ----------------
CLR = 0.25                    # board-to-pocket clearance per side
WALL = 2.2
PLATE = 1.6                   # front plate thickness (in front of the glass)
WIN_MARGIN = 0.4              # window bigger than lit area, per side
SHELL_BACK = TALLEST + 1.5    # back edge of the front shell (z)
LID_T = 1.6
TONGUE_T, TONGUE_D = 1.2, 1.4 # lid tongue wall thickness and depth
FIT = 0.15                    # tongue-to-wall clearance per side
SNAP_H = 0.35                 # snap ridge height
POST = 3.0                    # corner post size
USB_OPEN_W, USB_OPEN_H = 12.5, 7.0
ENGRAVE = 0.5

PW = BW + SW1_EXTRA + 2 * CLR
PH = BH + 2 * CLR
PX0, PY0 = -PW / 2, -CLR
OW, OH = PW + 2 * WALL, PH + 2 * WALL
OX0, OY0 = -OW / 2, PY0 - WALL
OY1 = OY0 + OH
EAR_W, EAR_H = 10.0, 4.5
RING_R, RING_HOLE = 5.0, 4.0

act_y0 = GLASS_Y0 + GLASS_H - ACT_TOP_INSET - ACT_H
win = dict(x0=-ACT_W / 2 - WIN_MARGIN, x1=ACT_W / 2 + WIN_MARGIN,
           y0=act_y0 - WIN_MARGIN, y1=act_y0 + ACT_H + WIN_MARGIN)
usb_cx = -BW / 2 + USB_LEFT + (BW - USB_LEFT - USB_RIGHT) / 2
usb_cz = STACK + (TALLEST - STACK) / 2


def box(x0, x1, y0, y1, z0, z1):
    return (cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False)
            .translate((x0, y0, z0)))


def cyl_z(cx, cy, r, z0, z1):
    return cq.Workplane("XY").circle(r).extrude(z1 - z0).translate((cx, cy, z0))


def screw_head(cx, cy):
    """Engraved socket-head screw on the front face: head outline + hex socket."""
    z0 = -PLATE
    ring = cyl_z(cx, cy, 2.7, z0, z0 + ENGRAVE).cut(cyl_z(cx, cy, 2.2, z0, z0 + ENGRAVE))
    hexa = (cq.Workplane("XY").polygon(6, 2.4).extrude(ENGRAVE + 0.2)
            .translate((cx, cy, z0)))
    return ring.union(hexa)


def inclinometer(cx, cy, length=24.0, sag=1.6, tube=2.6, ball_r=1.05):
    """Slip indicator: a curved glass tube (engraved), ball and centre reference
    lines left standing so they read as raised details."""
    import math
    n = 24
    top, bot = [], []
    for i in range(n + 1):
        t = -1 + 2 * i / n
        x = cx + t * length / 2
        y = cy + sag * t * t
        top.append((x, y + tube / 2))
        bot.append((x, y - tube / 2))
    pts = top + bot[::-1]
    band = (cq.Workplane("XY").polyline(pts).close().extrude(ENGRAVE)
            .translate((0, 0, -PLATE)))
    ends = cyl_z(cx - length / 2, cy + sag, tube / 2, -PLATE, -PLATE + ENGRAVE).union(
           cyl_z(cx + length / 2, cy + sag, tube / 2, -PLATE, -PLATE + ENGRAVE))
    keep = cyl_z(cx, cy, ball_r, -PLATE - 1, 1)
    for sx in (-1, 1):
        keep = keep.union(box(cx + sx * 2.0 - 0.2, cx + sx * 2.0 + 0.2, cy - 2, cy + 2, -PLATE - 1, 1))
    return band.union(ends).cut(keep)


def usb_cut():
    return box(usb_cx - USB_OPEN_W / 2, usb_cx + USB_OPEN_W / 2,
               OY0 - 1, PY0 + 3.0,
               usb_cz - USB_OPEN_H / 2, usb_cz + USB_OPEN_H / 2)


# ---------------- front shell ----------------
def make_front():
    body = box(OX0, OX0 + OW, OY0, OY1, -PLATE, SHELL_BACK)
    body = body.edges("|Z").fillet(2.0)
    body = body.faces("<Z").edges().chamfer(0.6)

    # top ears (the raised corner blocks on the real unit)
    for sx in (-1, 1):
        x0 = OX0 if sx < 0 else OX0 + OW - EAR_W
        ear = box(x0, x0 + EAR_W, OY1 - 2, OY1 + EAR_H, -PLATE, 4.0).edges("|Z").fillet(1.5)
        body = body.union(ear)

    # hanging ring, top centre, flat on the bed with the front face
    ring_cy = OY1 + RING_R + 1.0
    ring = (cyl_z(0, ring_cy, RING_R, -PLATE, 3.4)
            .union(box(-RING_R, RING_R, OY1 - 2, ring_cy, -PLATE, 3.4)))
    body = body.union(ring).cut(cyl_z(0, ring_cy, RING_HOLE / 2, -PLATE - 1, 5))

    # brightness rocker on the left side
    rocker = box(OX0 - 1.2, OX0 + 0.5, 38, 54, -PLATE + 0.6, 5.0).edges("|X").fillet(0.5)
    body = body.union(rocker).cut(box(OX0 - 1.3, OX0 - 0.4, 45.6, 46.4, -PLATE, 6))

    # board pocket (open to the back)
    body = body.cut(box(PX0, PX0 + PW, PY0, PY0 + PH, 0, SHELL_BACK + 1))
    # screen window with a 45 deg chamfer on the front
    w = win
    body = body.cut(box(w["x0"], w["x1"], w["y0"], w["y1"], -PLATE - 1, 1))
    cham = (cq.Workplane("XY").workplane(offset=-PLATE)
            .rect(w["x1"] - w["x0"] + 1.6, w["y1"] - w["y0"] + 1.6)
            .workplane(offset=0.8).rect(w["x1"] - w["x0"], w["y1"] - w["y0"])
            .loft().translate(((w["x0"] + w["x1"]) / 2, (w["y0"] + w["y1"]) / 2, 0)))
    body = body.cut(cham)

    # engraved details: corner screws, frame line, connector strip above the screen
    for cx, cy in ((OX0 + EAR_W / 2, OY1 + 0.6), (-OX0 - EAR_W / 2, OY1 + 0.6),
                   (OX0 + 4.6, OY0 + 4.6), (-OX0 - 4.6, OY0 + 4.6)):
        body = body.cut(screw_head(cx, cy))
    g = 1.6
    frame = (box(w["x0"] - g - 0.5, w["x1"] + g + 0.5, w["y0"] - g - 0.5, w["y1"] + g + 0.5,
                 -PLATE, -PLATE + 0.4)
             .cut(box(w["x0"] - g, w["x1"] + g, w["y0"] - g, w["y1"] + g, -PLATE - 1, 0)))
    body = body.cut(frame)
    # inclinometer above the screen
    body = body.cut(inclinometer(0, w["y1"] + 4.2))

    # snap groove inside the long walls + a pry notch at the bottom
    gz0 = SHELL_BACK - TONGUE_D / 2 - 0.4
    for sx in (-1, 1):
        x = PX0 if sx < 0 else PX0 + PW
        for yc in (PH * 0.25, PH * 0.75):
            body = body.cut(box(x - (SNAP_H + 0.1) if sx < 0 else x - 0.01,
                                x + 0.01 if sx < 0 else x + SNAP_H + 0.1,
                                yc - 6, yc + 6, gz0, gz0 + 0.8))
    body = body.cut(box(10, 16, OY0 - 1, PY0 + 0.01, SHELL_BACK - 0.8, SHELL_BACK + 1))

    body = body.cut(usb_cut())
    return body


# ---------------- back lid ----------------
def make_back():
    lid = box(OX0, OX0 + OW, OY0, OY1, SHELL_BACK, SHELL_BACK + LID_T)
    lid = lid.edges("|Z").fillet(2.0).faces(">Z").edges().chamfer(0.6)

    tx0, tx1 = PX0 + FIT, PX0 + PW - FIT
    ty0, ty1 = PY0 + FIT, PY0 + PH - FIT
    tz0 = SHELL_BACK - TONGUE_D
    tongue = (box(tx0, tx1, ty0, ty1, tz0, SHELL_BACK + 0.01)
              .cut(box(tx0 + TONGUE_T, tx1 - TONGUE_T, ty0 + TONGUE_T, ty1 - TONGUE_T, tz0 - 1, SHELL_BACK + 1)))
    lid = lid.union(tongue)

    # snap ridges (match the grooves)
    gz0 = SHELL_BACK - TONGUE_D / 2 - 0.4
    for sx in (-1, 1):
        x = tx0 if sx < 0 else tx1
        for yc in (PH * 0.25, PH * 0.75):
            ridge = box(x - SNAP_H if sx < 0 else x - 0.01, x + 0.01 if sx < 0 else x + SNAP_H,
                        yc - 5, yc + 5, gz0 + 0.1, gz0 + 0.7)
            lid = lid.union(ridge)

    # corner posts that press the PCB against the front plate
    for sx in (-1, 1):
        for y in (1.5, BH - 1.5):
            cx = sx * (BW / 2 - POST / 2)
            lid = lid.union(box(cx - POST / 2, cx + POST / 2, y - POST / 2, y + POST / 2,
                                STACK + 0.05, SHELL_BACK + 0.01))

    lid = lid.cut(usb_cut())
    return lid


# ---------------- test prints ----------------
def make_fit_tests():
    """Snap test: the back 4 mm of the shell as a frame (use it with the real lid),
    and the front plate alone to check the screen window and pocket."""
    big = 200
    frame = make_front().intersect(box(-big, big, -big, big, SHELL_BACK - 4, SHELL_BACK + 1))
    window = make_front().intersect(box(-big, big, -big, big, -PLATE - 1, 1.0))
    return frame, window


def board_standin():
    """Rough board model for interference checks."""
    pcb = box(-BW / 2, BW / 2, 0, BH, STACK - 1.6, STACK)
    glass = box(-BW / 2, BW / 2, GLASS_Y0, GLASS_Y0 + GLASS_H, 0, STACK - 1.6)
    usb = box(-BW / 2 + USB_LEFT, BW / 2 - USB_RIGHT, 0, 7.4, STACK, TALLEST)
    return pcb.union(glass).union(usb)


if __name__ == "__main__":
    import os
    out = "/home/claude/case/out"
    os.makedirs(out, exist_ok=True)
    front, back = make_front().mirror("YZ"), make_back().mirror("YZ")
    fit_f, fit_w = [p.mirror("YZ") for p in make_fit_tests()]
    flip = lambda p: p.rotate((0, 0, 0), (1, 0, 0), 180)      # lid prints plate-down
    for name, part in (("CMDU_front", front), ("CMDU_back", back)):
        cq.exporters.export(part, f"{out}/{name}.stl", tolerance=0.02, angularTolerance=0.1)
    for name, part in (("PRINT_1_front_facedown", front), ("PRINT_2_back_platedown", flip(back)),
                       ("TEST_snap_frame", fit_f.translate((0, 0, -(SHELL_BACK - 4)))), ("TEST_window_plate", fit_w)):
        cq.exporters.export(part, f"{out}/{name}.stl", tolerance=0.02, angularTolerance=0.1)
    asm = cq.Assembly().add(front, name="front", color=cq.Color(0.82, 0.84, 0.85)) \
                       .add(back, name="back", color=cq.Color(0.55, 0.57, 0.6))
    asm.save(f"{out}/CMDU_case_assembly.step")
    cq.exporters.export(front, f"{out}/CMDU_front.step")
    cq.exporters.export(back, f"{out}/CMDU_back.step")

    b = board_standin().mirror("YZ")
    for name, part in (("front", front), ("back", back)):
        v = part.intersect(b).val().Volume() if part.intersect(b).vals() else 0
        print(f"interference board vs {name}: {v:.3f} mm^3")
    v = front.intersect(back).val().Volume() if front.intersect(back).vals() else 0
    print(f"interference front vs back: {v:.3f} mm^3")
    bb = front.union(back).val().BoundingBox()
    print(f"overall: {bb.xlen:.1f} x {bb.ylen:.1f} x {bb.zlen:.1f} mm")
    print("window", {k: round(v, 2) for k, v in win.items()}, "usb_cx", round(usb_cx, 2))
