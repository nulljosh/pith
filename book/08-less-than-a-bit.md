# 8. Writing less than a bit

The meter says an answer we were 99 percent sure of costs 0.014 bits. A file is made of whole bits. How do you write down a hundredth of one?

You do not. You write many answers down together, as a single number.

## One long number

<!-- index: arithmetic coding -->

Picture a line from 0 to 1. The first answer cuts it in two, and the size of each piece is the chance you gave it. If yes had chance 0.8, yes gets the first 0.8 of the line and no gets the rest. Keep the piece that came true. The next answer cuts that piece the same way. And so on, down and down.

![Each answer keeps a piece of the line, as wide as it was likely.](art/coder.svg)

At the end you have a tiny piece of the line, and any number inside it stands for the whole list of answers. To read it back, make the same cuts and see which side the number falls on.

```python
from fractions import Fraction
from math import log2

answers = [(1, Fraction(8, 10)), (1, Fraction(9, 10)),
           (0, Fraction(3, 4)), (1, Fraction(1, 2))]
low, width = Fraction(0), Fraction(1)
for bit, p in answers:
    if bit:
        width *= p
    else:
        low += width * p
        width *= 1 - p
    said = "yes" if bit else "no"
    print(f"{said:<4} from {float(low):.4f}  width {float(width):.4f}")
print(f"{log2(1 / width):.2f} bits to name a piece this wide")
```

```output
yes  from 0.0000  width 0.8000
yes  from 0.0000  width 0.7200
no   from 0.5400  width 0.1800
yes  from 0.5400  width 0.0900
3.47 bits to name a piece this wide
```

See what happens to the width. A likely answer hardly narrows it. An unlikely one cuts it to a sliver, and a sliver takes more digits to point at. How many? `log2(1 / width)` bits, and the width is all the chances multiplied together. So the cost of the list is the sum of the costs from Chapter 2, exactly. The only waste is rounding up at the very end, once per file and not once per letter.

This is **arithmetic coding**. It is why pith can be wrong by a hair and pay by a hair.

## With ordinary numbers

<!-- index: Writer; Reader; range coder -->

A real file would need a fraction with thousands of digits. The way out is to notice that once the top digits of both ends of the piece agree, they will never change again. Write them out, forget them, and zoom in.

Here is one that keeps 32 bits at a time and writes a byte whenever the top byte is settled. `Reader` is its mirror.

```python coder.py
class Writer:
    def __init__(self):
        self.low, self.high, self.out = 0, 0xFFFFFFFF, bytearray()

    def code(self, bit, p):
        cut = self.low + int((self.high - self.low) * p)
        if bit:
            self.high = cut
        else:
            self.low = cut + 1
        while self.low >> 24 == self.high >> 24:
            self.out.append(self.low >> 24)
            self.low = self.low << 8 & 0xFFFFFFFF
            self.high = self.high << 8 & 0xFFFFFFFF | 255
        return bit

    def finish(self):
        return bytes(self.out) + self.high.to_bytes(4, "big")

class Reader:
    def __init__(self, data):
        self.low, self.high, self.data = 0, 0xFFFFFFFF, data
        self.value, self.at = int.from_bytes(data[:4], "big"), 4

    def code(self, _, p):
        cut = self.low + int((self.high - self.low) * p)
        bit = int(self.value <= cut)
        if bit:
            self.high = cut
        else:
            self.low = cut + 1
        while self.low >> 24 == self.high >> 24:
            self.low = self.low << 8 & 0xFFFFFFFF
            self.high = self.high << 8 & 0xFFFFFFFF | 255
            self.value = self.value << 8 & 0xFFFFFFFF
            self.value |= self.data[self.at]
            self.at += 1
        return bit
```

Both have a `code` that takes an answer and a chance and hands back the answer, just as `Meter` does. The writer is told the answer. The reader ignores what it is told and finds out. So the same `Model` can drive any of the three without knowing which it has. That is why `walk` puts back the byte it gets: when reading, that is where the file comes from.

```python
import random
from bits import Meter
from coder import Reader, Writer

random.seed(1)
answers = [int(random.random() < 0.99) for _ in range(100000)]
meter, writer = Meter(), Writer()
for bit in answers:
    meter.code(bit, 0.99)
    writer.code(bit, 0.99)
packed = writer.finish()
print("answers        ", len(answers))
print("fair price     ", round(meter.bits / 8), "bytes")
print("really written ", len(packed), "bytes")

reader = Reader(packed)
back = [reader.code(None, 0.99) for _ in answers]
print("read back      ", back == answers)
```

```output
answers         100000
fair price      1041 bytes
really written  1044 bytes
read back       True
```

A hundred thousand answers, in about a thousand bytes. That is a twelfth of a bit each, and as good as the theory allows.

## Both sides must agree

<!-- index: integers, why pith uses only; floating point -->

The reader has to make exactly the cuts the writer made. If one of them is off by a single step, every answer after that point is rubbish.

Our Python uses numbers with a decimal point. Those are rounded, and two computers may round `math.exp` a little differently in the last digit. A file packed on one might not open on the other. For a toy that is a risk you can take. For a file somebody wants back in ten years it is not.

So nothing in pith has a decimal point. Chances are whole numbers out of 65,536. Scores are whole numbers too, and the curves for stretch and squash are read from a table of whole numbers. Adding and multiplying those gives the same answer on every processor there is. The tests pack the same data on an Intel machine and an ARM one and check that both make the same file, byte for byte.

> **Try it yourself**
> 1. In the first program, change the third answer to a yes. How many bits does the list cost now?
> 2. Give the writer 0.99 and the reader 0.98. How many answers come back right before it goes wrong?
> 3. `finish` writes four bytes. Could it write fewer?
