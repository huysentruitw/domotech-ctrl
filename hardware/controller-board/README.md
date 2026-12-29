# Controller board

PCB for the Domotech Controller: 110 x 72 mm, two layers, through-hole parts only. It replaces the prototype and adds two
relays. Made with KiCad 10.

![3D view](docs/board-3d.png)

| File | What |
|---|---|
| `controller-board.kicad_pro` | KiCad project with the schematic and the board |
| `docs/schematic.pdf` | Schematic |
| `docs/print-1-to-1.pdf` | Print at 100% to check the fit of the housing and the parts |
| `fabrication/controller-board-rev-A-gerbers.zip` | Gerber and drill files for the PCB manufacturer |
| `fabrication/parts-list.csv` | Parts list |

Order it as: 2 layers, 1.6 mm FR-4, 35 um (1 oz) copper.

## Connections

| Signal | GPIO |
|---|---|
| RS-485 TX / RX / DE | 42 / 41 / 40 |
| Status LED | 39 |
| Relay 1 | 47 |
| Relay 2 | 21 |

A high level switches a relay on. **The firmware does not control these two relays yet.**

- **Bus connector**: B, A, GND, 24 V DC. The supply also feeds the relay coils.
- **Relay connectors**: NC, NO, COM. Low voltage only, 50 V at most, up to about 6 A. The board is not made for 230 V.
- **JP1**: 5 V to the ESP32 board. Remove it before connecting USB: the ESP32 board must not get 5 V from two sides.
- **JP2**: 120 ohm bus termination. Fit it only when this board is at the end of the bus.

## Before ordering

1. Print `docs/print-1-to-1.pdf` at 100% and measure that the outline is 110 x 72 mm.
2. Put the ESP32 board on it. The sockets fit two row spacings: 25.4 mm (outer row) and 22.86 mm (inner row).
3. Put the print in the housing. Pads stay at least 3.6 mm away from the long edges.
4. Check the height under the cover: the ESP32 board on its sockets is about 16 mm high, and C4 may be higher.
5. Check that the coil L1 is a Neosid Sd75 of 100 uH (7.5 x 4.6 mm, pitch 5 mm). It is rated for 380 mA.
