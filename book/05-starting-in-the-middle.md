# 5. Starting in the middle

The bytes are sorted. Now they have to be written, one after another, each guessed from the ones already written. In what order?

Nearly every compressor goes front to back without asking. Pith tried three other ways first. This chapter is about what went wrong with two of them.

## A tempting idea

<!-- index: halving; order of writing > halving -->

When you guess a byte, it helps to know its neighbours. Going front to back you only ever know one side. What if you knew both?

Write the middle byte first. Then the middle of each half. Then the middle of each quarter, and so on. By the last round, every byte you write has a known neighbour on its left *and* on its right. That last round is half of the file.

Versions 2 and 3 of pith did this. The last round really was cheap, and the file came out bigger all the same.

![Two orders from the middle. The number in each box is when it is written.](art/orders.svg)

The trouble is the early rounds. The first byte knows nothing. The next two are guessed from a byte a quarter of a file away, which is as good as knowing nothing. Those early bytes cost full price, and there are more of them than you would think.

This program measures it: for each byte, how far away is the nearest one already written?

```python
def halving(n):
    order, gaps = [], [(0, n)]
    while gaps:
        nexts = []
        for a, b in gaps:
            if a < b:
                middle = (a + b) // 2
                order.append(middle)
                nexts += [(a, middle), (middle + 1, b)]
        gaps = nexts
    return order

def outward(n):
    middle, order = n // 2, []
    for i in range(n - middle):
        order += [middle + i, middle - 1 - i]
    return [i for i in order if i >= 0]

def nearest(order):
    """The distance to the nearest byte already written, for each byte after the first."""
    known, found = {order[0]}, []
    for i in order[1:]:
        d = 1
        while i - d not in known and i + d not in known:
            d += 1
        found.append(d)
        known.add(i)
    return found

for name, order in ("halving", halving(1000)), ("outward", outward(1000)):
    d = nearest(order)
    print(f"{name}  neighbour known {d.count(1):4}  average distance {sum(d) / len(d):.2f}")
```

```output
halving  neighbour known  511  average distance 4.45
outward  neighbour known  999  average distance 1.00
```

With halving, about half of the bytes have a neighbour. Going outward, all of them do.

## Out from the middle

<!-- index: middle-out; walks; order of writing > outward -->

So version 4 kept the middle and dropped the halving. Start at the middle byte and move out one step at a time, to the right and to the left. The byte just written is always right next door. With the same model behind it, this beat halving by about 5 percent.

![Two walks leave the middle at the same moment and never meet.](art/walks.svg)

It gives you two **walks**: one from the middle to the end, and one from the middle back to the start. Each needs only its own bytes. The right-hand walk never looks left, and the left-hand walk never looks right.

That means they can run at the same time, on two cores. Not only when packing. The reader can do it too, because it knows where the middle is, and each walk's output is kept apart.

## Is it smaller, then?

<!-- index: middle-out > what it costs -->

No, and it is worth being plain about it. One long walk from front to back is a hair smaller, because its guesser never has to start over. Here is the same model in three orders, over the whole Canterbury corpus, a set of test files that people have measured compressors on since 1997:

| Order | Bytes | Cores at once |
|---|---:|---:|
| one walk, front to back | 429,389 | 1 |
| two walks, out from the middle | 429,737 | 2 |
| two halves, each front to back | 430,170 | 2 |

Middle-out costs 0.08 percent and halves the waiting. If you want two cores, starting in the middle is also a hair better than cutting the file in half, since both walks begin in the same neighbourhood.

What makes pith's files small is the guessing. What makes the guessing bearable is the middle.

> **Note** Those numbers are from version 5, before the tricks in Chapter 9 were added. Pith is a good deal smaller now, in every order.

> **Try it yourself**
> 1. Print `halving(15)` and `outward(15)` and check them against the figure.
> 2. Front to back, how many bytes have a known neighbour? So what does outward gain on it?
> 3. Could there be four walks at once? Where would they start, and what would it cost?
