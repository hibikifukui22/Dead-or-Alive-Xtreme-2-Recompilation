# DOAX2 save format (`ups.dat`)

The recomp stores the Xbox 360 save package unpacked, so the game data file
is a plain file:

    userdata/<profile XUID>/544307D2/00000001/ups.dat/ups.dat   (51,200 bytes)

On a real Xbox it sits inside a CON package; tools for the console must
extract and re-sign it. The recomp does not check signatures, so the file can
be edited in place. All values are big-endian. There is no checksum inside
the file.

Reverse engineered from "Dead or Alive Xtreme 2 - Save Editor" (2012, .NET),
by disassembling its `DoAX2` classes, and checked against a real save.
Thanks to mc711 for bringing the editor up in
[issue 20](https://github.com/hibikifukui22/Dead-or-Alive-Xtreme-2-Recompilation/issues/20) and to the
[360haven forum](https://www.360haven.com/forums/showthread.php/12067-Dead-or-Alive-Xtreme-2-Save-Editor)
for posting it.

## Header

| Offset | Size | Field |
|---|---|---|
| 0x00 | 8 | profile XUID |
| 0x08 | ... | profile name, UTF-16BE |
| 0x70 (112) | u32 | total play time in milliseconds |

## Money

`26396 + girl * 4`: u32 per girl. Keep it at or below 9,999,999: players
report that 99,999,999 crashes the game.

Girl order (everywhere in the file): 0 Tina, 1 Kasumi, 2 Helena, 3 Lei Fang,
4 Ayane, 5 Hitomi, 6 Lisa, 7 Christie, 8 Kokoro.

## Inventories

`26436 + girl * 408`: 51 slots of 8 bytes. The game shows only slots 1-48
(indices 0-47); items placed in slots 49-51 exist in the file but never
appear in game.

| Bytes | Field |
|---|---|
| 0-1 | item ID (0xFFFF = empty) |
| 2-3 | amount / counter (e.g. State-of-the-Art Camera) |
| 4 | state: 0 none, 1 (camera, seen in saves), 2 worn swimsuit, 3 worn accessory, 4 worn item, 10-19 present wrapped by Tina, Kasumi, Helena, Lei Fang, Ayane, Hitomi, Lisa, Christie, Kokoro, Zack |
| 5 | position, unique per girl (0-47 or 1-48 in real saves; 255 for empty slots and the slot 51 entry) |
| 6-7 | wrapping paper ID (706-755), kept after the present is opened |

Slot 51 (index 50) holds a special entry (values 767-770, order 255) that is not an
item. The old editor rewrote byte 5 with the slot number and only knew
wrapping papers 706-730; opening a slot whose wrapping is above 730 failed
(the "error on Kasumi": her starting ribbon has wrapping 741). Editors should
keep every byte they do not change.

Item IDs: 0 "Nude", 1-311 swimsuits, 312-487 accessories, 488-705 items.

## Collections

Entry per item: `34000 + id * 4` (4 bytes), where `id` is the same item ID
as in inventories. The collection lists skip some IDs: swimsuits are 1-311
and accessories 312-487 in order; the 143 collectable items are 488-607,
609-625, 627 and 691-695 (list position `488 + n`, then above 625 add 65,
above 624 add 2, above 607 add 1). IDs 608 (Volleyball), 626 (film),
628-690 (the "(Variant n)" sets) and 696-705 have no collection entry.

Each girl has a 2-bit status: 00 locked, 01 known (shown as an empty star),
11 unlocked (available in the collection).

| Byte | Bits 0-1 | Bits 2-3 | Bits 4-5 | Bits 6-7 |
|---|---|---|---|---|
| entry + 3 | Tina | Kasumi | Helena | Lei Fang |
| entry + 2 | Ayane | Hitomi | Lisa | Christie |
| entry + 1 | Kokoro | | | |

Swimsuit ranges by girl: Ayane 1-36, Kokoro 37-75, Christie 76-109,
Helena 110-141, Hitomi 142-175, Kasumi 176-211, Leifang 212-244,
Lisa 245-277, Tina 278-311.
