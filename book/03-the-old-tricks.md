# 3. The old tricks

People have been making files smaller since the 1950s. Three ideas from before pith are worth knowing. Two of them it does without, and one it leans on heavily.

## Say how many

<!-- index: run-length coding; runs -->

If something repeats, say it once and say how many times. That is **run-length coding**.

```python
from itertools import groupby

def runs(text):
    return " ".join(f"{len(list(same))}{letter}"
                    for letter, same in groupby(text))

print(runs("aaaaaaaabbbbbbbbbbbbbaaa"))
print(runs("compression"))
```

```output
8a 13b 3a
1c 1o 1m 1p 1r 1e 2s 1i 1o 1n
```

It is lovely on the first line and hopeless on the second. Fax machines are built on it, since a page is mostly long stretches of white. English has no such stretches. The only runs in it are double letters.

Keep it in mind, though. If something could turn English *into* long runs, this would suddenly be a good idea. Chapter 4 does that.

## Give common things short names

<!-- index: Huffman, David; codes, short -->

Morse code gives `e` a single dot and `q` four signals, because `e` turns up far more. In 1951 a student called David Huffman found the best possible way to hand out short codes, as long as each letter gets a whole number of bits.

That last part is the catch. Suppose you are 99 percent sure of the next letter. Its fair price is 0.014 bits, but the shortest code there is takes 1 bit. That is seventy times too much. Chapter 8 shows how to pay the fair price.

## Point backwards

<!-- index: copies; Lempel, Abraham; Ziv, Jacob; gzip > how it works -->

The third trick is from Abraham Lempel and Jacob Ziv, in 1977. If you have seen a phrase before, do not write it again. Say how far back it was and how long it is.

```python
def copies(text):
    out, i = [], 0
    while i < len(text):
        length, back = 0, 0
        for start in range(i):
            n = 0
            while i + n < len(text) and text[start + n] == text[i + n]:
                n += 1
            if n > length:
                length, back = n, i - start
        if length < 4:
            length = 1
            out.append(text[i])
        else:
            out.append(f"<{back},{length}>")
        i += length
    return "".join(out)

print(copies("the rain in spain falls mainly on the plain in spain"))
print(copies("ha" + "haha" * 5))
```

```output
the rain in sp<9,4>falls mainly on <34,4>pl<35,12>
ha<2,20>
```

Read `<9,4>` as "go back 9 letters and copy 4". The second line copies from text it has not finished writing yet, and it works, because each letter is there by the time it is needed.

This is the heart of gzip, zip, PNG pictures, xz, and most of what squeezes web pages. It is fast to undo: just copy. That is why gzip is still everywhere.

But it sees only exact repeats. Compare `the rain` and `the train`. After `the ` you would guess that an `r` or a `t` or a `p` is likely, and a `z` is not. A copy cannot say that. It is all or nothing.

## Guessing instead

<!-- index: prediction; Shannon, Claude -->

The other road goes back further, to Claude Shannon in 1948. Guess the next letter. Say how sure you are of each choice. Then pay only for how wrong you were.

In 1951 Shannon tried it with people. He showed them some text, covered the rest, and had them guess letter by letter. They were right so often that he put English at somewhere around 1 bit a letter. A plain file spends 8.

Pith takes this road. It has three jobs: put the file in an order that makes guessing easy, guess, and write down the surprises. The next chapter is about the order.

> **Try it yourself**
> 1. What does `copies` make of your own name written three times?
> 2. Change `length < 4` to `length < 2`. The output has more copies in it. Is it better?
> 3. Cover this sentence with your hand and uncover it one letter at a time, guessing each. How often are you right?
