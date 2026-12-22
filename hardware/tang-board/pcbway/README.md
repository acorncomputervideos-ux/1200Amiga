# Files to ask for a price: ONE populated board

**DRAFT. For a price only, not for production.** The design has never been built and still needs a review
by an experienced person.

| File | What |
|---|---|
| `tang-board-gerbers.zip` | the board: 4 layers of copper, masks, paste, print, outline, holes |
| `parts-one-board.csv` | parts for one board, with part numbers |
| `placement.csv` | place and direction of every part (mm, all on the top side) |

Text for the request:

> Please quote for a prototype. Price only, please do not start production or buy parts yet.
>
> - Bare boards: your minimum quantity. **Assembled: 1 board**, parts supplied by you (turnkey).
> - 4 layers, FR-4, 1.6 mm, 141.3 x 61.5 mm, not rectangular. Finish: ENIG. 1 oz outside.
> - Order of layers: F_Cu, In1_Cu (ground), In2_Cu, B_Cu.
> - Smallest track and gap 0.1 mm (only at J6, otherwise 0.12 and 0.15 mm), smallest hole 0.2 mm, smallest via 0.4 mm.
> - Impedance: 100 ohm pairs for HDMI (0.12 mm wide, 0.18 mm apart), 90 ohm pairs for USB (0.15 mm wide, 0.15 mm apart),
>   designed for about 0.1 mm between outer and next layer. Please tell us your layer build-up.
> - Parts on the top side only; surface-mounted and through-hole. U6 is a QFN-64 with a metal pad below.
> - M1 and M2: solder only the socket strips. The two modules are not part of the order.
> - Parts marked "ask first" may not be replaced without asking. J9 to J13 and SW1 are still provisional.
> - Please check J6 against its footprint, and tell us about anything that cannot be made or bought.

Before a real order: the review, the height of the USB sockets and the length of the ON/OFF button in the
real case, and the way the contacts of J5 and J14 face.

The files are made by `../make_order_files.py` from the finished board. Run it again after every change.
Part numbers were chosen from catalogues; stock was not checked.
