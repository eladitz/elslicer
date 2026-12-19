# Elslicer on the Snapmaker U1: slicing tests

**Nothing here has been printed on a U1 yet.** These are slicing results: they show that Elslicer's makers and painted patterns become valid U1 G-code that uses its toolheads. They say nothing about how the print comes out.

![Three painted patterns, drawn from the G-code](2-painted-patterns.jpg)
![Block Figures and Mirror Birds, drawn from the G-code](3-makers-sliced.jpg)

The pictures are drawn from the outer walls and top surfaces in the sliced G-code, one colour for each toolhead.

## Results

19 December 2026, Elslicer 1.2.0, sliced from the command line. Printer `Snapmaker U1 (0.4 nozzle)`, process `0.20 Standard @Snapmaker U1 (0.4 nozzle)`, `Generic PLA @U1 0.4 nozzle` in all four toolheads. The profiles are OrcaSlicer's own.

| Model | Toolheads used | Filament changes | Model | Prime tower | Estimated time |
|---|---|---|---|---|---|
| Camouflage, painted on a 60 mm ball | 4 | 852 | 78.6 g | 49.9 g | 7 h 34 min |
| Digital camouflage, same ball | 4 | 853 | 72.4 g | 50.0 g | 7 h 11 min |
| Splinter, same ball | 4 | 699 | 44.9 g | 41.1 g | 4 h 48 min |
| Block Figures, one figure | 4 | 112 | 3.8 g | 6.8 g | 46 min |
| Mirror Birds, an eagle | 2 | 42 | 12.3 g | 2.8 g | 1 h 19 min |
| Flutes, an ocarina | 2 | 353 | 54.0 g | 20.5 g | 3 h 27 min |
| Micro Didgeridoo | 2 | 267 | 229.0 g | 45.5 g | 8 h 38 min |

- No filament was flushed on a change. What is lost is the prime tower.
- The tower is a large share of a small print with many changes. Bringing that down is the first thing to work on with a real U1.
- All extrusion after the first layer change stays inside the U1's bed area.

## A bug these tests found

The online makers wrote a one-part model's filament only on the part. Orca reads it from the object, so those pieces all came out in filament 1: the figure used 2 toolheads instead of 4. It was fixed on the website the same day, and the table was sliced after the fix.

## Pattern tests

`tests/libslic3r`, tag `[PatternPaint]`: 3 test cases, 121 assertions, all passing. They check that stripes land on the right filament at the right height, that a big object is painted more coarsely to stay within the triangle budget, and that every one of the 33 patterns uses each of its colours. 30 of the 33 need four filaments or fewer.

## Repeat it

1. Choose the Snapmaker U1 (0.4 nozzle) printer, the 0.20 Standard process and four PLA filaments.
2. Open a file from [models](models) and slice it.

The flute and didgeridoo are too large to keep here. Make them at [ai.itzkin.com/makers](https://ai.itzkin.com/makers/): an ocarina, and a didgeridoo with its trim in filament 2.

If the four filaments are identical, the command line turns the prime tower off for the painted files. Load four different ones to get the numbers above.
