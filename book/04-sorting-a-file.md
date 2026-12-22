# 4. Sorting a file

Here is one of the strangest good ideas in computing. If you sort the letters of a file, it becomes very easy to pack. Of course, you also lose the file. In 1994 Michael Burrows and David Wheeler found a way to sort it and still get it back.

## Sort by what comes next

<!-- index: Burrows-Wheeler transform; sorting; BWT => Burrows-Wheeler transform -->

Do not sort the letters by themselves. Sort them by what comes *after* them.

Take the word `banana`. Write down every ending it has: `banana`, `anana`, `nana` and so on, down to the empty one. Sort those endings as a dictionary would. Then, for each one, write the letter that came just before it.

![Every ending of banana, sorted. The letter before each one makes the new order.](art/sort.svg)

You get `annbaa`. The three `a`s and two `n`s have mostly found each other. It hardly matters in six letters. In a long file it matters a great deal.

Think about every place the licence says `he `. What letter comes before? Nearly always `t`. Sorting puts all those endings side by side, so all those `t`s land side by side too. The computer did not have to know any English. It only had to sort.

This is the **Burrows-Wheeler transform**. Here it is, with the way back. Save it as `sorting.py`.

```python sorting.py
def sort(s):
    """The bytes of s, ordered by what comes after each one."""
    ends = sorted(range(len(s) + 1), key=lambda i: s[i:])
    return bytes(s[i - 1] for i in ends if i), ends.index(0)

def unsort(b, first):
    """Undo sort. `first` is where the whole of s came in the list."""
    b = list(b[:first]) + [-1] + list(b[first:])
    order = sorted(range(len(b)), key=lambda i: b[i])
    row, out = order[first], bytearray()
    while len(out) < len(b) - 1:
        out.append(b[row])
        row = order[row]
    return bytes(out)
```

```python
from sorting import sort, unsort

mixed, first = sort(b"banana")
print(mixed, first)
print(unsort(mixed, first))

licence = open("LICENSE", "rb").read()
mixed, first = sort(licence)
print(mixed[6000:6060])
print("all back:", unsort(mixed, first) == licence)
```

```output
b'annbaa' 4
b'banana'
b'ssssssssssssscccsccc   tttttttttttttttttttttt  ttttttttttttt'
all back: True
```

Look at that third line. It came from ordinary English, and it is mostly the same few letters over and over.

## How can that be undone?

<!-- index: Burrows-Wheeler transform > undoing -->

It feels as if the order must be gone. It is not, and the reason is short.

You have the sorted-by-ending letters, and you can sort those once more, by themselves, to get the first letter of every ending. The two lists hold the same letters, and here is the useful part: the first `a` in one is the *same* `a` as the first `a` in the other, and the second is the second, and so on. Both lists put equal letters in order of what follows them.

So from any letter you can step to the one next to it in the file, then the next. Start from the right place and walk the whole thing back out. The only extra you need to keep is where to start, one number.

> **Note** `sorted` in Python keeps equal things in the order it found them. `unsort` depends on that. It is what makes the first `a` match the first `a`.

## What it buys

Let's count how often a byte is the same as the one before it.

```python
from sorting import sort

def same_again(data):
    return sum(a == b for a, b in zip(data, data[1:])) / len(data)

licence = open("LICENSE", "rb").read()
print(f"as written  {same_again(licence):.0%}")
print(f"sorted      {same_again(sort(licence)[0]):.0%}")
```

```output
as written  10%
sorted      59%
```

More than half the time, the next byte is simply the last one again. Run-length coding was hopeless on English. On sorted English it would work.

`letters_only` would not notice any of this. It gives the same price before and after, because the same letters are there. We need a guesser that looks at what it has just seen.

## Doing it quickly

<!-- index: suffix array; SA-IS -->

`sort` keeps a copy of every ending while it works. For the licence that is 64 MB. For a file of one megabyte it would be 500 GB. A list of sorted endings is called a **suffix array**, and there are good ways to build one. Pith uses a method called SA-IS, from 2009, which takes time in proportion to the length of the file. It sorts a few carefully chosen endings, and the order of all the rest follows from those.

It is under a hundred lines, in `src/sais.hpp`, and the hardest code in pith to follow. You can treat it as a faster `sorted`.

> **Try it yourself**
> 1. Sort `mississippi` by hand, then check with `sort`.
> 2. Print another stretch of the sorted licence. Can you tell what the endings were from the letters before them?
> 3. What does `sort` do to a file of noise? Try `os.urandom(1000)` and count `same_again`.
