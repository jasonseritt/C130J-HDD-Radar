"""
C-130J CMDU-style case for the Waveshare ESP32-S3-Touch-LCD-3.5 (CadQuery, parametric).

Coordinates (mm), seen from the front:
  X = right, Y = up, origin = centre of the display glass.
  Z = toward the viewer; depth d = -Z (0 = front face of the bezel frame, + = toward the back).
Board geometry from Waveshare's drawing / STEP (lens 61.0 x 92.44 R6, V.A. 48.96 x 73.44,
11.5 mm module + 1.9 mm speaker behind the lens, M2 standoffs at 48.5 x 72).

Parts:
  shell - bezel, walls and the front plates of the ears / bottom band. Prints FACE DOWN: the front is
          flat with engraved details; supports only under the set-back ear and band faces.
  lid   - back plate plus the ear / band blocks behind those front plates, standoff sockets,
          speaker grille. Prints outside face down.
  stand - 15 deg desk stand; the supplied USB-C cable bends under the case and out the back.
Hardware (all four case screws face forward, through the 2 mm front plates, and self-thread into
2.4 mm holes in the lid blocks right behind them; any length from M2.5x6 to M2.5x14 works):
  2x M2.5 hex head   - top mounting ears
  2x M2.5 socket cap - bottom mounting band (round head + hex socket, like the real unit)
The board needs no screws: its four hex standoffs locate in sockets in the lid.
"""
import cadquery as cq
import math

# ---------- board (Waveshare) ----------
GLASS_W, GLASS_H, GLASS_R = 61.0, 92.44, 6.0
LENS_T = 1.1
BACK_DEPTH = 13.4            # lens front -> speaker (rearmost part)
STANDOFF_DEPTH = 11.5        # lens front -> end of the board's M2 standoffs (hex, 4.0 across corners)
SOCKET_D, SOCKET_DEEP, SOCKET_WALL = 4.4, 2.0, 1.0
PRELOAD = -0.4               # socket floors 0.4 mm behind the standoff ends (v0.7 had +0.1: corner pressure washed out the LCD)
# board parts beside a standoff that the sockets must clear (x0, x1, y0, y1, depth of their back face)
SOCKET_KEEPOUT = [(-25.95, -20.75, -33.45, -29.10, 12.25)]
STANDOFFS = [(sx * 24.25, sy * 36.0) for sx in (-1, 1) for sy in (-1, 1)]
USB_Y = -40.0                # receptacle face
USB_DEPTH_C = 1.1 + 7.62     # lens front -> USB centre (STEP z -9.65..-5.59)
BTN_X, BTN_DEPTH = 10.0, 1.1 + 6.9   # side buttons beside the USB
SPK = (-6.3, 6.3, -4.6, 15.9)        # speaker footprint on the back

# ---------- case ----------
CLR = 0.25
LIP = 1.6                    # bezel in front of the glass
WIN_INSET = 1.2              # window smaller than the glass, per side
FRAME_W = 69.0
FRAME_TOP, FRAME_BOT = 51.0, -51.0
FRAME_PROUD = 0.0            # (v0.1 had a mounting plate behind the frame; v0.2 follows the real unit: ears only)
BAND_BOT = -57.5             # flat mounting band across the bottom, set back like the ears
PLATE_TOP, PLATE_BOT = FRAME_TOP, BAND_BOT
EAR_BASE, EAR_TOPW, EAR_H, EAR_INSET = 14.0, 9.0, 7.0, 2.5   # trapezoid mounting ears, top corners
EAR_D0 = 4.6                 # ear / band faces are set back from the frame face
EAR_FRONT_T = 2.0            # the shell keeps only this much of the ears and band; the lid fills in behind,
                             # so the M2.5 screws thread into the lid right behind the front plate
SEAM_CLR = 0.15              # gap between the lid's ear/band blocks and the shell
ENGRAVE_W, ENGRAVE_D = 0.6, 0.4   # front details are engraved outlines (front face prints flat on the bed)
EAR_SCREW_Y = 54.4           # ear screw centre (head clears the frame body)
BOT_SCREW_X, BOT_SCREW_Y = 27.5, -54.3     # bottom band screws (head clears the frame body)
SHELL_DEPTH = LIP + BACK_DEPTH + 0.6
LID_T = 3.0
TOTAL = SHELL_DEPTH + LID_T
# Cavity behind the lens = glass size + clearance all the way to the back, so the board
# (glass is its largest part) drops in from the back. (v0.6 and earlier had a narrower
# cavity behind the glass pocket - the glass couldn't get past it.)
CAV = (-GLASS_W / 2 - CLR, GLASS_W / 2 + CLR, -GLASS_H / 2 - CLR, GLASS_H / 2 + CLR)
THREAD, CLEAR = 2.4, 2.9     # M2.5 self-threading hole (lid) / clearance (shell ear)
USB_SLOT_W, USB_SLOT_H = 13.4, 8.0
TONGUE, TONGUE_H, FIT = 1.2, 1.2, 0.2

glass_d0 = LIP
win_w, win_h, win_r = GLASS_W - 2 * WIN_INSET, GLASS_H - 2 * WIN_INSET, GLASS_R - WIN_INSET


def slab(x0, x1, y0, y1, d0, d1):
    return (cq.Workplane("XY").box(x1 - x0, y1 - y0, d1 - d0, centered=False)
            .translate((x0, y0, -d1)))


def rrect(w, h, r, d0, d1, cx=0.0, cy=0.0):
    return (cq.Workplane("XY").workplane(offset=-d1).center(cx, cy)
            .rect(w, h).extrude(d1 - d0).edges("|Z").fillet(r))


def plate_outline(d0, d1, grow=0.0):
    """The case body outline (frame rectangle)."""
    return rrect(FRAME_W + 2 * grow, FRAME_TOP - FRAME_BOT + 2 * grow, 2.0 + grow, d0, d1,
                 cy=(FRAME_TOP + FRAME_BOT) / 2)


def ear_x():
    return FRAME_W / 2 - EAR_INSET - EAR_BASE / 2      # ear centre, |x|


def make_band(d0, d1):
    b = slab(-FRAME_W / 2, FRAME_W / 2, BAND_BOT, FRAME_BOT + 0.5, d0, d1)
    return b.edges("|Z and <Y").fillet(2.0)


def screw_positions():
    return ([(sx * ear_x(), EAR_SCREW_Y) for sx in (-1, 1)] +
            [(sx * BOT_SCREW_X, BOT_SCREW_Y) for sx in (-1, 1)])


def make_ears(d0, d1):
    e = None
    for sx in (-1, 1):
        cx = sx * ear_x()
        pts = [(cx - EAR_BASE / 2, FRAME_TOP - 0.5), (cx + EAR_BASE / 2, FRAME_TOP - 0.5),
               (cx + EAR_TOPW / 2, FRAME_TOP + EAR_H), (cx - EAR_TOPW / 2, FRAME_TOP + EAR_H)]
        w = cq.Workplane("XY").workplane(offset=-d1).polyline(pts).close().extrude(d1 - d0)
        e = w if e is None else e.union(w)
    return e


def cyl(x, y, r, d0, d1):
    return cq.Workplane("XY").workplane(offset=-d1).center(x, y).circle(r).extrude(d1 - d0)


def _outline(w, h, r, cx, cy):
    """An engraved rounded-rectangle outline on the front face."""
    o = rrect(w, h, r, -0.1, ENGRAVE_D, cx, cy)
    i = rrect(w - 2 * ENGRAVE_W, h - 2 * ENGRAVE_W, max(r - ENGRAVE_W, 0.05), -0.2, ENGRAVE_D + 0.1, cx, cy)
    return o.cut(i)


def _chamfer_cutter(w, h, r, c):
    """45 deg chamfer around the window's front edge: a tapered rounded-rectangle cut."""
    return (cq.Workplane("XY").workplane(offset=-c)
            .sketch().rect(w, h).vertices().fillet(r).finalize()
            .extrude(c + 0.01, taper=-45))


def make_shell():
    s = plate_outline(0, SHELL_DEPTH)
    s = s.faces(">Z").edges().chamfer(0.6)
    s = s.union(make_ears(EAR_D0, EAR_D0 + EAR_FRONT_T)).union(make_band(EAR_D0, EAR_D0 + EAR_FRONT_T))
    # window, with a 45 deg chamfer on its front edge (prints cleanly face down)
    win = rrect(win_w, win_h, win_r, -0.1, LIP + 0.01)
    s = s.cut(win)
    s = s.cut(_chamfer_cutter(win_w, win_h, win_r, 0.6))
    # glass pocket + cavity behind it
    s = s.cut(rrect(GLASS_W + 2 * CLR, GLASS_H + 2 * CLR, GLASS_R + CLR, LIP, LIP + LENS_T + 0.25))
    s = s.cut(slab(CAV[0], CAV[1], CAV[2], CAV[3], LIP + LENS_T + 0.2, SHELL_DEPTH + 1))
    # USB-C: slot from the bottom face to the cavity, open to the back (the lid closes it)
    uc = LIP + USB_DEPTH_C
    s = s.cut(slab(-USB_SLOT_W / 2, USB_SLOT_W / 2, PLATE_BOT - 3, CAV[2] + 1,
                   uc - USB_SLOT_H / 2, SHELL_DEPTH + 1))
    # pin holes for the two buttons beside the USB
    for bx in (-BTN_X, BTN_X):
        s = s.cut(cq.Workplane("XZ").workplane(offset=-(PLATE_BOT - 3)).center(bx, -(LIP + BTN_DEPTH))
                  .circle(0.9).extrude(-(CAV[2] - PLATE_BOT + 4)))
    # the four case screws: forward-facing, clearance through the shell ears / tabs
    for (x, y) in screw_positions():
        s = s.cut(cyl(x, y, CLEAR / 2, EAR_D0 - 0.1, EAR_D0 + EAR_FRONT_T + 0.1))
    # front details, engraved flush (connector strip on the top border, rocker on the left)
    hy = (win_h / 2 + FRAME_TOP) / 2
    s = s.cut(_outline(24.0, 3.2, 0.8, 0, hy))
    for px in (-9.5, -7.0, -4.5, 4.5, 7.0, 9.5):
        s = s.cut(cyl(px, hy, 0.45, -0.1, ENGRAVE_D))
    s = s.cut(_outline(3.2, 1.8, 0.2, 0, hy))
    rx = -(win_w / 2 + FRAME_W / 2) / 2
    ry = FRAME_TOP - 0.67 * (FRAME_TOP - FRAME_BOT)
    s = s.cut(_outline(3.0, 6.0, 0.6, rx, ry))
    s = s.cut(slab(rx - 1.5 + ENGRAVE_W, rx + 1.5 - ENGRAVE_W, ry - ENGRAVE_W / 2, ry + ENGRAVE_W / 2, -0.1, ENGRAVE_D))
    return s


def cav_ring(d0, d1, grow):
    x0, x1, y0, y1 = CAV
    outer = slab(x0 - grow, x1 + grow, y0 - grow, y1 + grow, d0, d1)
    inner = slab(x0 - grow + TONGUE, x1 + grow - TONGUE, y0 - grow + TONGUE, y1 + grow - TONGUE, d0 - 1, d1 + 1)
    return outer.cut(inner)


def make_lid():
    lid = plate_outline(SHELL_DEPTH, TOTAL)
    d_blk = EAR_D0 + EAR_FRONT_T + SEAM_CLR
    ears = make_ears(d_blk, TOTAL).cut(slab(-60, 60, -80, FRAME_TOP + SEAM_CLR, 0, SHELL_DEPTH))
    band = make_band(d_blk, TOTAL).cut(slab(-60, 60, FRAME_BOT - SEAM_CLR, 80, 0, SHELL_DEPTH))
    lid = lid.union(ears).union(band)
    # the USB-C slot and the button pin holes pass through the lid's band block too
    uc = LIP + USB_DEPTH_C
    lid = lid.cut(slab(-USB_SLOT_W / 2, USB_SLOT_W / 2, PLATE_BOT - 3, CAV[2] + 1, uc - USB_SLOT_H / 2, SHELL_DEPTH + 0.01))
    for bx in (-BTN_X, BTN_X):
        lid = lid.cut(cq.Workplane("XZ").workplane(offset=-(PLATE_BOT - 3)).center(bx, -(LIP + BTN_DEPTH))
                      .circle(0.9).extrude(-(CAV[2] - PLATE_BOT + 4)))
    # alignment tongue just inside the cavity, gapped at the USB slot
    t = cav_ring(SHELL_DEPTH - TONGUE_H, SHELL_DEPTH + 0.01, -FIT)
    t = t.cut(slab(-USB_SLOT_W / 2 - 0.5, USB_SLOT_W / 2 + 0.5, CAV[2] - 2, CAV[2] + 3, 0, 40))
    lid = lid.union(t)
    # sockets that capture the board's hex standoffs (no board screws needed)
    floor = LIP + STANDOFF_DEPTH - PRELOAD
    for (x, y) in STANDOFFS:
        lid = lid.union(cyl(x, y, SOCKET_D / 2 + SOCKET_WALL, floor - SOCKET_DEEP, SHELL_DEPTH + 0.01))
        lid = lid.cut(cyl(x, y, SOCKET_D / 2, floor - SOCKET_DEEP - 0.1, floor))
        mouth = floor - SOCKET_DEEP                    # 0.4 mm lead-in chamfer at the socket mouth
        lid = lid.cut(cq.Workplane("XY").workplane(offset=-(mouth + 0.4)).center(x, y)
                      .circle(SOCKET_D / 2).extrude(0.41, taper=-45))
    for (x0, x1, y0, y1, dk) in SOCKET_KEEPOUT:     # notch the bosses around nearby board parts
        lid = lid.cut(slab(x0 - 0.3, x1 + 0.3, y0 - 0.3, y1 + 0.3, 0, dk + 0.3))
    # the four case screws self-thread into the lid
    for (x, y) in screw_positions():
        lid = lid.cut(cyl(x, y, THREAD / 2, EAR_D0, TOTAL + 1))
    # speaker grille
    cx, cy = (SPK[0] + SPK[1]) / 2, (SPK[2] + SPK[3]) / 2
    for i in range(-2, 3):
        lid = lid.cut(cq.Workplane("XY").workplane(offset=-(TOTAL + 1)).center(cx + i * 2.4, cy)
                      .slot2D(14.0, 1.3, 90).extrude(LID_T + 2))
    # small vent slots near the top
    for i in range(-3, 4):
        lid = lid.cut(cq.Workplane("XY").workplane(offset=-(TOTAL + 1)).center(i * 4.0, 34.0)
                      .slot2D(7.0, 1.3, 90).extrude(LID_T + 2))
    return lid


STAND_ANGLE = 15.0
ST_WALL = 3.0                # side cheeks
ST_H_CASE = 12.0             # case bottom above the desk: ~14 mm under the USB slot for the supplied
                             # cable's plug (~5 mm proud) to bend and run out the back. Printed and approved.
ST_EDGE_R = 3.0              # rounding on every exposed edge


def _rot(wp):
    return wp.rotate((0, 0, 0), (1, 0, 0), -STAND_ANGLE)


def _rot_pt(y, z):
    v = cq.Vector(0, y, z).rotateX(-STAND_ANGLE) if hasattr(cq.Vector, "rotateX") else None
    if v is None:
        a = math.radians(-STAND_ANGLE)
        return (y * math.cos(a) - z * math.sin(a), y * math.sin(a) + z * math.cos(a))
    return (v.y, v.z)


def _stand_ty(h_case=ST_H_CASE):
    # lowest point of the tilted case (bottom band, back edge) sits h_case above the desk
    ys = [_rot_pt(BAND_BOT, z)[0] for z in (0.0, -TOTAL)]
    return h_case - min(ys)


def place_in_stand(wp, h_case=ST_H_CASE):
    """Move a case part to where it sits in the stand (for previews / checks)."""
    return _rot(wp).translate((0, _stand_ty(h_case), 0))


def make_stand(h_case=ST_H_CASE):
    """Desk stand: one smooth side profile (low front lip, cheeks rising to a backrest,
    curved back down to the desk), every exposed edge rounded. The case drops in at 15 deg."""
    ty = _stand_ty(h_case)
    pis = lambda wp: place_in_stand(wp, h_case)
    P = lambda y, z: (lambda r: (r[0] + ty, r[1]))(_rot_pt(y, z))     # case coords -> world (Y, Z)
    fy, fz = P(FRAME_BOT, 0.0)                    # frame front-bottom edge
    sy, sz = P(BAND_BOT + 24.0, -TOTAL)           # backrest height on the lid
    lip_top = fy + 4.0
    z_front = fz + 1.5 + lip_top * math.tan(math.radians(12))         # front leans back 12 deg
    back_top = (sy, sz - ST_WALL)
    z_back = back_top[1] - back_top[0] / math.tan(math.radians(62))   # straight sloped back
    # side profile in the YZ plane (local x = world Y, local y = world Z): a clean wedge
    prof = (cq.Workplane("YZ")
            .polyline([(0, z_front), (lip_top, fz + 1.5),
                       (back_top[0], back_top[1]), (0, z_back)]).close()
            .extrude((FRAME_W / 2 + ST_WALL), both=True))
    # soften the profile corners (not the ones on the desk), then every edge of the side faces
    corners = [e for e in prof.edges("|X").vals() if e.Center().y > 0.5]
    prof = prof.newObject(corners).fillet(5.0)
    side_edges = [e for e in prof.faces(">X or <X").edges().vals() if e.Center().y > 0.5]
    body = prof.newObject(side_edges).fillet(ST_EDGE_R)

    # pocket for the case (frame + bottom band), small clearance
    pocket = plate_outline(-0.3, TOTAL + 0.3, grow=0.3)
    pocket = pocket.union(slab(-FRAME_W / 2 - 0.3, FRAME_W / 2 + 0.3, BAND_BOT - 0.3, FRAME_BOT + 1,
                               EAR_D0 - 0.3, TOTAL + 0.3))
    pocket = pocket.union(slab(-FRAME_W / 2 - 0.3, FRAME_W / 2 + 0.3, BAND_BOT - 0.3, 200, -0.3, TOTAL + 0.3))
    body = body.cut(pis(pocket))
    # front open between the bottom screws so they stay in view
    body = body.cut(pis(slab(-31.0, 31.0, BAND_BOT - 1, 200, -30, EAR_D0 + 0.01)))
    # USB-C plug cavity under the case (open to the desk), then a cable channel out the back
    uc = LIP + USB_DEPTH_C
    if h_case >= 20:      # straight plug hangs down
        body = body.cut(pis(slab(-9, 9, BAND_BOT - h_case - 10, BAND_BOT + 0.5, uc - 6, uc + 6)))
        cz = P(BAND_BOT - 12, -uc)[1]
        body = body.cut(slab(-5.5, 5.5, -1, 11, -cz - 6, 200))
    else:                 # low: the supplied cable's plug pokes ~5 mm out, then the cable bends straight back
        body = body.cut(pis(slab(-9, 9, BAND_BOT - h_case - 10, BAND_BOT + 0.5, uc - 7, uc + 7)))
        cz = P(BAND_BOT, -uc)[1]
        body = body.cut(slab(-5.5, 5.5, -1, h_case - 1.5, -cz - 4, 200))
    return body


if __name__ == "__main__":
    import os
    os.makedirs("out", exist_ok=True)
    for n, f in (("shell", make_shell), ("lid", make_lid), ("stand", make_stand)):
        p = f()
        cq.exporters.export(p, f"out/{n}.step")
        cq.exporters.export(p, f"out/{n}.stl", tolerance=0.02, angularTolerance=0.1)
        bb = p.val().BoundingBox()
        print(n, "%.1f x %.1f x %.1f" % (bb.xlen, bb.ylen, bb.zlen), "valid", p.val().isValid())


def preview_hardware():
    """Screw heads for renders / fit checks only (not printed)."""
    hw = None
    for sx in (-1, 1):   # M2.5 hex heads on the ears
        h = (cq.Workplane("XY").workplane(offset=-EAR_D0).center(sx * ear_x(), EAR_SCREW_Y)
             .polygon(6, 5.0 / math.cos(math.pi / 6)).extrude(1.7))
        hw = h if hw is None else hw.union(h)
    for sx in (-1, 1):   # M2.5 socket caps on the bottom band
        h = (cq.Workplane("XY").workplane(offset=-EAR_D0).center(sx * BOT_SCREW_X, BOT_SCREW_Y).circle(2.25).extrude(2.5))
        h = h.cut(cq.Workplane("XY").workplane(offset=-(EAR_D0 - 2.5) - 1.3).center(sx * BOT_SCREW_X, BOT_SCREW_Y)
                  .polygon(6, 2.0 / math.cos(math.pi / 6)).extrude(1.4))
        hw = hw.union(h)
    return hw
