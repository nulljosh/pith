# 2. What a bit is worth

How small can a file get? The answer has nothing to do with clever programs. It depends on how surprised you are by what is in the file.

## Surprise

<!-- index: bits > cost of an answer; surprise; logarithm -->

A **bit** is the answer to one yes or no question, when both answers are equally likely. A coin toss takes one bit to write down. Heads, 1. Tails, 0.

Now suppose the coin is bent and lands heads 99 times in 100. You could still spend one bit on each toss, but it seems a waste. Most of the time you would only be saying "as you expected".

There is an exact price for each answer. If something had chance `p` of happening and then it happened, writing it down should cost this many bits:

```
cost = log2(1 / p)
```

`log2` asks how many times you must double 1 to reach a number. So something with a 1 in 2 chance costs 1 bit, 1 in 4 costs 2 bits and 1 in 8 costs 3. It works between the whole numbers too.

![What an answer costs, by how likely you thought it was.](art/cost.svg)

```python
import math

for p in 0.999, 0.99, 0.9, 0.5, 0.1, 0.01:
    print(f"chance {p:<5}  cost {math.log2(1 / p):6.3f} bits")
```

```output
chance 0.999  cost  0.001 bits
chance 0.99   cost  0.014 bits
chance 0.9    cost  0.152 bits
chance 0.5    cost  1.000 bits
chance 0.1    cost  3.322 bits
chance 0.01   cost  6.644 bits
```

Look at both ends. When you were almost sure, and right, the answer is nearly free. When you were almost sure, and wrong, it costs a lot. A good compressor is one that is often sure and seldom wrong.

That is the whole game. Everything after this is about making better guesses.

## A meter

<!-- index: Meter -->

We will be asking "what would that cost?" all through the book, so let's build a thing that counts. Save this as `bits.py`.

```python bits.py
import math
from collections import Counter

class Meter:
    """Adds up what a list of yes or no answers would cost to write."""
    def __init__(self):
        self.bits = 0

    def code(self, bit, p):
        """The answer was `bit`, and we thought a 1 had chance p."""
        self.bits += math.log2(1 / (p if bit else 1 - p))
        return bit

def letters_only(data):
    """Bytes needed if all you know is how common each byte is."""
    counts = Counter(data).values()
    return sum(n * math.log2(len(data) / n) for n in counts) / 8
```

`Meter` prices yes or no answers. `letters_only` prices a whole file for a compressor that knows how common each letter is and nothing more. It does not know that `u` comes after `q`, or that `the` is a word.

```python
from bits import letters_only

licence = open("LICENSE", "rb").read()
print("as it is      ", len(licence))
print("letters only  ", round(letters_only(licence)))
print("one letter    ", round(letters_only(b"e" * 1000)))
print("every byte    ", round(letters_only(bytes(range(256)))))
```

```output
as it is       11358
letters only   6285
one letter     0
every byte     256
```

<!-- index: entropy -->

Knowing only that `e` is common and `z` is not already takes almost half off the licence. A file with one letter in it costs nothing at all, once you have said how long it is. A file with every byte used equally often cannot be shrunk this way by even one byte. This number is called the **entropy** of the letters.

## Why nothing shrinks everything

<!-- index: counting argument; noise -->

Every few years somebody announces a program that makes any file smaller. It cannot exist, and you can prove it by counting.

Take every file that is exactly 2 bits long. There are four of them: 00, 01, 10 and 11. Now count the files that are shorter: 0, 1 and the empty one. That is three. If you pack four files into three smaller ones, two of them must share, and then you cannot tell which one you started with.

The same is true at any length. For every file a lossless compressor makes smaller, there has to be another that it makes bigger.

So how does pith get away with it? By being good at files people keep, and bad at noise. Nearly every possible file is noise. Nearly every file on your computer is not.

> **Note** This is why packing a file twice does not help. A well packed file looks like noise, because anything that did not would have been one more thing to guess. Photos and songs are already packed, so they hardly shrink.

When pith meets a block it cannot shrink, it stores it as it is and adds a few bytes of label. So the bad case costs almost nothing.

> **Try it yourself**
> 1. How many bits should it cost to say which day of the week it is? What if you know it is not a weekend?
> 2. Run `letters_only` on a file of your own. Then pack it with pith. What does pith know that `letters_only` does not?
> 3. You think it will rain with chance 0.8. It does. What did the news cost? What if it had stayed dry?
