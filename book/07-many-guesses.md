# 7. Many guesses, one answer

The last chapter ended with several contexts, each of them right about some things. Picking the best one would waste the rest. This chapter puts them to work together.

## Averages are not enough

<!-- index: mixing; averages, why not to use -->

Say one guesser puts the chance of a yes at 0.5 and another at 0.99. The plain average is about 0.75. That is a poor answer. The first guesser is not saying "maybe". It is saying "I have no idea", and the one that does have an idea should win.

There is a scale on which this works out by itself. Turn each chance into a score:

```
score = ln(p / (1 - p))
```

An even chance scores 0. A likely yes is above 0 and a likely no is below. The surer you are, the further out you go, and it never stops. Now adding does the right thing. A guesser with no idea adds 0 and leaves the others alone. Two guessers who are each fairly sure add up to one who is very sure.

<!-- index: stretch; squash; Mixer -->

Going to a score is called **stretch** and coming back is **squash**.

```python mixing.py
import math

def stretch(p):
    """A chance to a score."""
    return math.log(p / (1 - p))

def squash(x):
    """A score back to a chance."""
    return 1 / (1 + math.exp(-x))

def keep(p):
    """Never quite certain."""
    return min(max(p, 0.001), 0.999)

class Mixer:
    """Blends several chances into one, and learns which to trust."""
    def __init__(self, n):
        self.weights = [0.4] * n

    def mix(self, chances):
        self.x = [stretch(p) for p in chances]
        score = sum(w * x for w, x in zip(self.weights, self.x))
        self.p = keep(squash(score))
        return self.p

    def learn(self, bit):
        for i, x in enumerate(self.x):
            self.weights[i] += 0.02 * (bit - self.p) * x
```

```python
from mixing import squash, stretch

for p in 0.01, 0.5, 0.9, 0.99, 0.999:
    print(f"chance {p:<5}  score {stretch(p):6.2f}")
print()
print("0.5 with 0.99  ", round(squash(stretch(0.5) + stretch(0.99)), 3))
print("0.9 with 0.9   ", round(squash(stretch(0.9) + stretch(0.9)), 3))
print("0.9 with 0.1   ", round(squash(stretch(0.9) + stretch(0.1)), 3))
```

```output
chance 0.01   score  -4.60
chance 0.5    score   0.00
chance 0.9    score   2.20
chance 0.99   score   4.60
chance 0.999  score   6.91

0.5 with 0.99   0.99
0.9 with 0.9    0.988
0.9 with 0.1    0.5
```

## Learning whom to trust

<!-- index: weights; learning rate > of a mixer -->

Not every guesser deserves the same say, so each score is multiplied by a **weight** before it is added. And nobody has to choose the weights. After each answer, `learn` looks at how wrong the blend was and moves every weight a little. A guesser that leaned the right way gains weight. One that leaned the wrong way loses some. One that said nothing is left as it was.

![Each guess is stretched, weighed and added, and the sum is squashed back into a chance.](art/mixer.svg)

If this looks like a neural network, it is: a very small one, with one layer and three or four inputs. It learns from the file as it packs, and the reader's copy learns the same things at the same moments. It was Matt Mahoney who showed, around 2005, how well this works for packing files. His PAQ programs, and the ones that grew out of them, still hold most of the records.

Here are the contexts from Chapter 6 again, alone and then mixed.

```python
from bits import Meter
from mixing import Mixer, keep
from sorting import sort

mixed = sort(open("LICENSE", "rb").read())[0]
ways = {
    "nothing": lambda b: 0,
    "the last byte": lambda b: b[0],
    "the last two": lambda b: b[:2],
    "which of 8 are alike": lambda b: tuple(x == b[0] for x in b),
}

def price(contexts):
    meter, mixer, seen = Meter(), Mixer(len(contexts)), {}
    mixer.weights = [1 / len(contexts)] * len(contexts)
    for i in range(8, len(mixed)):
        behind = mixed[i - 8:i][::-1]
        spots = [seen.setdefault((k, context(behind)), [0.5, 0])
                 for k, context in enumerate(contexts)]
        same = int(mixed[i] == mixed[i - 1])
        bit = meter.code(same, mixer.mix([p for p, n in spots]))
        mixer.learn(bit)
        for s in spots:
            s[1] = min(s[1] + 1, 30)
            s[0] = keep(s[0] + (bit - s[0]) / (s[1] + 0.6))
    return round(meter.bits / 8)

for name, context in ways.items():
    print(f"{name:<22}{price([context])}")
print(f"{'all four, mixed':<22}{price(ways.values())}")
```

```output
nothing               1175
the last byte         1165
the last two          1179
which of 8 are alike  1121
all four, mixed       1097
```

The blend beats the best of them. It nearly always does. That is why, when somebody has a new idea for a context, they do not have to prove it is better than the old ones. They add it to the mix and see if the total falls.

## The whole model

<!-- index: Model; walks > in the program -->

Now we can write the real thing. `Model` takes a byte apart into questions, as in Chapter 6: first "the same again?", then, if not, eight bits. It asks three contexts about the first question and four about the others.

It is given a `coder` and hands it every answer. Today that will be a `Meter`, which only counts. In the next chapter it will be something that writes.

```python model.py
from bits import Meter
from mixing import Mixer, keep
from sorting import sort

class Model:
    """Turns a byte into yes or no answers, and guesses each one."""
    def __init__(self):
        self.seen = {}
        self.same, self.spell = Mixer(3), Mixer(4)

    def answer(self, coder, bit, question, mixer, clues):
        spots = [self.seen.setdefault((question, i, clue), [0.5, 0])
                 for i, clue in enumerate(clues)]
        bit = coder.code(bit, mixer.mix([p for p, n in spots]))
        mixer.learn(bit)
        for spot in spots:
            spot[1] = min(spot[1] + 1, 30)
            spot[0] = keep(spot[0] + (bit - spot[0]) / (spot[1] + 0.6))
        return bit

    def byte(self, coder, byte, last):
        """last holds the six bytes just written, the newest first."""
        alike = tuple(b == last[0] for b in last)
        clues = [last[0], last[:2], alike]
        same = int(byte == last[0])
        if self.answer(coder, same, 0, self.same, clues):
            return last[0]
        node = 1
        for shift in range(7, -1, -1):
            clues = [0, last[0], last[1], last[:2]]
            bit = byte >> shift & 1
            bit = self.answer(coder, bit, node, self.spell, clues)
            node = node * 2 + bit
        return node - 256

def walk(coder, data, places):
    model, last = Model(), (0,) * 6
    for i in places:
        data[i] = model.byte(coder, data[i], last)
        last = (data[i],) + last[:5]

def price(data):
    """Bytes needed for data, if it is sorted and then guessed."""
    meter, mixed = Meter(), bytearray(sort(data)[0])
    walk(meter, mixed, range(len(mixed)))
    return round(meter.bits / 8)
```

`node` is the bits so far with a 1 in front, so it says both what they were and how many. `walk` visits the places it is given, in that order, and starts with a fresh model. It puts back into `data` whatever `byte` returns, which looks pointless when we are packing. Hold on to that thought until Chapter 8.

```python
from bits import Meter, letters_only
from model import price, walk
from sorting import sort

licence = open("LICENSE", "rb").read()
print("letters only    ", round(letters_only(licence)))
print("sorted, guessed ", price(licence))

mixed = bytearray(sort(licence)[0])
n, m = len(mixed), len(mixed) // 2
right, left = Meter(), Meter()
walk(right, mixed, range(m, n))
walk(left, mixed, range(m - 1, -1, -1))
print("middle to end   ", round(right.bits / 8))
print("middle to start ", round(left.bits / 8))
```

```output
letters only     6285
sorted, guessed  3578
middle to end    1570
middle to start  2029
```

The licence costs about a third of its size, and the two walks together cost a little more than the single one. That is the price of starting over, as Chapter 5 promised. It is larger here than the 0.08 percent in that table because this file is so short, and a new model spends its first few hundred bytes learning.

## One last look

<!-- index: Corrector; correction -->

The mixer can still be too sure of itself, or not sure enough. Pith adds a last step. It keeps a table of how often it turned out right when it gave about this answer. If it says 0.95 and is right only nine times in ten, the table learns that, and pulls the next 0.95 halfway toward 0.9.

> **Try it yourself**
> 1. Remove one clue from `Model.byte` and price the licence again. Which one matters most?
> 2. Add one. Try the third byte back, or how many of the last six are alike.
> 3. Change the 0.02 in `Mixer.learn`. What happens at 0.2, and at 0.002?
