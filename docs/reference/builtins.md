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
decimal, a `dec` the way Python shows a float, a text as its characters,
and a collection in brackets:

```
cell num main() {
    trail(text) names = ["Ada", "Linus"]
    atlas ages = [1: 30, 2: 41]
    print(42)
    print(0.1 + 0.2)
    print(names)
    print(ages)
    print("${255|x} ${7|03}")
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

### scan

`scan(x)` reads one line into the variable `x`; `scan(prompt, x)` first
shows the prompt, without a line break, so the answer is typed on the same
line. It gives `1` when it stored a value and `0` when it didn't; then `x`
keeps its old value.

| Into | The line must be |
|---|---|
| a `text` | anything: the whole line, without its line break |
| a `num` of any size | a whole number that fits that size; spaces around it are fine |
| a `dec` | a number like `2.5`, `-3` or `1e3` |

`scan` gives `0` at the end of the input, and for a number when the line
isn't one. So a program can ask again until the answer is right, or read
until the input ends:

```
cell num main() {
    num n
    num total
    chase scan(n) {
        total = total + n
    }
    print(total)
}
```

```input
4
8
15
```

```output
27
```

`x` must be a `num`, `dec` or `text` variable; not a flag or a collection
(`ERROR 28`).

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
cell num main() {
    trail parts = split("Celeron|Ryzen|Xeon", "|")
    push(parts, "Pentium")
    print("${len(parts)} parts, the last one is ${pull(parts)}")
    print(join(parts, ", "))
    atlas(text: num) price = ["Ryzen": 2500]
    print("${has(price, "Ryzen")} ${has(price, "Xeon")} ${price["Xeon"]}")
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
cell num main() {
    scroll scores = scroll("scores.txt")
    if !found("scores.txt") {
        push(scores, "Ada 12")
        push(scores, "Bob 9")
    }
    num total = 0
    repeat line in scores {
        trail(text) parts = split(line, " ")
        total += num(parts[1])
    }
    print("total: ${total}")
}
```

```output
total: 21
```

## Conversions

A type name used like a function converts a value:

| Function | Gives |
|---|---|
| `num(d)` | a `dec` without its decimals, rounded toward zero, as a `num(64)` |
| `num(t)` | the whole number in the text `t` (spaces around it are fine); a runtime error if there is none or it doesn't fit in 32 bits |
| `dec(n)` | a num as a `dec` |
| `dec(t)` | the number in the text `t`, like `"2.5"`, `"-3"` or `"1e3"`; a runtime error if there is none |
| `flag(x)` | `1` unless `x` is `0` |
| `text(x)` | any value as text, the same as `"${x}"` |
| `isnum(t)` | `1` if `num(t)` would work, else `0` |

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
cell num main() {
    text line = "  Hello, World  "
    print(strip(line))
    print(upper(strip(line)))
    print(find(line, "World"))
    print(replace(strip(line), "World", "Monorax"))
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
