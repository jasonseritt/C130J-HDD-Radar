# 3.5" CMDU-style case (Waveshare ESP32-S3-Touch-LCD-3.5)

Proportions follow the real C-130J CMDU, scaled to the 3.5" glass:
- trapezoid mounting ears at the top corners
- a flat mounting band across the bottom
- four forward-facing screws
- the connector strip and ± rocker engraved on the front

The window shows the whole glass, including the WX status and alert strips.
Printed and assembled. The parts were also checked against Waveshare's 3D model of the board, both in place and along the path it drops in on.

| File | Print | Notes |
|---|---|---|
| `FITTEST_*_bottom` | Optional first test (shell + lid pair) | Bottom band screws, 2 standoff sockets, glass edge, USB-C, button pin holes |
| `FITTEST_*_top` | Optional | Ear screws, 2 standoff sockets, glass top edge |
| `CMDU35_shell` | **Face DOWN** (flat front on the bed). Supports only under the set-back ear and band faces | Front details are engraved, so the front prints clean |
| `CMDU35_lid` | Outside face down | Back plate plus the ear and band blocks the screws thread into |
| `CMDU35_stand` | On its flat base | 15 deg desk stand. The supplied USB-C cable bends under the case and runs out the back |

0.4 mm nozzle, 0.2 mm layers, PETG or PLA.

## Hardware: 4 screws, any length from 6 to 14 mm
- 2x **M2.5 hex head**: top ears
- 2x **M2.5 socket cap**: bottom band. These match the real unit's round heads with a hex socket.

Each screw passes through a 2 mm front plate on the shell. It then self-threads into a 2.4 mm hole in the back's ear or band block, which starts right behind that plate.
- **M2.5 x 6**: about 4 mm of thread.
- **M2.5 x 8 or x 10**: comfortable.
- **M2.5 x 14**: ends flush with the back.

The board needs no screws. Its hex standoffs locate in sockets in the back, with 0.4 mm of free play so nothing presses on the LCD.

## Assembly
1. Drop the board face down into the shell from the back. The glass settles against the window lip.
2. Lay the back on. The standoffs drop into its sockets, and its ear and band blocks slide in behind the shell's front plates.
3. Drive the 4 M2.5 screws in from the front.

## Tuning (in `ws35_case.py`)
- `THREAD` 2.4: M2.5 self-threading hole.
- `EAR_FRONT_T` 2.0: shell front plate thickness at the screws.
- `PRELOAD` -0.4: socket floors relative to the standoff ends. Negative means free play.
- `CLR` 0.25: glass edge clearance per side.
- `SOCKET_D` 4.4: standoff socket diameter.
