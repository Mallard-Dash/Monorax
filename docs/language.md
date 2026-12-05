# Monorax Language Reference

This page describes how Monorax is **spelled**: its keywords, names, numbers,
text, symbols and comments. What the statements mean, and which ones work
today, is described in [parser.md](parser.md). Keywords that the parser
doesn't handle yet (such as `sym` or `route`) are listed with their intended
meaning; those are plans, not final rules.

## Source files

Monorax programs are plain text files with the `.mx` extension, for example
`main.mx`:

```
cell num main() {
    return 42
}
```

The lexer reads the whole file, so a program can span many lines.

## Keywords

Keywords are **case-sensitive** and all lowercase. `stop` is a keyword but
`Stop` is an ordinary name.

| Common syntax | Monorax | Notes |
|---|---|---|
| `if` / `else` | `if` / `else` | Same as C |
| `while` | `chase` | Loop while a condition holds |
| `for` | `repeat` | Counting loop: `repeat i in 1->10 { }` |
| `int` (integer) | `num` | A whole number; `num(8)`, `num(16)`, `num(32)` or `num(64)` sets its size in bits |
| `float`, `double` | `dec` | A number with decimals: `dec price = 2.5` |
| `char` | `sym` | A single character ("symbol") |
| `bool` | `flag` | 0 or 1: `flag done = 0`, then `if done { }` |
| `null` | `none` | |
| `break` | `stop` | Leave the loop |
| `continue` | `skip` | Skip to the next round |
| `print` | `print` | Show a value: `print(x)` |
| `input()` (Python), `scanf` | `scan` | Read a line: `scan(x)`, the opposite of `print` |
| `str` (Python), `string` | `text` | Text: `text name = "Monorax"`; `text(x)` turns a value into text |
| `sizeof` | `mass` | |
| `import` | `fetch` | Use another file's cells: `fetch math`, then `math.abs(x)` |
| `switch` | `route` | |
| `struct` | `shape` | |
| `list` (Python) | `trail` | A collection that grows: `trail t = [1, 2]` |
| `dict` (Python) | `atlas` | Keys and values: `atlas a = [1: 30]` |
| fixed-size array | `array` | `array a = [1, 2]` or `array a[10]` |
| `reversed(...)` | `rev[...]` | A collection back to front |
| function | `cell` | Starts a function definition |
| `return` | `return` | |

### Number types: `num(8)` to `num(64)`, and `dec`

A whole number is a `num`, with its size in bits in parentheses. The size
is optional: a bare `num` is a `num(32)`. A number with decimals is a
`dec`. How they behave is described under [Numbers](#numbers-num-and-dec).

The lexer does not treat `num(32)` as one token. It reads four tokens,
which the parser combines into one type:

```
KEYWORD  num
SYMBOL   (
NUMBER   32
SYMBOL   )
```

#### Settings *(future idea, not designed yet)*

The aim is to let a program choose how Monorax behaves, including the rules
for `num`. Two ways are being considered:

- A **settings file** next to the program.
- A **setting at the top of the source file**, written in something like this
  form:

  ```
  define nums = True
  ```

What each setting does, and how the two ways interact, is still open.

## Names (identifiers)

- A name **starts** with a letter (`a`–`z`, `A`–`Z`) or an underscore `_`.
- After the first character a name can contain letters, digits and underscores.
- A word that matches a keyword exactly is a keyword, not a name.

Valid: `main`, `_count`, `player2`, `Stop` (not the keyword `stop`)

`in` and `by` are only special inside a `repeat` header
(`repeat i in 1->10 by 2`); everywhere else they are ordinary names.

Words from other languages are ordinary names too, but when one is used
like a keyword the compiler suggests the Monorax word (`ERROR 27`):
`break` → `stop`, `continue` → `skip`, `while` → `chase`, `for` →
`repeat`, `def` / `function` → `cell`, `int` → `num`, `elif` → `else if`.
Invalid: `2player` (lexes as the number `2` followed by the name `player`)

## Numbers: `num` and `dec`

| Type | Holds | Like |
|---|---|---|
| `num(8)` | whole numbers from -128 to 127 | C's `int8_t` |
| `num(16)` | -32768 to 32767 | `int16_t` |
| `num` or `num(32)` | -2147483648 to 2147483647 | `int` |
| `num(64)` | -9223372036854775808 to 9223372036854775807 | `long long` |
| `dec` | numbers with decimals, about 15 digits exact | Python's `float`, C's `double` |
| `flag` | `0` or `1`, a yes or no (see **Flags** below) | `bool` |

```
num(8) level = 3
num count = 1000
num(64) stars = 100000000000
dec price = 2.50
```

**Writing numbers.** Whole numbers are written in decimal: `0`, `42`,
`1000`. A number with a dot is a `dec`: `3.14`, `0.5`, `2.0` (a dot needs
a digit on both sides, so `.5` and `2.` aren't numbers). A `-` in front
makes a number negative: `-5`, `-2.5`. There are no hex, binary or
exponent (`1e9`) literals yet.

**Declaring without a value.** `num x`, `dec d`, `text t` or `trail t` on
its own starts the variable empty: `0`, `0.0`, `""` or `[]`. This is
handy for a variable that `scan` fills:

```
num age
scan("Age: ", age)
```

**Math with nums.** Two nums are worked out in 32 bits, also when one of
them is a `num(8)` or `num(16)`; when a `num(64)` takes part, in 64 bits.
A result that doesn't fit wraps around: `2147483647 + 1` is
`-2147483648`. Storing a value in a smaller num keeps only the bits that
fit, so it wraps around too:

```
num(8) small = 127
small = small + 1          ## -128
num(64) big = 2
print(big ** 40)           ## 1099511627776
print(2 ** 40)             ## 0: two nums wrap at 32 bits
```

A number written in the code must fit where it goes: `num(8) x = 300` is
an error (`ERROR 4`), not a silent `44`. A whole number too big for 32
bits is a `num(64)`, so `num x = 3000000000` is an error too, and
`num(64) x = 3000000000` is fine.

**Math with decs.** A `dec` mixed with a num gives a `dec`, as in Python.
`/` between two nums still gives a whole number; with a `dec` on either
side it divides exactly:

```
print(7 / 2)               ## 3
print(7 / 2.0)             ## 3.5
print(0.1 + 0.2)           ## 0.30000000000000004, as in Python
```

`+ - * / % **` and the comparisons work on decs. Dividing by `0.0` is a
runtime error, as it is for nums. Conditions (`if`, `chase`, `&&`, `||`,
`!`), indexes, ranges and collections need nums: compare a dec instead
(`if d > 0.0`).

**Converting.** A num goes into a `dec` by itself (`dec d = 5`). The other
way needs `num(d)`, which drops the decimals (toward zero, like Python's
`int()`): `num(3.99)` is `3`, `num(-3.99)` is `-3`. `dec(n)` makes a num a
dec, so `dec(7) / 2` is `3.5`. From text, `num(t)` and `dec(t)` read the
number in it (see [Text functions](#text-functions)).

**Flags.** A `flag` holds `0` or `1`, the answer to a yes/no question.
Conditions take one as it is, so there's no need for `== 1`:

```
flag done                  ## 0
flag big = x > 100         ## a comparison gives 0 or 1
if !done && big {
    done = 1
}
print(done)                ## 1
```

A flag only takes values that are always 0 or 1: `0`, `1`, a comparison,
`&&`, `||`, `!`, another flag, a cell that gives a flag
(`cell flag is_even(num n)`), the yes/no built-ins (`has`, `startswith`,
`endswith`, `isdigit` and the other `is...`), or `&`, `|`, `^` of two of
those. `flag f = 2` is an error (`ERROR 4`), and so is `flag f = x` with a
num x (`ERROR 28`): write `flag(x)` (1 unless x is 0) or `x != 0`. In math
a flag is a num that is 0 or 1, so `a + b + c` counts the flags that are
set. There are no `true` and `false` words: use `1` and `0`.

**Showing decs.** A dec is shown like Python shows a float: with as few
digits as it takes (`3.14`, not `3.140000000000000124`), always with a dot
(`2.0`), and with an exponent when it is very big or small (`1e+16`,
`1e-05`). `${d|.2}` shows exactly two decimals (see
[Options](#options-valueoption)).

### Displaying numbers in other bases

A number can be shown in **decimal**, **binary** or **hexadecimal** with
options in a text value (see [Text](#text)): `"${n}"`, `"${n|b}"`,
`"${n|x}"`. For the number 42 these show `42`, `101010` and `2a`. There
are no `0b` / `0x` prefixes, and hex uses lowercase letters.

Still open:

- **A default base** for the whole program (see [Settings](#settings-future-idea-not-designed-yet)).
- **Literals.** Whether numbers can also be *written* in these bases in
  source code (such as `0b101010` or `0x2A`). That would need a lexer change,
  because today `0x2A` lexes as the number `0` followed by the name `x2A`.

### Bitwise operators

These work on the bits of whole numbers (any num, not a `dec`):

| Operator | Meaning | `12 op 10` |
|---|---|---|
| `&` | and: bits set on both sides | `8` |
| `\|` | or: bits set on either side | `14` |
| `^` | xor: bits set on one side only | `6` |
| `<<` | shift left: `x << n` is x times 2**n | `12 << 2` is `48` |
| `>>` | shift right, keeping the sign: `-8 >> 1` is `-4` | `12 >> 1` is `6` |
| `~` (in front) | flip every bit: `~x` is `-x - 1` | `~12` is `-13` |

As in Python (and unlike C), they bind tighter than comparisons:
`x & 1 == 0` is `(x & 1) == 0`, so it checks that x is even. From loosest
to tightest: `|`, `^`, `&`, `<< >>`, then `+ -`.

```
num flags = 0
flags = flags | 1 << 3              ## set bit 3
if flags & 1 << 3 != 0 {            ## is bit 3 set?
    print("${flags|08|b}")          ## 00001000
}
```

Like the other operators on nums, shifts wrap: bits shifted out are gone,
so shifting by the width (32 for a num, 64 for a `num(64)`) or more gives
`0` for `<<`, and `0` or `-1` for `>>`. Shifting by a negative number is a
runtime error (`ERROR 4` when the number is written in the code).

Inside `${...}` a single `|` starts an option, so put a bitwise or in
brackets: `"${(a | b)|b}"`. `"${a | b}"` shows `a` in binary.

## Text

Text is written in double quotes and must end on the same line. A `text`
variable holds one, and text works much like Python's `str` (see
[Working with text](#working-with-text) below):

```
text name = "Monorax"
print("Hello, " + name + "!")
```

`print` always takes parentheses, as in Python 3. Quotes are only for text;
a value is written without them:

```
print("Hello, world!")       ## text
print(x)                     ## a value: a variable, arithmetic, a call ...
print("x is ${x}")           ## text with a value in it
print()                      ## an empty line
```

`print "hi"` and `print x` (without parentheses) are errors, with a hint
showing the right form. `print(t)` for a text `t` shows its characters.

### Escapes

A backslash starts an escape:

| Escape | Means |
|---|---|
| `\n` | line break |
| `\t` | tab |
| `\"` | `"` |
| `\\` | `\` |
| `\$` | `$` (so `\${` is shown as `${` instead of starting a value) |
| `\e` | the ESC character (code 27), which starts terminal color codes: `"\e[31mred\e[0m"`; [`lib/color.mx`](library.md#color) does this for you |

Any other backslash is an error (`ERROR 24`).

### Values in text: `${...}`

`${...}` puts the value of an expression into the text. Any expression
works: a name, arithmetic, a call.

```
num a = 2
num b = 3
print("${a} + ${b} = ${a + b}")      ## 2 + 3 = 5
```

A `$` or `{` on its own is ordinary text; only `${` starts a value. A
value can hold texts of its own, as in Python's f-strings:
`"${upper(name)} has ${count(name, "o")} o's"`.

### Options: `${value|option}`

Options after `|` change how a `num` is shown. They can be combined, in any
order, each at most once. A `text` value takes only a width
(`${name|10}` pads it on the left with spaces); `x`, `b` and a width
starting with `0` are for nums (`ERROR 23`), or for a text's character
codes with `asc` (see [Characters](#characters)).

| Option | `${42\|...}` shows | Meaning |
|---|---|---|
| *(none)* | `42` | decimal |
| `x` | `2a` | hexadecimal, lowercase, no `0x` |
| `b` | `101010` | binary, no `0b` |
| a width, like `5` | `   42` | pad on the left with spaces to 5 characters |
| a width with a leading 0, like `05` | `00042` | pad with zeros instead |
| decimals, like `.2` (only for a `dec`) | `${3.14159\|.2}` shows `3.14` | how many digits after the dot |

```
print("${n|b|08}")      ## 00101010
print("${i|3} | ${i * i|3}")
```

A width is from 1 to 64. A value longer than the width isn't cut. Negative
numbers show all their bits in `x` and `b`: 32 for a num (`${-1|x}` is
`ffffffff`), 8 for a `num(8)` variable (`ff`), 64 for a `num(64)`. A
`dec` takes a width and decimals, but not `x` or `b`:
`${price|8|.2}` is `    2.50`.

`x` and `b` are the letters of C's `0x` and `0b` prefixes. A misspelled
option, or one of the long names, gets a hint:
`Expected x, b or a width (did you mean 'x' instead?), Got hex`.

### Working with text

Text follows Python's rules, written the Monorax way:

| Write | Gives | Like Python's |
|---|---|---|
| `a + b` | the two texts joined | `a + b` |
| `t * 3`, `3 * t` | `t` three times (`""` for 0 or less) | `t * 3` |
| `a == b`, `a != b`, `a < b` ... | `1` or `0`, comparing character by character (`"ab" < "abc"`, `"Z" < "a"`) | the same |
| `len(t)` | how many characters | `len(t)` |
| `t[i]` | the character at `i` (from 0), as a one-character text; `t[-1]` is the last | `t[i]` |
| `t[a:b]` | the characters from `a` up to, not including, `b`; `t[:b]` from the start, `t[a:]` to the end | `t[a:b]` |
| `has(t, part)` | `1` if `part` is somewhere in `t` | `part in t` |
| `rev[t]` | the characters back to front | `t[::-1]` |
| `repeat c in t { }` | each character, as a one-character text | `for c in t:` |

```
text word = "Monorax"
print(word[0] + word[-1])        ## Mx
print(word[2:5])                 ## nor
print(word[:4] + "!" * 3)        ## Mono!!!
print(has(word, "rax"))          ## 1
```

The rules that come with them, also as in Python:

- **`+` joins only texts.** `"n = " + 5` is an error (`ERROR 28`); put a
  num into text with `${...}`: `"n = ${5}"`.
- **A text never changes.** `t[0] = "x"` is an error; give the variable a
  new text instead: `t = "x" + t[1:]`.
- **`=` and passing to a cell copy.** `text b = a`, `b = a` and a text
  argument each give their own copy, so a cell that changes its parameter
  doesn't change the caller's text. A cell can return a text
  (`cell text greet(text name)`).
- **An index outside the text** is a runtime error
  (`index 5 is outside the text (indexes 0 to 2, or -3 to -1 from the end)`).
  **A slice never is**: its ends move to the edges of the text, so
  `t[2:100]` is everything from 2 on, and `t[5:2]` is `""`.
- Characters are counted as bytes, so a letter like `é` counts as 2.

Texts are freed automatically, like collections (see [Memory](#memory)).

### Text functions

Python's string methods, written as functions (Monorax has no methods, so
Python's `t.upper()` is `upper(t)` here). None of them changes `t`: they
give a new text or a number.

| Write | Gives | Python |
|---|---|---|
| `upper(t)`, `lower(t)` | `t` in capitals / small letters | `t.upper()`, `t.lower()` |
| `strip(t)` | `t` without spaces (tabs, line breaks) at both ends; `lstrip(t)` only at the start, `rstrip(t)` only at the end | `t.strip()` ... |
| `find(t, part)` | where `part` first is in `t`, or `-1` | `t.find(part)` |
| `count(t, part)` | how many times `part` is in `t` (not overlapping) | `t.count(part)` |
| `startswith(t, part)`, `endswith(t, part)` | `1` if `t` starts / ends with `part` | `t.startswith(part)` ... |
| `replace(t, old, new)` | `t` with every `old` changed to `new` | `t.replace(old, new)` |
| `num(t)` | the whole number in `t` (spaces around it are fine); a runtime error if there is none | `int(t)` |
| `dec(t)` | the decimal number in `t`, like `"2.5"` or `"-3"`; a runtime error if there is none | `float(t)` |
| `isnum(t)` | `1` if `num(t)` would work | — |
| `text(x)` | `x` as text, the same as `"${x}"` (also for a collection) | `str(x)` |

```
text line = "  Hello, World  "
print(strip(line))                  ## Hello, World
print(upper(strip(line)))           ## HELLO, WORLD
print(find(line, "World"))          ## 9
print(replace(line, "World", "Monorax"))
text answer = " 42"
if isnum(answer) {
    print(num(answer) + 1)          ## 43
}
```

### Characters

A character is a text of one character, as in Python: `t[0]`, or each `c`
in `repeat c in t`.

| Write | Gives | Python |
|---|---|---|
| `ord(c)` | the code of a one-character text: `ord("A")` is `65` | `ord(c)` |
| `chr(n)` | the character with code `n` (0 to 255): `chr(97)` is `"a"` | `chr(n)` |
| `isdigit(t)`, `isalpha(t)`, `isalnum(t)`, `isspace(t)` | `1` if `t` isn't empty and every character is a digit / letter / either / space | `t.isdigit()` ... |
| `isupper(t)`, `islower(t)` | `1` if `t` has letters and they are all capitals / small | `t.isupper()` ... |
| `"${t\|asc}"` | the codes of `t`'s characters, separated by spaces; with `x`, `b` and a width like a num: `"${t\|asc\|x}"` | — |

```
text word = "Hi"
print("${word|asc}")                ## 72 105
print("${word|asc|b|08}")           ## 01001000 01101001
print(chr(ord("a") + 1))            ## b
```

Letters are `a`–`z` and `A`–`Z`: `upper("é")` stays `é`, since `é` is
two bytes. `ord` of a text that isn't one character, and `chr` of a code
outside 0–255, are runtime errors. The names are built in, so a cell can't
be called `upper` or `find` (`ERROR 17`). `split` and `join` come with
collections of text.

## Reading input: `scan`

`scan` is the opposite of `print`: it reads one line that the user types
(or that is piped into the program) into a variable.

```
text name = ""
scan("What's your name? ", name)
print("Hello, ${name}!")
```

- `scan(x)` reads into `x`, which must be a `num`, `dec` or `text`
  variable. `scan(prompt, x)` first shows the prompt, without a line
  break, so the answer is typed on the same line.
- Into a `text`, the whole line is stored, without its line break.
- Into a `num`, the line must be a whole number that fits in the num's
  size: `300` doesn't fit in a `num(8)` (spaces around it are fine).
- Into a `dec`, the line must be a number like `2.5`, `-3` or `1e3`.
- `scan` gives `1` when it stored a value, and `0` when it didn't: at the
  end of the input, or for a `num` when the line isn't a number. Then the
  variable keeps its old value. So a program can check what it read:

```
num age
chase !scan("Your age: ", age) {
    print("That's not a whole number, try again.")
}
```

  and read numbers until the input ends:

```
num n
num total
chase scan(n) {
    total = total + n
}
print(total)
```

(At the end of the input the first loop would ask forever, so a program
that reads from a file or pipe should use the second form.)


## Collections

Monorax has three collections. Each holds `num`s or `text`s.

| Collection | Like | Length | Example |
|---|---|---|---|
| `array` | a C array | fixed | `array a = [9, 8, 7]` |
| `trail` | a Python list | grows and shrinks | `trail t = [3, 1, 4]` |
| `atlas` | a Python dict | grows and shrinks | `atlas ages = [1: 30, 2: 41]` |

### What it holds

What a collection holds goes in brackets after its name, as a num's size
does: `trail(text)`, `array(num)`, and for an atlas the key and the value,
`atlas(text: num)`. Plain `trail`, `array` and `atlas` hold nums (an atlas
with num keys).

```
trail(text) names = []
atlas(text: num) balance = ["ada": 20000]
atlas(num: text) parts = [1: "Celeron", 2: "Ryzen"]
atlas(text: text) words = ["red": "rot"]
array(text) slots[3]                 ## 3 empty texts

cell num count(trail(text) items) { ... }
```

When a variable starts with a value, the brackets can be left out: it
holds what its value holds. `trail options = ["Status", "Exit"]` is a
`trail(text)`, and so is `trail parts = split(line, ",")`. A `[...]`
holds texts or nums, not both (`ERROR 28`), and the same goes for an
atlas's keys and its values. Collections hold no `dec`s or `num(64)`s.

Collections of text work like those of nums: a text element is read with
`t[i]`, changed with `t[i] = "x"`, looked for with `has(t, "x")`, and a
missing atlas key reads as `""`. Texts in a collection are its own copies,
as everywhere in Monorax: changing a text you read from it doesn't change
the collection. They print in quotes: `["Status", "Exit"]`.

### Making one

```
trail t = [3, 1, 4]          ## values, left to right
trail empty = []             ## [] works for all three
atlas ages = [1: 30, 2: 41]  ## key: value pairs
array zeros[10]              ## 10 zeros (also for a trail)
trail copy = t               ## a copy: changing one doesn't change the other
array fixed = t              ## an array and a trail can be made from each other
```

A `[...]` may span several lines; line breaks inside `[ ]` are ignored.

### Using one

| Write | Does | Works on |
|---|---|---|
| `t[i]` | the element at position `i`, counting from 0 | array, trail |
| `t[i] = 5` | change it | array, trail |
| `a[k]` | the value of key `k`, or `0` (`""`) if `k` isn't a key | atlas |
| `a[k] = 5` | set key `k`, adding it if it is new | atlas |
| `len(t)` | how many elements (or keys) | all |
| `push(t, 5)` | add 5 to the end; gives the new length | trail |
| `pull(t)` | remove the last element and give it | trail |
| `pull(a, k)` | remove key `k` and give its value (`0` or `""` if it wasn't there) | atlas |
| `has(a, k)` | `1` if `k` is a key, else `0` | atlas |
| `has(t, x)` | `1` if `x` is one of the values, else `0` | array, trail |
| `split(t, sep)` | the pieces of text `t` between the `sep`s, as a `trail(text)` | text |
| `join(t, sep)` | the texts of `t` with `sep` between them | array, trail of text |
| `menu(t)` | let the user pick one of the texts; gives its position (see [Menus](#menus-menu)) | array, trail of text |

`split` and `join` work like Python's `t.split(sep)` and `sep.join(t)`:
`split("a,,b", ",")` is `["a", "", "b"]`, and `join(["x", "y"], ", ")` is
`"x, y"`. A `sep` that is empty is a runtime error for `split`.

An `array` keeps its length: `push` and `pull` only work on a `trail` (or
`pull(a, k)` on an atlas). Assigning a whole new value (`a = [1, 2]`) is
allowed, and gives the array the length of the new value.

An atlas keeps its keys **in the order they were added**, like a Python
dict. Because a missing key reads as `0`, counting is easy:

```
atlas counts = []
counts[x] = counts[x] + 1
```

Use `has(counts, x)` to tell a missing key from a key whose value is `0`.

### Going through one

```
repeat v in t {            ## every value, left to right
    print(v)
}
repeat v in rev[t] {       ## right to left
    print(v)
}
repeat k in ages {         ## an atlas gives its keys
    print("${k}: ${ages[k]}")
}
repeat name in names {     ## a trail(text) gives texts
    print(upper(name))
}
```

`stop` and `skip` work as in other loops. Changing the collection inside
the loop is safe: the length is checked again every round, so elements
pushed (or keys added) in the loop are visited too, and `pull(a, k)` on an
atlas never makes the loop skip one of the other keys.

### Printing one

```
print(t)                  ## [3, 1, 4]
print(rev[t])             ## [4, 1, 3]
print(ages)               ## [1: 30, 2: 41]
print("${t|x}")         ## [3, 1, 4] in hex; the options apply to every number
print(names)              ## ["Ada", "Linus"]
```

`rev[t]` also works to make a reversed copy: `trail back = rev[t]`.

### Sharing and copying

- **Passing a collection to a cell shares it.** The cell works on the
  caller's collection, so `push` inside the cell changes it for the caller
  too, as with lists in Python. The argument must be a variable of exactly
  the parameter's type.
- **`=` copies.** `trail b = a` and `b = a` give `b` its own copy.
- **A cell can return a collection** (`cell trail squares(num n)`). The
  caller gets it to keep.

### Memory

Collections live on the heap and are **freed automatically** when the
block that made them ends, also when `stop`, `skip` or `return` leave the
block early. A collection a cell returns is handed to the caller instead.
There is nothing to free by hand. More control over memory is planned:
`free x` to free a value early, `keep` for a value that is never freed
automatically, and `mass(x)` for the size of a value in bytes.

### Runtime errors

These stop the program with a message on stderr and exit code `1`:

```
[RUNTIME ERROR - index 5 is outside the trail (indexes 0 to 2) on ln 7]
[RUNTIME ERROR - can't pull from an empty trail on ln 9]
[RUNTIME ERROR - an array can't have a negative size (-2) on ln 4]
```

### Menus: `menu`

`menu(options)` shows a list of texts and lets the user pick one. It gives
the position of the option picked (`0` for the first), or `-1` when the
user leaves without picking. What each choice does is up to the program,
usually a `chase` loop with `if` / `else if`:

```
trail options = ["Status", "Reboot", "Exit"]
num running = 1
chase running {
    num pick = menu(options)
    if pick == 0 {
        print("All good")
    } else if pick == 1 {
        print("Rebooting")
    } else {
        running = 0              ## Exit, or -1
    }
}
```

In a terminal, the options are picked with the **arrow keys** (or `j` / `k`,
`w` / `s`) and **Enter**; `1` to `9` pick one at once, and `q` or **Esc**
leave with `-1`. The chosen line is highlighted. **Ctrl+C** ends the
program as usual, with the terminal put back the way it was.

When the input isn't a terminal (a pipe, a file, a test), `menu` shows a
numbered list instead and reads a number: `1` picks the first option.
Another answer is asked again, and the end of the input gives `-1`.

`options` is an `array(text)` or `trail(text)`, or a `[...]` of texts:
`menu(["Yes", "No"])`. An empty one is a runtime error.

## Using other files: `fetch`

`fetch` brings in another `.mx` file, like Python's `import`. Its cells
are then used with the file's name and a dot in front:

```
fetch math

cell num main() {
    print(math.gcd(12, 18))      ## 6
    print(math.sqrt(50))         ## 7
}
```

- **Where it looks.** `fetch math` reads `math.mx`, from the folder of
  the file that fetches it, or else from the **standard library**, the
  `lib/` folder of the Monorax repository. What the standard library has
  is listed on the [Standard library](library.md) page.
- **At the top.** `fetch` lines come before the first `cell`, one file
  per line.
- **Names stay apart.** `math.abs` and an `abs` of your own are two
  different cells, so two files can use the same names.
- **Only what you fetch.** A file sees the files it fetched itself, not
  the ones those fetched: if you use `units.x()`, write `fetch units`
  too. Each file is read once, however many files fetch it.
- **Cells only.** A fetched file gives its cells (there are no global
  variables yet), so `math.pi` without `( )` is an error.
- **`main`** is only needed in the program's own file. A file written to
  be fetched (a library) has none; if it does have one, it is an ordinary
  cell there.

Collections and texts are passed to a fetched file's cells the same way as
to your own: a collection is shared, a text copied.

A mistake in a fetched file is reported with its name:
`[ERROR 28 - Expected a num (this gives a text), Got "a" on ln 3 in shapes.mx]`.
A missing file, or a file that wasn't fetched, is `ERROR 30`.

## Calling C: `extern cell`

A C function can be called like a cell once it is declared with
`extern cell`: its header, without a body. Programs are linked with the C
library (libc) and the math library (libm), so their functions are ready
to use:

```
extern cell num system(text command)
extern cell num usleep(num microseconds)
extern cell text getenv(text name)
extern cell dec cbrt(dec x)

cell num main() {
    system("clear")
    print("Hello, ${getenv("USER")}")
    usleep(500000)                  ## half a second
    print(cbrt(27.0))               ## 3.0
}
```

The cell's name is the C function's name, and the types tell Monorax how
C passes each value:

| Monorax | C |
|---|---|
| `num`, `num(8)`, `num(16)` | `int`, `char`, `short` (and `unsigned` ones of the same size) |
| `num(64)` | `long`, `size_t`, a pointer kept as a number |
| `dec` | `double` |
| `flag` | `int` used as yes/no: a result is turned into `0` or `1` |
| `text` | `const char *`: a parameter gets the text's characters; a result is copied into a new text (`NULL` gives `""`) |

Collections can't go to C (`ERROR 28`). An extern cell can be used in the
file that declares it, and through `fetch` like any cell (`file.name()`),
so a library can wrap C functions in friendlier cells.

Things to watch:

- **Monorax trusts the declaration.** C has no way to check it: a wrong
  type or number of parameters makes the call go wrong while the program
  runs, as in C. Copy the types from the function's manual page
  (`man 3 usleep`).
- **A function that gives nothing** (`void`) can be declared as giving a
  `num`; just don't use the result.
- **`printf` and other functions with `...`** work: declare the
  arguments you pass (`extern cell num printf(text format, num n)`).
  C's output and `print` share the same buffer, so they appear in order.
- **A text result** is copied, so it is safe to keep; C memory the
  function expects you to free (`strdup`) isn't freed.
- At most 6 parameters, as for any cell.

## Statements and line breaks

Monorax has **no semicolons**. As in Python, a line break ends a statement:

```
cell num(32) main() {
    num x = 5
    return x
}
```

A line break only ends a statement if the line could be a finished statement.
That is, it ends with a name, a number, text, `return`, `print`, `stop`, `skip`, `none`, `)`,
`]` or `}`. Otherwise the statement carries on to the next line:

```
num total = a +
    b                  ## one statement: the line ends in '+'

num r = add(1,
            2)         ## one statement: inside ( ) line breaks are ignored
```

Blank lines and comment-only lines are ignored.

Because `}` at the end of a line ends a statement, put `else` on the same line
as the closing brace:

```
if (x < y) {
    stop
} else {
    skip
}
```

The lexer marks each statement end with a `NEWLINE` token. See
[lexer.md](lexer.md#statement-endings) for the exact rule.

## Symbols

Each of these is a **one-character** token:

```
(  )  {  }  [  ]  <  >  *  +  =  -  |  /  !  ,  %  :  &  ^  ~
```

`%` is the remainder: `17 % 5` is `2`. `:` separates a key from its value
in an atlas: `[1: 30]`.

`;` is **not** a symbol. Writing one stops the lexer with an error.

## Operators

These **two-character** operators are each one token:

| Operator | Meaning |
|---|---|
| `==` | is equal |
| `!=` | is not equal |
| `>=` | bigger than or equal |
| `<=` | smaller than or equal |
| `**` | power of |
| `->` | a range in `repeat`: `1->10` counts from 1 to 10 |
| `&&` | and (both sides true) |
| `\|\|` | or (either side true) |
| `<<` | shift left (see [Bitwise operators](#bitwise-operators)) |
| `>>` | shift right |

The longest match wins: `==` is one token, but `= =` (with a space) is two
`=` symbols. For what each operator does in an expression,
its precedence and how the math behaves, see
[parser.md](parser.md#operators).

Any character that is not whitespace and not listed above stops the lexer
with an error, outside of text and comments. That includes `;`,
`.`, `$`, `'` and a single `#`. Inside text in `"quotes"`, every
character is allowed.

## Comments

A comment starts with `##` and runs to the end of the line.

```
return 42 ## everything after the two hashes is ignored
```

There are no block (multi-line) comments.

## Whitespace

Spaces, tabs and newlines separate tokens and are otherwise ignored.

## Not supported yet

- Character literals (`'a'`) and the `sym` type (`t[i]` gives a
  one-character text instead)
- Collections inside collections
- Hex, binary or exponent number literals (`0x2A`, `0b101`, `1e9`)
- Collections of `dec`s or `num(64)`s (collections hold `num`s or texts)
- Block comments
- Global variables and constants (a fetched file gives cells only)
- The keywords `sym`, `none`, `mass`, `route` and `shape`
  (see [parser.md](parser.md) for what works today)

## Example

```
cell num(32) main() {
    return 42
}
```

Intended meaning: define a function (`cell`) named `main` that returns a
32-bit integer, and return the value 42.
