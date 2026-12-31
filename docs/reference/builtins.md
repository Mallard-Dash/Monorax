# Built-in functions

Built-in functions are always there, without a `fetch`. They are called
like cells, and their names can't be used for cells of your own
(`ERROR 17`). Monorax has no methods: Python's `t.upper()` is `upper(t)`.

Functions in other files are in the [Standard library](library.md); the
language itself is described in the [Language specification](language.md).

## Output and input

### print

`print(x)` shows a value and ends the line; `print()` prints an empty
line. `print` is a statement, so it has no result. A number is shown in
decimal, an `f64` the way Python shows a float, a text as its characters,
and a collection in brackets:

```
cell i32 main() {
    trail(text) names = ["Ada", "Linus"];
    atlas ages = [1: 30, 2: 41];
    print(42);
    print(0.1 + 0.2);
    print(names);
    print(ages);
    print("${255|x} ${7|03}");
}
```

```output
42
0.30000000000000004
["Ada", "Linus"]
[1: 30, 2: 41]
ff 007
```

To show values with options, put them in a text:
[Format options](language.md#format-options).

### emit

`emit(x)` shows a value like `print` does, but doesn't end the line: the
next `emit` or `print` goes on where it stopped. Use it to build a line
from pieces, such as a row of a table or a picture, or for a prompt.
`emit()` shows nothing.

```
cell i32 main() {
    repeat row in [1..3] {
        repeat col in [1..4] {
            emit("${row * col|4}");
        }
        print();
    }
    emit("Done: ");
    print(3 * 4);
}
```

```output
   1   2   3   4
   2   4   6   8
   3   6   9  12
Done: 12
```

On a terminal the output is shown right away, so `emit("Loading...")`
appears before a slow step, not after it. (C normally holds output back
until a line ends.) Written to a file or a pipe, the output is collected
and written in bigger pieces, which keeps many small `emit`s fast.

### scan

`scan(x)` reads one line that the user types (or that comes from a file
or a pipe) and stores it in the variable `x`. `scan(prompt, x)` first
shows `prompt`, without a line break, so the answer is typed on the same
line. It is Python's `input()`, with the number conversion built in.

```
cell i32 main() {
    text name;
    i32 age;
    scan("Name: ", name);
    scan("Age: ", age);
    print("${name} is ${age}");
}
```

```input
Ada
36
```

```output
Name: Age: Ada is 36
```

When the input comes from a file or a pipe, as here, the answers aren't
shown on the screen, so each prompt runs straight into the next output.
In a terminal the user sees what they type, and presses Enter after each
answer.

#### What it reads

`scan` reads up to the end of the line and drops the line break (and a
`\r` before it, from a Windows file). What it then needs depends on the
type of `x`:

| Into | The line must be | Reads | Fails on |
|---|---|---|---|
| a `text` | anything, also empty | the whole line, spaces kept: `"  two  spaces  "` | only the end of the input |
| an int (`i8` ... `u64`) | a whole number that fits that type, spaces around it allowed | `42`, ` -7 `, `+3` | `4.5`, `seven`, an empty line, `300` into an `i8`, `-1` into a `u8` |
| a decimal (`f8` ... `f64`) | a number with digits, a sign, a dot and an exponent, not too big for the type | `2.5`, `-3`, `.5`, `1e3` | `two`, `inf`, an empty line |

#### Its answer: 1 or 0

`scan` gives a [flag](../reference/language.md#flags): `1` when it stored
a value, and `0` when it didn't. Then `x` keeps the value it had. It gives
`0` in two cases:

- the line isn't right for the type (only for a number);
- **the end of the input**: the end of a file or pipe, or Ctrl+D in a
  terminal. Every `scan` after that gives `0` too.

The answer is often thrown away (`scan("Name: ", name)` on its own line),
or used to ask again until it is right:

```
cell i32 main() {
    i32 guess = 0;
    chase !scan("Pick 1 to 10: ", guess) || guess < 1 || guess > 10 {
        print("That isn't a number from 1 to 10.");
    }
    print("You picked ${guess}.");
}
```

```input
seven
42
7
```

```output
Pick 1 to 10: That isn't a number from 1 to 10.
Pick 1 to 10: That isn't a number from 1 to 10.
Pick 1 to 10: You picked 7.
```

A loop like this asks forever when the input ends, because `scan` keeps
giving `0`. A program that may read from a file should stop after a few
tries, and fall back on a value:

```
cell i32 main() {
    i32 guess = 0;
    i32 tries = 0;
    flag got = 0;
    chase !got && tries < 3 {
        got = scan("Pick 1 to 10: ", guess) && guess >= 1 && guess <= 10;
        tries += 1;
    }
    if !got {
        print("No answer: using 5.");
        guess = 5;
    }
    print("You picked ${guess}.");
}
```

```input
seven
```

```output
Pick 1 to 10: Pick 1 to 10: Pick 1 to 10: No answer: using 5.
You picked 5.
```

#### Reading until the input ends

`chase scan(x) { ... }` reads one line each round until the input ends.
With an `i32`, the loop also stops at the first line that isn't a number.
To skip such lines instead, read into a `text` and convert it yourself
with [`isnum` and `i32(t)`](#conversions):

```
cell i32 main() {
    text line;
    i32 total = 0;
    i32 skipped = 0;
    chase scan(line) {
        if isnum(line) {
            total += i32(line);
        } else {
            skipped += 1;
        }
    }
    print("total ${total}, skipped ${skipped} lines");
}
```

```input
4
four
 8 

15
```

```output
total 27, skipped 2 lines
```

#### Several values on one line

`scan` reads a whole line into one variable. For a line like `3 4`, read
it into a text and [`split`](#collections) it:

```
cell i32 main() {
    text line;
    scan("Width and height: ", line);
    trail(text) parts = split(strip(line), " ");
    if len(parts) == 2 && isnum(parts[0]) && isnum(parts[1]) {
        print("Area: ${i32(parts[0]) * i32(parts[1])}");
    } else {
        print("Please type two whole numbers.");
    }
}
```

```input
3 4
```

```output
Width and height: Area: 12
```

`split` cuts at every single space, so `3  4` (two spaces) gives an empty
text in the middle. Check the pieces before converting them, as above.

#### Questions in a cell of their own

A question that is asked more than once fits in a cell. This one also
shows how to get a `flag`: `scan` can't read into one (see below), so
it reads a text and the cell gives `1` or `0`:

```
cell flag ask(text question) {
    text answer;
    chase scan(question + " (y/n) ", answer) {
        text a = lower(strip(answer));
        if a == "y" || a == "yes" {
            return 1;
        }
        if a == "n" || a == "no" {
            return 0;
        }
        print("Please answer y or n.");
    }
    return 0;
}

cell i32 main() {
    flag tea = ask("Tea?");
    print("tea: ${tea}");
}
```

```input
maybe
Yes
```

```output
Tea? (y/n) Please answer y or n.
Tea? (y/n) tea: 1
```

#### What x can be

`x` is a variable or a [field](../reference/language.md#fields) of an
`i32` (any size), `f64` or `text`. Here a guest list is read into a shape
until an empty line:

```
shape Guest {
    text name;
    i32 age;
}

cell i32 main() {
    trail(Guest) guests;
    Guest g;
    chase scan(g.name) && g.name != "" {
        if scan(g.age) {
            push(guests, g);
        }
    }
    print("${len(guests)} guests");
    repeat x in guests {
        print("${x.name} (${x.age})");
    }
}
```

```input
Ada
36
Linus
28

not read
```

```output
2 guests
Ada (36)
Linus (28)
```

These can't be read into directly:

| Into | Why | Instead |
|---|---|---|
| a `flag` | `ERROR 28`: a line like `7` isn't `0` or `1` | read an int or text, then `f = n != 0` |
| an element, `t[i]` | `ERROR 28` | read into a variable, then `t[i] = v` or `push(t, v)` |
| a collection | `ERROR 28` | read lines in a loop and `push` them |
| a `latch` or another file's orbit variable | `ERROR 31`: they can't change | a variable of your own |

The prompt is any text, also one with values in it:
`scan("Guest ${n}: ", name)`.

#### scan and keys

[keys](../libraries/keys.md) reads single key presses without Enter.
`scan` leaves that key mode by itself before it reads, so the user sees
what they type; the next key read turns it on again. A program can mix
the two freely.

### menu

`menu(options)` shows a list of texts, lets the user pick one, and gives
its position: `0` for the first. It gives `-1` when the user leaves
without picking. `options` is an `array(text)`, a `trail(text)` or a
`[...]` of texts.

| Key | Does |
|---|---|
| Up / Down, `k` / `j`, `w` / `s` | move the highlight (it wraps around) |
| Home / End | the first / last option |
| Enter, Space | pick the highlighted option |
| `1` ... `9` | pick that option at once |
| `q`, Esc, Ctrl+D | leave: `-1` |
| Ctrl+C | end the program, as usual |

When the input or output isn't a terminal (a pipe, a file, a test), `menu`
prints a numbered list instead and reads a number, `1` for the first
option. Another answer is asked again; the end of the input gives `-1`.
An empty list of options is a runtime error. See
[Build an interactive program](../tasks/interactive.md) for a complete
example.

## Collections

| Function | Gives | Works on |
|---|---|---|
| `len(t)` | how many elements (or keys, or characters) | all collections, texts |
| `push(t, x)` | adds `x` to the end; gives the new length | trail |
| `pull(t)` | removes the last element and gives it (a runtime error when empty) | trail |
| `pull(a, k)` | removes key `k` and gives its value (`0` or `""` when it isn't there) | atlas |
| `has(a, k)` | `1` if `k` is a key, else `0` | atlas |
| `has(t, x)` | `1` if `x` is one of the elements, else `0` | array, trail |
| `has(t, part)` | `1` if `part` is somewhere in the text `t` | text |
| `split(t, sep)` | the pieces of the text `t` between the `sep`s, as a `trail(text)` | text |
| `join(t, sep)` | the texts of `t` with `sep` between them | array or trail of text |
| `rev[t]` | the collection or text back to front | all |

- An array has a fixed length: `push` and `pull` are `ERROR 28` on one.
- On a collection of [shapes](language.md#collections-of-shapes), `push`
  adds a copy, `pull` gives the shape itself, and `has` compares every
  field.
- The collection given to `push`, `pull`, `len` and `has` must be a
  variable (`ERROR 28`), not a `[...]` or a cell's result.
- `split` and `join` work like Python's `t.split(sep)` and
  `sep.join(t)`: `split("a,,b", ",")` is `["a", "", "b"]`,
  `split("", ",")` is `[""]`, and `join(["x", "y"], ", ")` is `"x, y"`. An
  empty `sep` is a runtime error for `split`.

```
cell i32 main() {
    trail parts = split("Celeron|Ryzen|Xeon", "|");
    push(parts, "Pentium");
    print("${len(parts)} parts, the last one is ${pull(parts)}");
    print(join(parts, ", "));
    atlas(text: i32) price = ["Ryzen": 2500];
    print("${has(price, "Ryzen")} ${has(price, "Xeon")} ${price["Xeon"]}");
}
```

```output
4 parts, the last one is Pentium
Celeron, Ryzen, Xeon
1 0 0
```

## Files

A [scroll](language.md#scrolls-files) is an open file, read and written
line by line: `scroll log = scroll("log.txt")`.

| Function | Gives | Notes |
|---|---|---|
| `push(s, line)` | `1` | adds the text `line` (and a line break) at the end of the file |
| `pull(s)` | the next line, without its line break | `""` at the end of the file |
| `has(s)` | `1` if a line is left to read, else `0` | |
| `save(s)` | `1` | writes the lines pushed so far now (they are written at the end of the block anyway) |
| `wipe(s)` | `1` | empties the file (making it if there is none); reading starts again at its start |
| `found(path)` | `1` if there is a file called `path`, else `0` | a folder isn't a file |

- `repeat line in s { }` goes through the lines left to read.
- `scroll(path)` of a folder, or of `""`, is a runtime error; so is a
  `push` to a file that can't be written (`can't write to log.txt
  (Permission denied)`), at the `push`.
- `save`, `wipe` and `found` are built-in names, so they can't name a
  cell (`ERROR 17`); a variable called `found` is fine.

```
cell i32 main() {
    scroll scores = scroll("scores.txt");
    if !found("scores.txt") {
        push(scores, "Ada 12");
        push(scores, "Bob 9");
    }
    i32 total = 0;
    repeat line in scores {
        trail(text) parts = split(line, " ");
        total += i32(parts[1]);
    }
    print("total: ${total}");
}
```

```output
total: 21
```

## Conversions

A type name used like a function converts a value:

| Function | Gives |
|---|---|
| `i32(d)` | an `f64` without its decimals, rounded toward zero |
| `i32(s)` | the number of an [enum](language.md#enums) value, from 0 |
| `i32(n)` | an int of another size as an `i32`: `i64(a) * b` is worked out in 64 bits |
| `i32(t)` | the whole number in the text `t` (spaces around it are fine); a runtime error if there is none |
| `i8(x)`, `i16(x)`, `i64(x)`, `u8(x)` ... `u64(x)` | the same for the other whole-number types. For every one, a value that doesn't fit is a runtime error (`ERROR 4` for a number written in the code) |
| `f64(n)` | an int, or a smaller decimal, as an `f64` |
| `f64(t)` | the number in the text `t`, like `"2.5"`, `"-3"` or `"1e3"`; a runtime error if there is none |
| `f8(x)`, `f16(x)`, `f32(x)` | the same, rounded to that type; a number too big for it is a runtime error |
| `flag(x)` | `1` unless `x` is `0` |
| `text(x)` | any value as text, the same as `"${x}"` |
| `isnum(t)` | `1` if `i32(t)` would work, else `0` |
| `wrap(e)` | `e` worked out with whole numbers that wrap around instead of stopping the program, for hashes, random numbers and the like; its value may be stored in a smaller int, keeping the bits that fit (see [Overflow](language.md#overflow)) |

## Text functions

None of them changes its text: they give a new text or a number.

| Function | Gives | Python |
|---|---|---|
| `upper(t)`, `lower(t)` | `t` in capitals / small letters | `t.upper()`, `t.lower()` |
| `strip(t)`, `lstrip(t)`, `rstrip(t)` | `t` without spaces, tabs and line breaks at both ends / the start / the end | `t.strip()` ... |
| `find(t, part)` | where `part` first is in `t`, or `-1` | `t.find(part)` |
| `count(t, part)` | how many times `part` is in `t`, not overlapping | `t.count(part)` |
| `startswith(t, part)`, `endswith(t, part)` | `1` if `t` starts / ends with `part` | `t.startswith(part)` ... |
| `replace(t, old, new)` | `t` with every `old` changed to `new` | `t.replace(old, new)` |
| `has(t, part)` | `1` if `part` is in `t` | `part in t` |
| `split(t, sep)`, `join(t, sep)` | see [Collections](#collections) | `t.split(sep)`, `sep.join(t)` |

```
cell i32 main() {
    text line = "  Hello, World  ";
    print(strip(line));
    print(upper(strip(line)));
    print(find(line, "World"));
    print(replace(strip(line), "World", "Monorax"));
}
```

```output
Hello, World
HELLO, WORLD
9
Hello, Monorax
```

## Characters

A character is a text of one character: `t[0]`, or each `c` in
`repeat c in t`.

| Function | Gives |
|---|---|
| `ord(c)` | the code of a one-character text: `ord("A")` is `65` (a runtime error for any other length) |
| `chr(n)` | the character with code `n`, 0 to 255: `chr(97)` is `"a"` |
| `isdigit(t)`, `isalpha(t)`, `isalnum(t)`, `isspace(t)` | `1` if `t` isn't empty and every character is a digit / letter / either / space |
| `isupper(t)`, `islower(t)` | `1` if `t` has letters and they are all capitals / small letters |

`"${t|asc}"` shows the codes of a text's characters: see
[Format options](language.md#format-options). Letters are `a`–`z` and
`A`–`Z`; characters are counted as bytes, so `upper("é")` stays `é`.
