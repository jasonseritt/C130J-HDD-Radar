# 3.5" CMDU-style case (Waveshare ESP32-S3-Touch-LCD-3.5)

Revision history: **v0.8** the lid's standoff sockets are 0.5 mm deeper, leaving 0.4 mm of free play instead of a 0.1 mm squeeze.
Pressure at the corners was washing out the LCD. Only the lid changed; a v0.7 shell is still good.
**v0.7** the opening behind the window is glass-sized all the way to the back, so the board drops in from behind.

Proportions follow the real C-130J CMDU, scaled to the 3.5" glass:
- trapezoid mounting ears at the top corners
- a flat mounting band across the bottom
- all four screws face forward
- a connector strip on the top border
- the ± rocker on the left border

The parts were checked against Waveshare's 3D model of the board, both in place and along the insertion path.

| File | Print | Notes |
|---|---|---|
| `FITTEST_*_bottom` | Print first (shell + lid together) | Bottom band screws, 2 standoff sockets, glass edge, USB-C, button pin holes |
| `FITTEST_*_top` | Then this pair | Ear screws, 2 standoff sockets, glass top edge |
| `CMDU35_shell` | Face UP (open back on the bed), no supports | |
| `CMDU35_lid` | Outside face DOWN | Standoff sockets point up |
| `CMDU35_stand` | On its flat base | 15 deg desk stand. *Not test-printed yet.* |

## Hardware: just 4 screws
- 2x **M2.5 x 14 hex head**: top ears
- 2x **M2.5 x 14 socket cap**: bottom band

All four face forward and self-thread into 2.4 mm holes in the lid. The board needs no screws: its hex standoffs locate in sockets in the lid.

## Tuning (in `ws35_case.py`)
- `PRELOAD` -0.4: socket floors relative to the standoff ends. Negative means free play. If the board rattles, try -0.2; if the LCD still shows pressure, try -0.6.
- `CLR` 0.25: glass edge clearance per side.
- `SOCKET_D` 4.4: standoff socket diameter.
- `THREAD` 2.4: M2.5 self-threading hole.
