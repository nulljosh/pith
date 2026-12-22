# 6. Guessing

We have sorted bytes and an order to write them in. Now for the part that makes the file small. We need something that says, before each answer, how likely a yes is.

## Learn from what happened

<!-- index: estimates; adapting -->

The simplest guesser starts at even odds and moves a little toward each answer it sees. If the answers are mostly yes, it climbs. If they turn to no, it comes back down.

The question we will ask first is the one from Chapter 4: is this byte the same as the last one?

```python
from bits import Meter
from sorting import sort

def price(data, rate):
    meter, p = Meter(), 0.5
    for last, now in zip(data, data[1:]):
        bit = meter.code(int(now == last), p)
        p = min(max(p + (bit - p) * rate, 0.001), 0.999)
    return meter.bits / 8

licence = open("LICENSE", "rb").read()
mixed = sort(licence)[0]
for rate in 0.001, 0.02, 0.05, 0.2, 0.5:
    print(f"rate {rate:<5}  as written {price(licence, rate):5.0f} bytes  sorted {price(mixed, rate):5.0f} bytes")
```

```output
rate 0.001  as written   681 bytes  sorted  1344 bytes
rate 0.02   as written   642 bytes  sorted  1195 bytes
rate 0.05   as written   633 bytes  sorted  1160 bytes
rate 0.2    as written   589 bytes  sorted  1194 bytes
rate 0.5    as written   581 bytes  sorted  1533 bytes
```

<!-- index: rate of learning -->

The **rate** is how far it moves each time. The `min` and `max` stop it ever being quite certain. Too low, and it is still making its mind up when the file ends. Too high, and it panics at every surprise. The best rate for sorted text is somewhere in the middle, and it is not the best for everything.

Do not be put off that the sorted column is higher. As written, the answer is almost always no, which is cheap to say, but a no leaves the whole byte still to be spelled out. Sorted, more than half of the bytes are finished with this one answer.

> **Note** Notice what the reader needs in order to follow along: nothing. It starts at 0.5 too, sees the same answers, and moves the same way. The guesser is never written into the file. Both sides grow the same one.

## Two speeds

<!-- index: two speeds; estimates > two speeds -->

A new guesser should learn quickly, since it knows nothing. An old one should be steady. So start with a high rate and let it fall: after `n` answers, move by about one part in `n`.

But a steady guesser is slow to see that things have changed. Pith keeps two of every estimate. One settles down as it sees more, the other never drops below a quick rate, and pith uses the average of the two.

![A slow estimate, a fast one, and the truth they are chasing.](art/speeds.svg)

It sounds like splitting the difference. In practice it beats either one, because they are wrong at different times.

## Ask in context

<!-- index: context; order of a context -->

One estimate for the whole file is a blunt tool. If the last eight bytes were all the same, the next one almost surely is too. If they were all different, it probably is not. Those are two situations, and each should have its own estimate.

What you look at to choose the estimate is called the **context**. In a program it is just the key of a table.

```python
from bits import Meter
from sorting import sort

def price(data, context):
    meter, seen = Meter(), {}
    for i in range(8, len(data)):
        key = context(data[i - 8:i][::-1])
        p, n = seen.get(key, (0.5, 0))
        bit = meter.code(int(data[i] == data[i - 1]), p)
        n = min(n + 1, 30)
        seen[key] = min(max(p + (bit - p) / (n + 0.6), 0.001), 0.999), n
    return meter.bits / 8

mixed = sort(open("LICENSE", "rb").read())[0]
print("nothing             ", round(price(mixed, lambda b: 0)))
print("the last byte       ", round(price(mixed, lambda b: b[0])))
print("the last two        ", round(price(mixed, lambda b: b[:2])))
print("which of 8 are alike", round(price(mixed, lambda b: tuple(x == b[0] for x in b))))
```

```output
nothing              1174
the last byte        1173
the last two         1209
which of 8 are alike 1128
```

`b[0]` is the byte just written, `b[1]` the one before that, and so on. The last line does not care what the bytes are. It only asks which of the last eight equal the newest one, and that turns out to say the most.

The two in the middle are worth a second look. The last two bytes tell you more than the last one does, yet they can cost more, because there are so many pairs. Most are seen once or twice, and an estimate that has seen two answers is not much of an estimate. More detail is not always better. It has to be paid for in learning.

So which context should you use? The next chapter's answer is: all of them.

## When the answer is no

<!-- index: spelling out; bits > of a byte -->

If the byte is not the same as the last one, we still have to say what it is. There are 255 choices left. Pith spells it out as eight yes or no questions, one for each bit of the byte, top bit first. The first asks "is it 128 or more?", the next cuts what remains in half, and so on.

Each of those questions has its own estimate, chosen by the bits so far. There are 255 places you can be in the middle of spelling a byte, so that is 255 estimates for each context. By asking about bits and not bytes, the guesser only ever has to answer one kind of question: how likely is a 1?

> **Try it yourself**
> 1. In the first program, try rates between 0.02 and 0.2. How flat is the bottom?
> 2. Add a context that counts how many of the last eight equal the newest, using `sum`. It has only nine cases. Is it close to the last one?
> 3. Why must the estimate stay between 0.001 and 0.999? Remove `min` and `max` and see.
