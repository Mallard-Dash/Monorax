# Language specification

This is the complete description of the Monorax language as the compiler
accepts it today: every type, expression and statement, and the rules that
come with them. It is a reference, ordered from the smallest pieces
(characters and tokens) to whole programs. For a gentler start, read
[A tour of Monorax](../getting-started/tour.md) first. The built-in
functions are listed separately in [Built-in functions](builtins.md), and
every error message in [Errors](errors.md).

## Notation

Grammar rules are written in a small EBNF, the same as on the
[Grammar](grammar.md) page:

```text
rule     = what it is made of
"word"     that exact keyword or symbol
NAME       a token of that kind (NAME, NUMBER, STRING, NEWLINE)
[ x ]      x, optionally
{ x }      x, any number of times
a | b      a or b
```

Examples show a value or the output they produce in a comment (`## 5`).

## Source files

A program is a text file with the `.rax` extension (`.mx` until December
2026; `monorax` asks you to rename such a file). It is read as bytes:
anything that isn't ASCII may appear in text and comments, and counts as
one character per byte.

A program consists of optional `fetch` lines (other files it uses),
followed by one or more cells, any number of [shapes](#shapes) (values
with named fields), at most one
[`Orbit`](#orbits-and-latches) (the file's global variables) and, in the
program's own file, at most one [`Args`](#command-line-options-args) (its
command-line options). One of the program's own cells must be called
`main`:

```
fetch math;

cell i32 square(i32 n) {
    return n * n;
}

cell i32 main() {
    print(math.max(square(3), 5));
}
```

```output
9
```

Running the program runs `main`. The number `main` returns is the
program's exit code.

## Lexical elements

The compiler first splits the source into **tokens**: names, keywords,
numbers, texts, symbols and statement ends. How it does that is described
in detail on the [Lexer](../development/lexer.md) page.

### Comments

A comment starts with `##` and runs to the end of the line. There are no
block comments.

```
return 42;  ## everything after the two hashes is ignored
```

### Line breaks end statements

The examples in these docs end every statement with a `;`, as in C. The
`;` is optional: a line break ends a statement just as well, so code
without semicolons is fine too. Both follow the same rule.

A line break ends a statement, but only when the line could be a finished statement: when its
last token is a name, a number, a text, `)`, `]`, `}`, or one of the
keywords `return`, `print`, `emit`, `stop`, `skip` and `none`. After anything else,
such as an operator or a comma, the statement continues on the next line.
Inside `( )` and `[ ]` line breaks are ignored.

A `;` works like a line break, so several statements fit on one
line. Where a line break wouldn't end the statement (after `{`, an
operator or another `;`) the `;` does nothing, so a `;` at the end of a
line is allowed. Inside `( )` and `[ ]` a `;` is `ERROR 8`.

```
i32 x = 1; i32 y = 2;  ## two statements
x += 1;                ## the same as without the ';'
x += 1                 ## a line break ends it too

i32 total = a +
    b;                 ## one statement: the line ends in '+'

i32 r = add(1,
            2);        ## one statement: inside ( ) line breaks are ignored
```

Consequences of this rule:

- A block's `{` goes on the same line as its `if`: `if x > 0 {`. A `{` on a line of
  its own is `ERROR 1`.
- A `}` at the end of a line ends the statement, so `else` goes on the
  same line as the `}` before it: `} else {` (`ERROR 14` otherwise).
- Put a long expression's operator at the end of the line, not at the
  start of the next one.
- A statement inside a block must end before the `}`: `if x { return 1 }`
  is an error, but `if x { return 1; }` works, since the `;` ends the
  statement. Longer bodies go on the lines after the `{`.

Blank lines and lines with only a comment are ignored. Spaces and tabs
separate tokens and are otherwise ignored.

### Names

A name starts with a letter (`a`–`z`, `A`–`Z`) or `_`, followed by any
number of letters, digits and `_`. Names are case-sensitive: `Stop` is a
name, `stop` a keyword. `2player` is the number `2` followed by the name
`player`.

The words `in` and `by` are only special in a `repeat` header; everywhere
else they are ordinary names. `Orbit` and `Args` are the only keywords
with a capital letter (see [Orbits and latches](#orbits-and-latches) and
[Command-line options](#command-line-options-args)), so they stand out;
`orbit` and `args` are ordinary names. Words from other languages (`break`,
`while`, `int`, `def`, `true` ...) are ordinary names too, but when one
is used like a keyword the compiler suggests the Monorax word
(`ERROR 27`).

### Keywords

These words are reserved and can't be used as names:

| Keyword | Meaning | Like |
|---|---|---|
| `cell` | a function; `cell f64(f64)` is the type of a cell value | `def`, a C function |
| `extern` | a C function, declared without a body | `extern` in C |
| `return` | leave a cell, with its result | `return` |
| `i32` | a whole number; `i8` ... `i64` sets its size | `int`, `long` |
| `u32` | a whole number from 0 up; `u8` ... `u64` sets its size | `unsigned` |
| `f64` | a decimal number; `f8`, `f16` and `f32` are smaller | `float`, `double` |
| `flag` | `0` or `1` | `bool` |
| `text` | text | `str` |
| `array`, `trail`, `atlas` | a fixed list, a growable list, a dictionary | C array, `list`, `dict` |
| `if`, `else` | a condition | `if`, `else` |
| `route` | pick one of several blocks by a value | `switch`, `match` |
| `chase` | a loop while a condition holds | `while` |
| `repeat` | a loop over a range or a collection | `for` |
| `stop`, `skip` | leave a loop, go to its next round | `break`, `continue` |
| `print`, `emit`, `scan` | show a value and end the line, show it without ending the line, read a line | `print`, `print(end="")`, `input` |
| `rev` | back to front: `rev[t]` | `reversed` |
| `fetch` | use another file | `import` |
| `Orbit` | the block of a file's global variables | global variables |
| `latch` | a value that never changes | `const`, `final` |
| `hold` | a value that is only freed by `dump` | `malloc` |
| `dump` | free a value now | `free`, `del` |
| `Args` | the block of the program's command-line options | `argparse` |
| `shape` | a value with named fields | `struct`, a dataclass |
| `enum` | a type that is one of a few named values | `enum`, `Enum` |
| `scroll` | an open file, read and written line by line | `open()`, a file object |
| `sym`, `none`, `mass` | reserved for later: a character, null, size of | `char`, `null`, `sizeof` |

### Symbols and operators

One-character symbols:

```text
(  )  {  }  [  ]  <  >  *  +  =  -  |  /  !  ,  %  :  &  ^  ~  .
```

Two-character operators, each one token (the longest match wins, so `==`
is one token and `= =` two):

```text
==  !=  <=  >=  **  ..  &&  ||  <<  >>  +=  -=
```

A `.` is only allowed between two names, as in `math.abs` (Monorax has no
methods, so `t.push(5)` is `ERROR 8` with a hint). Any other character
outside text and comments is `ERROR 8`: `$`, `'`, a lone `#`, and a `;`
inside `( )` or `[ ]`.

### Number literals

Whole numbers are written in decimal: `0`, `42`, `1000`. Leading zeros
don't matter (`0042` is `42`). A number with a dot is a decimal: `3.14`,
`2.0`; the dot needs a digit on both sides, so `.5` and `2.` aren't
numbers. There are no exponent (`1e9`) literals.

`0x` starts a hexadecimal number and `0b` a binary one: `0xFF` is `255`,
`0b1010` is `10`. Hex digits can be small or capital letters (`0xff`,
`0XFF`). They follow the same size rules as other whole numbers:
`0xFFFFFF` is an `i32`, `0xFFFFFFFF` (`4294967295`) is too big for one and
needs a `u32` or an `i64`. `0x` without digits, or a digit that doesn't belong
(`0b102`, `0xFG`), is `ERROR 8`.

```
i32 color = 0xFF8800;
i32 mask = 0b1111;
print("${color|x} ${mask}");
```

```output
ff8800 15
```

A `-` directly in front of a number is part of it: `-5`, `-2.5`. A whole
number that fits in 32 bits is an `i32`; a bigger one is an `i64`; one past
9223372036854775807 is a `u64`, and one that doesn't fit in 64 bits is
`ERROR 4`.

### Text literals

Text is written in double quotes and must end on the same line
(`ERROR 21`). A backslash starts an escape:

| Escape | Means |
|---|---|
| `\n` | line break |
| `\t` | tab |
| `\r` | carriage return (code 13): the cursor goes back to the start of the line, so the next text writes over it (progress lines) |
| `\"` | `"` |
| `\\` | `\` |
| `\$` | `$`, so `\${` is shown as `${` instead of starting a value |
| `\e` | the ESC character (code 27), which starts terminal color codes; [`lib/color.rax`](../libraries/color.md) writes them for you |

Any other escape is `ERROR 24`. `${...}` inside a text inserts a value;
see [Values in text](#values-in-text).

## Types

Every variable, parameter, result and expression has a type, known when
the program is compiled. Using a value of the wrong type is `ERROR 28`,
reported with what the value is instead.

| Type | Holds | Default value |
|---|---|---|
| `i8`, `i16`, `i32`, `i64` | whole numbers of 8, 16, 32 or 64 bits | `0` |
| `u8`, `u16`, `u32`, `u64` | whole numbers from 0 up, of 8, 16, 32 or 64 bits | `0` |
| `f64` | a decimal number (a C `double`) | `0.0` |
| `f8`, `f16`, `f32` | smaller, less exact decimal numbers | `0.0` |
| `flag` | `0` or `1` | `0` |
| `text` | text | `""` |
| `array`, `trail`, `atlas` | collections of numbers, texts, shapes or enums | `[]` |
| a [shape](#shapes) (`Point`) | named fields | every field at its start value |
| an [enum](#enums) (`Status`) | one of a few named values | its first value |
| [`cell f64(f64)`](#cells-as-values) | a cell | none: it starts with a cell |
| [`scroll`](#scrolls-files) | an open file | none: opened with `scroll(...)` |

### Whole numbers

| Type | Range | Like |
|---|---|---|
| `i8` | -128 to 127 | C's `int8_t` |
| `i16` | -32768 to 32767 | `int16_t` |
| `i32` | -2147483648 to 2147483647 | `int` |
| `i64` | -9223372036854775808 to 9223372036854775807 | `long long` |
| `u8` | 0 to 255 | `uint8_t` |
| `u16` | 0 to 65535 | `uint16_t` |
| `u32` | 0 to 4294967295 | `unsigned` |
| `u64` | 0 to 18446744073709551615 | `unsigned long long` |

All sizes are one kind of value: an `i8`
can be used wherever an `i32` can, and any int can be stored in any other,
**as long as the value fits**: storing 300 in an `i8`, or an `i64`
past 2147483647 in an `i32` (or in a plain `trail`, which holds `i32`s),
stops the program with a runtime error (see [Overflow](#overflow)). A
number written in the code must fit where it is stored too: `i8 x =
300` is `ERROR 4`, and so is arithmetic on such numbers whose result
doesn't fit (`2147483647 + 1`).

The types with a `u` are **unsigned**: they hold no negative numbers, and
twice as many positive ones. They suit bytes, colors, hashes and what C
calls `unsigned`. A `u8` and a `u16` are worked out as an `i32`, and a
`u32` as an `i64`, which hold all their values. So `a - b` of two `u8`s may
be negative; only storing that in a `u8` is an error. A `u64` has no bigger
int to go to: see [Arithmetic](#arithmetic).

```
cell i32 main() {
    u8 a = 3;
    u8 b = 5;
    print(a - b);
    u32 color = 0xFF8800CC;
    print(color);
    print("${~a} ${~a|x}");
    u8 low = wrap(color);
    print(low);
}
```

```output
-2
4287103180
252 fc
204
```

### Decimals

An `f64` is a 64-bit floating-point number, like Python's `float`: about 15
exact digits. It is shown the way Python shows a float: with as few digits
as it takes (`0.30000000000000004`), always with a dot (`2.0`), and with
an exponent when very big or small (`1e+16`). `${d|.2}` shows a fixed
number of decimals.

Three smaller types take less room and are less exact:

| Type | Bytes | Exact digits | At most | Like |
|---|---|---|---|---|
| `f8` | 1 | about 1 | `448` | E4M3, used in machine learning |
| `f16` | 2 | about 3 | `65504` | half precision, C's `_Float16` |
| `f32` | 4 | about 7 | `3.4028235e+38` | C's `float` |
| `f64` | 8 | about 15 | about `1.8e+308` | C's `double` |

Math on them is done in `f64`. A number is rounded to the nearest one its
type holds **when it is stored**: in a variable, a field, a collection, a
parameter or a result. One that is too big stops the program with a runtime
error (`ERROR 4` when it is written in the code); one too close to 0 becomes
`0.0`. They are shown with as few digits as tell them apart from the others
of their type.

Rounding means that `x == 0.1` is `0` for an `f32` `x`: its value is the
`f32` nearest to 0.1, and the `0.1` written there is an `f64`. Compare with
`f32(0.1)` instead.

```
cell i32 main() {
    f32 x = 0.1;
    f16 y = 1000.3;
    f8 z = 3.3;
    print("${x} ${y} ${z}");
    print(f64(x));
    print(x == 0.1);
    print(x == f32(0.1));
}
```

```output
0.1 1000.5 3.2
0.10000000149011612
0
1
```

Use `f64` unless there are very many numbers, or they go to C code or
graphics that wants a `float`: `f64` is just as fast.

### Flags

A `flag` holds `0` or `1`, the answer to a yes/no question. Conditions
take it as it is: `if done {`, `if !done {`. It is an int of width 1, so it
also works in arithmetic (`a + b` counts the flags that are set).

A flag only accepts values that are always `0` or `1`:

- the numbers `0` and `1` (any other number is `ERROR 4`);
- a comparison, `&&`, `||` or `!`;
- another flag, or a cell that returns one (`cell flag is_even(i32 n)`);
- the yes/no built-ins: `has`, `startswith`, `endswith`, the `is...` text
  functions, and `scan`;
- `&`, `|` or `^` of two of these;
- `flag(x)`, which is `1` unless `x` is `0`.

Anything else, such as an int variable, is `ERROR 28`. There are no `true`
and `false` words; using one gets a hint to write `1` or `0`.

### Text

A `text` is a sequence of bytes, like Python's `str`. A text never
changes: operations make new texts. `=` and passing a text to a cell copy
it. See [Text expressions](#text-expressions) for what text can do.

### Collections

| Collection | Like | Length |
|---|---|---|
| `array` | a C array | fixed |
| `trail` | a Python list | grows and shrinks at the end |
| `atlas` | a Python dict: keys and their values, in the order the keys were added | grows and shrinks |

### What a collection holds

A collection holds numbers of one type, texts, [shapes](#collections-of-shapes)
or the values of an [enum](#enums).
What it holds is written in brackets after its kind, like an int's size;
for an atlas, the key and the value:

```
trail numbers = [3, 1, 4];                ## plain trail: i32s
trail(f64) prices = [2.5, 3];
trail(u8) bytes = [0, 255];
trail(text) names = [];
array(text) slots[3];                     ## three empty texts
atlas ages = [1: 30, 2: 41];              ## plain atlas: int keys and values
atlas(text: i32) balance = ["ada": 20000];
atlas(i32: text) parts = [1: "Celeron"];
atlas(text: text) words = ["red": "rot"];
atlas(text: f64) weights = ["ada": 61.5];
trail(Point) path = [];                   ## shapes (see Shapes)
```

A declaration with a value may leave the brackets out: the variable then
holds what its value holds, so `trail t = ["a", "b"]` and
`trail t = split(line, ",")` are `trail(text)`s. Parameters, results and
empty collections need the brackets. A `[...]` holds texts or numbers, not
both, and the same goes for an atlas's keys and its values (`ERROR 28`).

Every number type can go in the brackets, except as the key of an atlas,
which is an `i32` or a text. Without brackets, a `[...]` of whole numbers
holds `i32`s, and one with a decimal in it `f64`s: `trail t = [1.5, 2]` is a
`trail(f64)`. What goes in must fit, as in a variable of that type. The
numbers are packed: a `trail(u8)` uses 1 byte for each, a `trail(f64)` 8.

A `trail(i32)` and a `trail(f64)` are different types: one can't be stored
in the other or passed as it (`ERROR 28`). Copy it with a loop.

Collections can't hold flags or other collections (a
collection inside a shape inside a collection works: `trail(Row)` where
`Row` has a `trail cells`).

## Variables

### Declarations

```text
declaration = type NAME [ "=" expr ]
            | ( "array" | "trail" ) [ "(" element ")" ] NAME "[" expr "]"
```

A declaration makes a new variable. Without a value it starts with its
type's default (`0`, `0.0`, `""`, `[]`). `array a[n]` and `trail t[n]`
make `n` zeros, or `n` empty texts for an `array(text)`; a negative size
is a runtime error.

The value is computed before the variable exists, so `i32 x = x + 1` is
`ERROR 12`.

### Assignment

```text
assignment = NAME ( "=" | "+=" | "-=" ) expr
           | NAME "[" expr "]" ( "=" | "+=" | "-=" ) expr
```

The variable must be declared (`ERROR 12`), and the value must fit its
type. `t[i] = v` changes one element of an array or trail, or sets a key
of an atlas (adding it if it is new). A text can't be changed this way
(`ERROR 28`): give it a new value instead.

`x += e` is short for `x = x + e`, for a number of any kind, a float or a
text (`name += "!"`), and `t[k] += e` for one element. It follows the
same rules as `+`: `t += 5` with a text `t` is `ERROR 28`. The index of
`t[k] += e` is used twice, to read the element and to set it, so it may
not call a cell (`ERROR 28`): put it in a variable first. Atlas keys that
aren't there yet read as `0` or `""`, which makes counting short:

```
cell i32 main() {
    atlas(text: i32) counts;
    trail(text) words = split("to be or not to be", " ");
    repeat w in words {
        counts[w] += 1;
    }
    i32 total = 0;
    total += len(words);
    print("${counts} ${total}");
}
```

```output
["to": 2, "be": 2, "or": 1, "not": 1] 6
```

`x -= e` is short for `x = x - e`, and `t[k] -= e` for one element, with
the same rules as `-`: it works for numbers and floats, but not for texts
(`ERROR 28`). The whole right side is worked out first, so `x -= a - b`
is `x = x - (a - b)`. A result that doesn't fit is a runtime error, as with
`-` (see [Overflow](#overflow)).

```
cell i32 main() {
    i32 lives = 3;
    lives -= 1;
    trail scores = [10, 20];
    scores[1] -= 5;
    f64 fuel = 1.5;
    fuel -= 0.25;
    print("${lives} ${scores} ${fuel}");
}
```

```output
2 [10, 15] 1.25
```

`*=`, `/=` and `%=` don't exist (`ERROR 27` with a hint to write
`x = x * e`).

### Scope

A variable exists from its declaration to the end of the block (`{ ... }`)
it was declared in. Each cell has its own variables, and every cell of a
file also sees the file's [orbit variables](#orbits-and-latches). A name
that is still in use can't be declared again, not even in an inner block
or as a parameter, and not with the name of an orbit variable (`ERROR 13`);
two separate blocks may each declare their own variable with the same
name.

## Shapes

A shape is a value with named fields, like a `struct` in C or a
dataclass in Python. It is declared at the top level of a file, next to
the cells, with one field per line:

```text
shape = "shape" NAME "{" NEWLINE { field NEWLINE } "}"
field = type NAME [ "=" NUMBER | "=" STRING ]
```

```
shape Enemy {
    i32 x;
    i32 y;
    i32 hp = 3;
    flag alive = 1;
    text name = "drone";
    trail(i32) path;
}

cell i32 main() {
    Enemy e = Enemy(x: 80, y: 10);
    e.hp -= 1;
    push(e.path, e.x);
    print(e);
    print("${e.name} at ${e.x}, ${e.y}");
}
```

```output
Enemy(x: 80, y: 10, hp: 2, alive: 1, name: "drone", path: [80])
drone at 80, 10
```

- **The name starts with a capital letter** (`ERROR 33`), so a shape is
  easy to tell apart from a variable. Shapes can be declared anywhere in
  the file, before or after the cells that use them. A cell can't have a
  shape's name (`ERROR 17`).
- **A field** is a declaration without `latch`: an int of any size, `f64`,
  `flag`, `text`, a collection, or another shape. Two fields can't share
  a name (`ERROR 33`).
- **A start value** is a number or a text written out (`i32 hp = 3`,
  `text name = "drone"`); anything else is `ERROR 33`. Without one a field
  starts empty: `0`, `""`, `[]`, or a shape at its own start values. A
  collection or shape field always starts empty.
- **A shape can't hold itself**, directly or through other shapes,
  because making one would never end (`ERROR 33`). A collection of them
  works, so a tree is a shape with a `trail` of its own kind:

```
shape Node {
    text name;
    trail(Node) kids;
}

cell i32 size(Node n) {
    i32 total = 1;
    repeat k in n.kids {
        total += size(k);
    }
    return total;
}

cell i32 main() {
    Node root = Node(name: "root");
    push(root.kids, Node(name: "a"));
    push(root.kids[0].kids, Node(name: "b"));
    print(size(root));
}
```

```output
3
```

### Making a shape

`Enemy(x: 80, y: 10)` makes a shape. Each field is named, in any order,
at most once (`ERROR 33`), and the fields left out keep their start
values. A value must fit its field the way it would fit a variable of
that type (`ERROR 28`, and `ERROR 4` for a number that doesn't fit).
`Enemy e` with no value is a shape with every field at its start value.

### Fields

`e.x` is field `x` of shape `e`. A field works wherever a variable of its
type does: in expressions and `"${e.x}"`, with `=`, `+=` and `-=`, in `scan(e.name)`,
and, for a collection field, with `push(e.path, 5)`, `e.path[0]`,
`len(e.path)` and `repeat p in e.path`. Fields go as deep as the shapes
do: `game.player.pos.x`.

A field that doesn't exist is `ERROR 33`, which lists the fields the
shape has. A field of a cell's result (`make().x`) needs the shape in a
variable first (`ERROR 8`).

### Copies and sharing

Shapes follow the same rules as collections:

- **`=` copies** the whole shape, with copies of its texts, collections
  and shapes: `Enemy b = a` and `b = a` leave `a` as it is when `b`
  changes.
- **Passing a shape to a cell shares it**: the cell changes the caller's
  shape, in a variable, a field or an element (`hit(enemies[i], 2)`). A
  new one (`far(Point(x: 1, y: 2))`, `far(moved(p))`) is made for the
  call and freed after it.
- **A cell can return a shape** (`cell Enemy spawn(...)`).

```
shape Point {
    i32 x;
    i32 y;
}

cell i32 move(Point p, i32 dx) {
    p.x += dx;
    return p.x;
}

cell i32 main() {
    Point a = Point(x: 1, y: 2);
    Point b = a;
    move(a, 10);
    print("${a} ${b}");
}
```

```output
Point(x: 11, y: 2) Point(x: 1, y: 2)
```

### Comparing and showing shapes

`a == b` is `1` when every field is the same (texts by their characters,
collections element by element); `!=` is the opposite. Both sides must
be the same shape, and no other operator works on a shape (`ERROR 28`):
do the math on its fields. `print(e)`, `"${e}"` and `text(e)` show the
shape's name and every field, as in `Point(x: 11, y: 2)`.

### Collections of shapes

A collection can hold shapes: `trail(Enemy)`, `array(Enemy) a[10]` (ten
shapes at their start values), `atlas(text: Enemy)`. A shape can't be an
atlas's key (`ERROR 28`).

- **`t[i]` is the element itself**: `t[i].hp += 1` changes the shape in
  the trail, and `hit(t[i], 2)` shares it with the cell. `t[i] = e`
  copies `e` into it.
- **`repeat e in t` shares each element**: changing `e.x` changes the
  shape in `t`.
- **`push(t, e)` adds a copy**; `pull(t)` takes the last shape out.
- `has(t, e)` looks for an element equal to `e`, and `print(t)` shows
  every shape.
- A key an atlas of shapes doesn't have is added when it is used, with a
  shape at its start values: `marks["home"].x = 1` works on a new key.

```
shape Entry {
    i32 prio;
    i32 node;
}

cell i32 main() {
    trail(Entry) heap = [Entry(prio: 5, node: 1), Entry(prio: 2, node: 7)];
    if heap[1].prio < heap[0].prio {
        Entry first = heap[0];
        heap[0] = heap[1];
        heap[1] = first;
    }
    repeat e in heap {
        e.prio += 10;
    }
    print(heap);
}
```

```output
[Entry(prio: 12, node: 7), Entry(prio: 15, node: 1)]
```

The index of an element whose fields are used can't call a cell
(`ERROR 28`): the element is found right where it is used, so the call
could run more than once. Put the index in a variable first. Pulling from
a collection of shapes while a `repeat` goes through it would take the
loop's shape away, so it is a runtime error.

### Shapes and other files

A fetched file's shape is written with the file's name: `geom.Point p =
geom.Point(x: 1)`. Its fields need nothing more: `p.x`. An `Orbit` can
hold shapes (`Player player`, or `Entry first = Entry(prio: 1)` with fixed
values), and another file's orbit shape is read-only there, fields
included (`ERROR 31`). Shapes can't go to C functions (`ERROR 28`) and
can't be latches.

## Enums

```text
enum = "enum" NAME "{" NAME { "," NAME } [ "," ] "}"
```

An `enum` is a type whose values are a few names, declared next to the
cells, like a shape: a ship's status, a direction, a kind of card. The
names go on one line or on several. A value is written with the enum's
name in front, `Status.SEA`:

```
enum Status { IDLE, LOADING, SEA }

cell text sign(Status s) {
    route s {
        Status.IDLE {
            return "waiting";
        }
        Status.LOADING {
            return "taking on cargo";
        }
        Status.SEA {
            return "sailing";
        }
    }
    return "";
}

cell i32 main() {
    Status s;
    print(s);
    s = Status.SEA;
    print("${s}: ${sign(s)}");
    print(s == Status.IDLE);
    trail(Status) log = [Status.IDLE, s];
    print(log);
    print(i32(s));
}
```

```output
IDLE
SEA: sailing
0
[IDLE, SEA]
2
```

- **A type of its own.** A `Status` goes only where a `Status` is wanted: a
  number, a text or another enum's value there is `ERROR 28`.
- **What works on it:** `=`, `==`, `!=`, `route`, `print` and `${...}`, which
  show the name, and `has` on a collection. There is no math and no `<`.
- **Its number:** `i32(s)` is `0` for the first name, `1` for the next, and so
  on. A number can't be turned back into an enum.
- **Start value:** a variable, a field or an array's element without a value
  is the first name, and so is `a[k]` of an atlas without that key.
- **Every value in a route.** A [route](#route) on an enum must have an arm
  for each of its values, or an `else`; it is `ERROR 34` with the missing
  names otherwise. A name added to the enum later shows every route that
  forgot it.
- **Where it goes:** variables, latches, orbits, parameters, results, a
  shape's fields and collections (1 byte each). An atlas's keys, `Args`
  options, `scan` and C functions don't take one: use `i32(s)` for C.
- **From another file** it has the file's name in front: `ships.Status s =
  ships.Status.SEA`.

An enum's name starts with a capital letter, and it has at most 256 values;
`ERROR 39` reports a wrong declaration or a name the enum doesn't have.

## Orbits and latches

### Orbit: global variables

A file keeps its global variables in one `Orbit` block, always written
with a capital O. It stands at the top level, next to the cells, and holds
only declarations (`orbit` there gets a hint, `ERROR 27`). Every cell of the file
uses its variables by name, and changes them with `=`, as its own:

```
Orbit {
    i32 score = 0;
    trail(text) log;
}

cell i32 add(i32 points) {
    score = score + points;
    push(log, "+${points}");
    return score;
}

cell i32 main() {
    add(5);
    add(10);
    print("${score} ${log}");
}
```

```output
15 ["+5", "+10"]
```

- A file has at most one orbit (`ERROR 31`), and it holds declarations
  only (`ERROR 31`). Without a value a variable starts empty, as anywhere.
- **Start values are fixed**: numbers, texts, `[...]` lists, latches, and
  operators and text functions on those: `i32 LIMIT = 60 * 60`. A
  variable or a call isn't (`ERROR 31`); set such a value in `main` or a
  cell instead.
- An orbit variable owns its value: `=` copies a text or collection into
  it, and passing its collection to a cell shares it, as for any variable.
- Its texts and collections live until the program ends. A cell that
  returns one returns a copy.
- A variable, parameter or loop counter can't take an orbit variable's
  name (`ERROR 13`), and neither can a cell of the same file (`ERROR 17`).

### latch: values that never change

`latch` in front of a declaration makes a value that can't change: `=`
or `scan` on it is `ERROR 31`. It gets its value where it is declared
(`ERROR 1` without one) and holds an int, f64, flag or text, not a
collection (`ERROR 28`). A latch can be declared in an orbit, for the
whole file, or in a cell, for the rest of its block:

```
Orbit {
    latch i32 HOUR = 60 * 60;
    latch i32 DAY = HOUR * 24;
    latch text TITLE = "Clock";
}

cell i32 main() {
    latch i32 MINUTE = 60;
    i16 small = HOUR / MINUTE;
    print("${TITLE}: ${DAY} seconds a day, ${small} minutes an hour");
}
```

```output
Clock: 86400 seconds a day, 60 minutes an hour
```

A latch whose value is a number is that number wherever it is used, so it
is worked out while compiling and checked like a number written in the
code (`i8 x = HOUR` is `ERROR 4`). Outside an orbit and a cell a
latch is `ERROR 5`. `const` and `final` get a hint (`ERROR 27`).

### Another file's orbit

A file that [fetches](#fetch) another reads that file's orbit variables
and latches with the file's name in front, like its cells: `math.PI`,
`game.score`. Everything that reads a variable works on them: indexes
(`lexer.kinds[pos]`, also in `"${lexer.texts[i]}"`), fields
(`game.player.hp`), `len`, `has`, and `repeat t in lexer.kinds` or
`rev[lexer.kinds]`. They are **read-only** there: only the file that
declares a variable changes it. Giving it or one of its elements a new
value (`lexer.kinds[0] = 1`, `+=`), `scan` into it, `push` or
`pull` on it, or passing its collection to a cell (which could change
it) is `ERROR 31`. Copy it into a variable of your own to change it:
`trail mine = game.log`.

```
fetch math;

cell i32 main() {
    f64 r = 2.0;
    print("${math.PI * r * r|.4}");
}
```

```output
12.5664
```

### Order: when a cell changes what an expression reads

A program runs one cell at a time, so two cells never change an orbit
variable at the same moment. A cell called in the middle of an
expression can still change a variable the expression also reads, as in
`score = score + bonus()` when `bonus` changes `score`. The result is
always as if the expression were read from left to right: `score` is
read before `bonus()` runs, a cell that changes an orbit text it was
passed still sees the text from before, and a `repeat` over an orbit
collection is safe while a called cell changes it. The same goes for a
collection or shape a cell shares: in `t[0] + f(t)`, `t[0]` is read before
`f` changes it.

```
Orbit {
    i32 score = 10;
}

cell i32 bonus() {
    score = 100;
    return 1;
}

cell i32 main() {
    score = score + bonus();
    print(score);
}
```

```output
11
```

## Command-line options: Args

A program's own file can declare the options its user may give on the
command line, in one `Args` block, written with a capital A like `Orbit`.
After `Args` comes a description, then one option per line:

```
Args "greet: says hello to someone" {
    flag loud     "-l, --loud"    "Shout the greeting";
    text name     "-n, --name"    "Who to greet"      = "world";
    i32  times    "-t, --times"   "How many times"    = 1;
    trail(text) files             "files to greet";
}

cell i32 main() {
    repeat i in [1..times] {
        if loud {
            print(upper("hello ${name}!"));
        } else {
            print("hello ${name}");
        }
    }
    print(files);
}
```

```output
hello world
[]
```

That is what the program prints without options. With some:

```text
$ ./greet -l --name Ada --times 2 a.txt b.txt
HELLO ADA!
HELLO ADA!
["a.txt", "b.txt"]
```

- **An option** is a `flag`, `i32` (any size), `f64` or `text` variable,
  then its names (`"-l, --loud"`: one `-` and a letter or digit, and/or
  `--` and a word), then its line for the cheat sheet, and for an int, float
  or text an optional default, a fixed value as in an
  [Orbit](#orbits-and-latches). A flag is `0`, and `1` when it is given.
- **`trail(text)`** takes the arguments that aren't options, in order,
  with an optional text saying what they are. Without one, such an
  argument is a mistake.
- The options are the file's global variables, like an orbit's: every
  cell uses them by name, and may change them. They share their names
  with the orbit (`ERROR 13`).
- The user writes `-n Ada`, `--name Ada` or `--name=Ada`; a flag on its
  own (`-l`, `--loud`). The last value given wins, and after `--`
  everything is an argument, even when it starts with `-`.

**`-h` and `--help`** print a cheat sheet made from the block, and end
the program (exit code `0`) before `main` runs:

```text
$ ./greet --help
greet: says hello to someone

Usage: greet [options] [files...]

Arguments:
  files               files to greet

Options:
  -l, --loud          Shout the greeting
  -n, --name <text>   Who to greet (default: world)
  -t, --times <int>   How many times (default: 1)
  -h, --help          Show this help
```

**A mistake** on the command line (an unknown option, a missing value, a
value that isn't a number or doesn't fit the int, a value for a flag, an
argument the program doesn't take) prints what is wrong, with a "did you
mean" when an option's name is close, then the cheat sheet, on stderr,
and ends the program with exit code `2`:

```text
$ ./greet --nmae Ada
greet: unknown option --nmae (did you mean --name?)

greet: says hello to someone
...
```

The block's own rules (`ERROR 32`): only the program's own file has one,
and only one; each name is written `-x` or `--word` and used once; `-h`
and `--help` are taken; a flag has no default; every option has a help
line; the texts are plain (no `${...}`); one `trail(text)` at most, and no
other collections.

## Scrolls (files)

A `scroll` is an open file, read and written one line at a time. The
file's name is a text, relative to the folder the program runs in:

```text
scroll_decl = "scroll" NAME "=" "scroll" "(" expr ")"
```

```
cell i32 main() {
    scroll notes = scroll("notes.txt");
    push(notes, "buy milk");
    push(notes, "call Ada");
    print(pull(notes));
    repeat line in notes {
        print("- ${line}");
    }
    print(has(notes));
    wipe(notes);
    print(found("notes.txt"));
}
```

```output
buy milk
- call Ada
0
1
```

| Use | Does |
|---|---|
| `scroll s = scroll(path)` | opens the file. A file that isn't there yet reads as empty, and is made by the first `push` (or `wipe`) |
| `push(s, line)` | adds the text `line` and a line break at the end of the file |
| `pull(s)` | the next line, without its line break (`""` at the end of the file) |
| `has(s)` | `1` if there is a line left to read, else `0` |
| `repeat line in s { }` | every line left to read |
| `save(s)` | writes the lines pushed so far to the file now |
| `wipe(s)` | empties the file, and reading starts again from its start |
| `found(path)` | `1` if there is a file called `path`, else `0` (no scroll needed) |

- **Streaming.** A scroll never holds the whole file: reading goes
  forward from where the last read stopped, from the start of the file
  on, and `push` always adds at the end. A read sees every line pushed
  before it. To change a line in the middle, read the lines into a
  `trail(text)`, change them, `wipe` the file and push them back.
- **Saving.** Pushed lines wait in memory and are written when the
  scroll's block ends (like a text is freed there, also through `stop`,
  `skip` and `return`), at `save(s)`, before a read, and when the program
  ends in any other way: after a runtime error, Ctrl-C, `kill`, or a
  crash. A line that can't be written (a full disk, a file that can't be
  written) is a runtime error, never silently lost.
- **Line endings.** `pull` drops a `\r` before the line break, so files
  from Windows read the same.
- **Two scrolls on one file** keep their lines in the order they were
  pushed.
- **Sharing, not copying.** A scroll can be passed to a cell, which shares
  it: the cell reads on from where the caller stopped. It can't be
  copied, get a new value, be returned by a cell, or be kept in an orbit,
  a shape, a collection or a latch (`ERROR 35`), since it is closed at
  the end of its block. `print(s)` and `len(s)` are `ERROR 28`.
- **Warnings.** The compiler warns about a scroll that is opened but never
  used, a `wipe` that erases lines pushed right before it (they would
  never reach the file), and a `push` inside a `repeat` over the same
  scroll (the loop also reads the new lines, and may never end). A
  warning doesn't stop the program: see [Errors](errors.md#warnings).

## Expressions

### Operator precedence

From loosest to tightest binding. Operators on the same line have the same
precedence.

| Operators | Meaning | Grouping |
|---|---|---|
| `\|\|` | or: `1` if either side isn't `0` | left to right |
| `&&` | and: `1` if both sides aren't `0` | left to right |
| `==` `!=` `<` `>` `<=` `>=` | comparison: `1` or `0` | at most one per side of `&&` / `\|\|` |
| `\|` | bitwise or | left to right |
| `^` | bitwise xor | left to right |
| `&` | bitwise and | left to right |
| `<<` `>>` | shift left, shift right | left to right |
| `+` `-` | add, subtract | left to right |
| `*` `/` `%` | multiply, divide, remainder | left to right |
| `-` `!` `~` in front | negate, not, flip every bit | |
| `**` | power | right to left: `2 ** 3 ** 2` is `2 ** 9` |

`**` binds tighter than a `-` in front of it, as in Python: `-2 ** 2` is
`-4`. Parentheses group as usual: `(1 + 2) * 3`.

The bitwise operators bind tighter than comparisons, as in Python and
unlike C: `x & 1 == 0` is `(x & 1) == 0`.

### Arithmetic

`+ - * / % **` work on ints and floats.

- **Width.** Two ints are worked out in 32 bits, also when one is an
  `i8`, `i16`, `u8` or `u16`; with an `i64` or `u32` on either side, in 64
  bits. With a decimal number on either side, the result is an `f64`.
- **With a `u64`** on either side, the result is a `u64`. A negative number
  can't take part in `+ - * / %` with one, and a result below 0 doesn't fit:
  both stop the program, and `i64(x)` gives math with negative numbers. So
  does `-x` of a `u64` (`ERROR 28`). For `**`, `<<` and `>>` only the left
  side counts.
- **Overflow.** A whole-number result that doesn't fit its int stops the
  program with a runtime error: with `i32 top = 2147483647`, `top + 1` is
  an error, and so is `two ** 40` with `i32 two = 2` (two ints), while
  `i64 b = 2` makes `b ** 40` `1099511627776`. `wrap(...)` makes it
  wrap around instead; see [Overflow](#overflow).
- **Constants must fit.** The compiler works out operators on numbers
  written in the code (see below), and a result that doesn't fit is
  `ERROR 4` instead of a wrapped number: `2147483647 + 1` and
  `i64 big = 10 ** 12` are errors, because two ints are worked out in
  32 bits even when the result goes into an `i64`. Write the number
  itself (`1000000000000`, which is an `i64`), or use an `i64`
  variable. Shifts and the bitwise operators work on bits and are not
  checked: `1 << 31` is `-2147483648`.
- **Division** of two ints rounds toward zero, as in C: `7 / 2` is `3`,
  `-7 / 2` is `-3`. `7 / 2.0` is `3.5`.
- **Remainder** `%` has the sign of the left side: `-7 % 3` is `-1`. On a
  `f64` it is C's `fmod`.
- **Dividing by zero**, with `/` or `%`, for ints or floats, is a runtime
  error. `-2147483648 / -1` doesn't fit either (a runtime error, or
  `ERROR 4` written as constants); inside `wrap(...)` it is
  `-2147483648`.
- **Power** with a negative exponent gives `1 / base ** n` rounded toward
  zero: `0` for most bases, `1` for base `1`, `1` or `-1` for base `-1`.
  `0 ** 0` is `1`. On an `f64` it is C's `pow`.

Expressions on numbers written in the code are worked out by the compiler
with the same rules, so `60 * 60` costs nothing at run time; a result that
doesn't fit is `ERROR 4` there, before the program ever runs.

### Overflow

A whole number has a fixed size, so a result can be too big (or too
small) for it. Monorax never lets that pass silently: the program stops
with

```text
[RUNTIME ERROR - a whole number doesn't fit its int (it would wrap around; write wrap(...) if it should) on ln 12]
```

This covers `+ - *`, `**`, `-x`, `+=` and `-=`, the smallest int divided
by `-1`, and storing a value where it doesn't fit: an `i8`, `i16`, `u8`,
`u16` or `u32` (a variable, field, element, parameter or a cell's result), an
`i64` into an `i32` or into a plain collection, a negative number into a `u64`, or where an `i32` is needed (an
index, the ends and step of a `repeat`, an array's size, `n` in `t * n`
and `chr(n)`), and a conversion
such as `i32(d)` whose value is too big for that size. The check is one instruction after each
operation, so it costs very little.

`wrap(e)` asks for wrapping around instead, for code that needs it:
hashes, random numbers, checksums, emulated hardware. Everything written
inside the parentheses keeps the lowest bits that fit, as C and Go do,
and the value of `wrap(...)` may be stored in a smaller int, keeping its
bits. Cells called from inside it still check their own math.

```
cell i32 main() {
    i32 top = 2147483647;
    print(wrap(top + 1));
    i32 hash = 5381;
    text word = "hello";
    repeat c in word {
        hash = wrap(hash * 33 + ord(c));
    }
    print(hash);
    i8 byte = wrap(top);
    print(byte);
}
```

```output
-2147483648
261238937
-1
```

`wrap` takes whole numbers only (`ERROR 28` for an `f64`, which doesn't
wrap). The shift and bitwise operators work on bits and are never
checked: `1 << 31` is `-2147483648`.

### Comparisons

`== != < > <= >=` compare two numbers, or two texts (character by
character: `"ab" < "abc"`, `"Z" < "a"`), and give `1` or `0`. Numbers of
different types are compared by their value: `-1` is below every `u64`,
unlike in C. At most one
comparison may stand on each side of `&&` and `||`: `1 < x < 9` is
`ERROR 10`; write `1 < x && x < 9`.

### Logical operators

`&&`, `||` and `!` take whole numbers (`0` is false, anything else true)
and give `1` or `0`. `&&` and `||` short-circuit: the right side only runs
when it can change the answer, so in `b != 0 && a / b > 2` the division
never happens when `b` is `0`. Python's `and`, `or` and `not` get a hint
(`ERROR 27`).

### Bitwise operators

| Operator | Meaning | `12` op `10` |
|---|---|---|
| `&` | bits set on both sides | `8` |
| `\|` | bits set on either side | `14` |
| `^` | bits set on one side only | `6` |
| `<<` | shift left: `x << n` is `x * 2 ** n` | `12 << 2` is `48` |
| `>>` | shift right, keeping the sign | `12 >> 1` is `6`, `-8 >> 1` is `-4` |
| `~` (in front) | flip every bit: `~x` is `-x - 1`; of an unsigned number, its own bits | `~12` is `-13`; `243` for a `u8` |

They take whole numbers only (`ERROR 28` for an `f64` or text). Shifts are
about bits, so they are not checked for overflow (see
[Overflow](#overflow)): shifting by the width (32, or 64 for an `i64`, `u32`
or `u64`) or
more gives `0` for `<<`, and `0` or `-1` for `>>`. Shifting by a negative
number is a runtime error, or `ERROR 4` when the number is written in the
code.

### Conversions

An int goes into an `f64` by itself (`f64 d = 5`); the other way needs a
conversion. A type name used like a function converts:

| Write | Gives |
|---|---|
| `i32(d)` | the `f64` `d` without its decimals, rounded toward zero (`i32(-3.9)` is `-3`) |
| `i32(s)` | the number of the [enum](#enums) value `s`, from 0 |
| `i64(n)` | the int `n` in another size, so `i64(a) * b` is worked out in 64 bits |
| `f64(n)` | the int `n` as an `f64`, so `f64(7) / 2` is `3.5` |
| `flag(x)` | `1` unless `x` is `0` |
| `text(x)` | `x` as text, the same as `"${x}"` |
| `i32(t)`, `f64(t)` | the number written in the text `t` (a runtime error if there is none) |

Every number type converts this way: `u8(n)`, `u64(t)`, `f32(d)`. The value must fit the
size: `i8(300)` is `ERROR 4`, and a value worked out while the program runs
that doesn't fit is a runtime error (`i8(wrap(n))` keeps the lowest 8 bits).

### Text expressions

| Write | Gives |
|---|---|
| `a + b` | the two texts joined (both must be texts: `"n=" + 5` is `ERROR 28`) |
| `t * 3`, `3 * t` | `t` three times (`""` for 0 or less) |
| `a == b`, `a < b` ... | `1` or `0`, comparing character by character |
| `t[i]` | the character at `i`, from 0, as a one-character text; `t[-1]` is the last |
| `t[a:b]` | the characters from `a` up to, not including, `b`; `t[:b]` and `t[a:]` from the start and to the end |
| `rev[t]` | the characters back to front |

An index outside the text is a runtime error; a slice never is: its ends
move to the edges of the text, so `t[2:100]` is everything from 2 on.
Texts also have [functions](builtins.md#text-functions) (`upper`, `find`,
`replace` ...). Monorax has no methods, so Python's `t.upper()` is
`upper(t)` (`ERROR 8` with a hint).

### Values in text

`${expr}` inside a text inserts the value of any expression: a name,
arithmetic, a call, another text.

```
i32 a = 2;
i32 b = 3;
print("${a} + ${b} = ${a + b}");
```

```output
2 + 3 = 5
```

A `$` or `{` on its own is ordinary text; only `${` starts a value. A
collection is shown the way `print` shows it (`[1, 2]`).

### Format options

Options after `|` inside `${...}` change how a value is shown. They can be
combined in any order, each at most once.

| Option | `${42\|...}` shows | Meaning |
|---|---|---|
| *(none)* | `42` | decimal |
| `x` | `2a` | hexadecimal, lowercase, no `0x` |
| `b` | `101010` | binary, no `0b` |
| a width, like `5` | `   42` | pad on the left with spaces (1 to 64) |
| a width with a leading 0, like `05` | `00042` | pad with zeros |
| `.2` (for a decimal number) | `${3.14159\|.2}` is `3.14` | that many decimals |
| `asc` (for a text) | `${"Hi"\|asc}` is `72 105` | the character codes, which take `x`, `b` and widths too |

`x` and `b` show a negative number's bits at its width: `${-1|x}` is
`ffffffff` for an int, `ff` for an `i8` variable. A text takes only a
width (and `asc`), a decimal number only a width and decimals (`ERROR 23`). A
misspelled option gets a hint (`did you mean 'x' instead?`).

Inside `${...}` a single `|` starts an option, so a bitwise or needs
brackets: `"${(a | b)|b}"`. `"${a | b}"` shows `a` in binary.

### Collection expressions

| Write | Gives |
|---|---|
| `[1, 2, 3]`, `["a", "b"]` | a list of values, for an array or trail |
| `[1: 30, 2: 41]` | key: value pairs, for an atlas |
| `[]` | an empty collection of any kind |
| `t[i]` | the element at `i`, from 0 (a runtime error outside the collection) |
| `a[k]` | the value of key `k` of an atlas, or `0` / `""` when it isn't a key |
| `rev[t]` | the collection back to front, as a copy |

A `[...]` can only be stored, passed to a built-in or returned; it can't
be printed directly. The [collection built-ins](builtins.md#collections)
(`len`, `push`, `pull`, `has`, `split`, `join`) are listed with the other
built-in functions.

## Statements

### Blocks

```text
block = "{" NEWLINE* { statement } "}"
```

A block is a list of statements, one per line, between `{` and `}`.
Variables declared in it end at its `}`, and so do the texts and
collections they hold (see [Memory](#memory)). Code may be nested 1000
levels deep (`ERROR 29`).

### if and else

```text
if = "if" expr block [ "else" ( if | block ) ]
```

```
if n > 0 {
    print("positive");
} else if n < 0 {
    print("negative");
} else {
    print("zero");
}
```

The condition is a whole number: `0` is false, anything else true.
Parentheses around it are optional. A lone `=` where `==` was meant gets a
hint (`ERROR 27`).

### route

```text
route = "route" expr "{" { arm } [ "else" block ] "}"
arm   = value { "," value } block
value = expr | range
```

`route` picks one block by a value, in place of a long `if` / `else if`
chain: the first arm whose values hold the subject runs, then the
program goes on after the route. Exactly one arm runs (there is no
fall-through, so no `stop` is needed to end an arm), or the `else` block
when no arm matches, or nothing when there is no `else`.

```
cell text grade(i32 score) {
    route score {
        [90..100] {
            return "A";
        }
        [80..89] {
            return "B";
        }
        else {
            return "F";
        }
    }
}

cell text action(text command) {
    route command {
        "go", "run" {
            return "moving";
        }
        "stop" {
            return "halt";
        } else {
            return "unknown: ${command}";
        }
    }
}

cell i32 main() {
    print("${grade(95)} ${grade(85)} ${grade(10)}");
    print(action("run"));
    print(action("fly"));
}
```

```output
A B F
moving
unknown: fly
```

- The subject is a whole number of any type (a `flag` too), a `text` or an
  [enum](#enums). It is worked out once. A decimal number is `ERROR 28`: decimals are rarely exactly
  equal, so compare them with `if`.
- Each arm starts on its own line with one or more values, separated by
  commas, then its block. An int route also takes
  [ranges](#repeat-over-a-range), from low to high: `[1..5]` holds 1 to 5,
  `[1..5)` holds 1 to 4.
- The values are fixed: numbers and texts written out (a text with no
  `${...}`), constant expressions like `-1` or `2 * 8`, and latches.
  They must fit the subject (`ERROR 4` for `200` in an `i8` route) and
  be of its type (`ERROR 28`).
- A route on an enum must have every one of its values, or an `else`.
- A value may be in one arm only, also through a range. `else` comes
  last, on its own line or as `} else {`.
- `stop` and `skip` in an arm act on the loop around the route, as in an
  `if`. `return` leaves the cell.

Breaking these rules is `ERROR 34`. The words `switch` and `match` get a
hint (`ERROR 27`).

Dense small numbers (at least 4 values or ranges, within 1024 numbers,
at least half of them used) become a jump table: one subtraction, one
compare and one jump, however many arms there are. Other int routes are a
chain of compares, one per value or range. A text route finds the
subject among its texts with one call, then jumps the same way.

### chase

```text
chase = "chase" expr block
```

`chase` runs its block as long as the condition holds, checking it before
every round, like `while`. It may run zero times.

### repeat over a range

```text
repeat = "repeat" NAME "in" range [ "by" expr ] block
range  = ( "[" | "(" ) expr ".." expr ( "]" | ")" )
```

`repeat i in [a..b]` counts `i` from `a` up to `b`. The brackets say
whether each end counts, as in mathematics: **a square bracket includes
its end, a round one leaves it out.**

```
repeat i in [0..5] { }          ## 0 1 2 3 4 5
repeat i in [0..5) { }          ## 0 1 2 3 4
repeat i in (0..5] { }          ## 1 2 3 4 5
repeat i in (0..5) { }          ## 1 2 3 4
repeat i in [0..10] by 4 { }    ## 0 4 8 (stops before passing 10)
repeat i in (0..9] by 3 { }     ## 3 6 9 (starts one step after 0)
repeat i in [5..1] by -1 { }    ## 5 4 3 2 1
```

- The counter is a new `i32` that only exists inside the loop; its name
  must not be in use (`ERROR 13`).
- `by s` sets the step. **The loop counts up, unless the step is below 0**:
  `[5..1]` written out without `by -1` is `ERROR 26`, and so is
  `[1..5] by -1`.
- A range with nothing in it runs zero times: with an empty `t`,
  `[0..len(t))` and `[1..len(t))` don't run at all.
- `a`, `b` and `s` are computed once, before the first round. `by 0`
  written as a number is `ERROR 26`; a step that works out to 0 counts
  as 1.
- The body may change the counter; the loop continues from its new value
  and ends once it reaches or passes the end. Ranges up to the 32-bit
  limits are safe: `[0..2147483647]` ends normally.

### repeat over a collection or text

```text
repeat = "repeat" NAME "in" ( NAME | "rev" "[" NAME "]" ) block
```

`repeat x in t` gives `x` each element of an array or trail, each key of
an atlas, each character of a text (as a one-character text), or each
line of a [scroll](#scrolls-files) that is left to read, from the
first to the last; `rev[t]` goes from the last to the first. Changing the
collection in the loop is safe: the length is checked every round, so
elements pushed in the loop are visited too, and `pull(a, k)` on an atlas
never makes the loop skip one of the other keys. `repeat x in t[i].path`
finds its collection once, before the first round: the loop goes on
through that one when its body changes `i` or takes the element out of
`t`.

### stop and skip

`stop` leaves the innermost `chase` or `repeat`. `skip` goes on with its
next round: in a `chase` it checks the condition again, in a `repeat` it
moves to the next number or element. Both must be inside a loop of the
same cell (`ERROR 20`).

### return

`return expr` leaves the cell with its result, which must fit the cell's
type. A cell that ends without `return` returns its type's default value
(`0`, `""`, `[]` ...).

### print and emit

```text
print = ( "print" | "emit" ) "(" [ expr ] ")"
```

`print(x)` shows a value followed by a line break: a number, a text, a
collection (`[1, 2]`, `["a", "b"]`, `[1: 30]`) or a shape. `print()`
prints an empty line. `emit(x)` shows the value the same way but doesn't
end the line, so the next output goes on after it; `emit()` shows
nothing. The parentheses are required (`print x` is `ERROR 1` with a
hint).
[`scan`](builtins.md#scan) and [`menu`](builtins.md#menu) are the other
built-ins that talk to the user.

### Calls as statements

A call to a cell, `scan` or a built-in may stand on its own line. Its
result is then thrown away (and freed, for a text or collection).

## Cells

```text
cell  = "cell" type NAME "(" [ param { "," param } ] ")" block
param = type NAME
```

A cell is a function. It has a result type, a name and up to 32 parameters
(`ERROR 18`). Cells can call each other in any order, including cells
defined further down the file and themselves (recursion). Two cells of a
file can't share a name, and a cell can't take the name of a built-in
(`ERROR 17`). A call needs exactly as many arguments as there are
parameters (`ERROR 16`).

```
cell i32 fib(i32 n) {
    if n < 2 {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}

cell i32 main() {
    print(fib(20));
}
```

```output
6765
```

### Parameters and arguments

- A **number or text** parameter is a copy: changing it in the cell
  doesn't change the caller's variable. (A text the cell only reads
  isn't really copied: since a text never changes, the cell reads the
  caller's. That makes passing a long text cheap, and behaves the same.)
- A **collection** parameter is **shared**: the cell works on the
  caller's collection, so a `push` in the cell is seen by the caller, as
  with lists in Python. A variable must be of exactly the parameter's
  type (`ERROR 28`). A value made for the call, like `[1, 2]`, a cell's
  result or `split(...)`, is made, shared for the call, and freed after
  it, so `total([1, 2, 3])` works.
- A **shape** parameter is shared the same way.
- An **element** of a collection of shapes, as in `f(t[i])` or
  `f(t[i].path)`, stays alive until the call ends, even when the cell
  takes it out of `t`. What `pull` gives the cell is then a copy.
- A **cell** parameter holds a cell: see [Cells as values](#cells-as-values).

### Cells as values

A cell can be passed to another cell, kept in a variable and called
through it. Its type says what it takes and gives:
`cell <result>(<parameter types>)`, like a cell's header without the
names:

```text
cell_type = "cell" type "(" [ type { "," type } ] ")"
```

```
fetch math;

cell f64 square(f64 x) {
    return x * x;
}

## The slope of any cell f that turns an f64 into an f64.
cell f64 slope(cell f64(f64) f, f64 x) {
    f64 h = 0.000001;
    return (f(x + h) - f(x - h)) / (2.0 * h);
}

cell i32 main() {
    print("${slope(square, 3.0)|.3}");
    print("${slope(math.sin, 0.0)|.3}");
    cell f64(f64) f = math.cos;
    print(f(0.0));
    f = square;
    print(f(1.5));
}
```

```output
6.000
1.000
1.0
2.25
```

- A cell's name without `( )` is the cell as a value: `square`, a
  fetched file's `math.sin`, or an `extern cell` (a C function).
- A cell type matches a cell that takes and gives exactly those types
  (`cell i32(i32)` doesn't take a cell `f64(f64)`: `ERROR 28`).
- A cell value can be a parameter, a variable (which starts with a cell:
  `cell f64(f64) f = square`), an orbit variable, a latch, or a cell's
  result (`cell cell f64(f64) pick(i32 n)`).
- For now it takes at most 6 parameters and no texts, and can't be kept
  in a shape, a collection or `Args`, or go to an extern cell
  (`ERROR 36`). A cell with a text parameter can't be passed as a value.

### Results

A cell returns any type, including a text or a collection
(`cell trail(text) names()`), which the caller then owns. A call whose
result is a collection or text that isn't kept is freed straight away.

### main

`main` must be a cell of the program's own file (`ERROR 6`), take no
parameters (`ERROR 19`) and return an `i32`, the program's exit code. The
shell keeps only the lowest 8 bits of it, so `return 300` shows as `44`.

## Files and C functions

### fetch

```text
program = { "fetch" NAME NEWLINE } cell { cell }
```

`fetch name` uses another file's cells, like Python's `import`. Its cells
are then called with the file's name in front: `math.gcd(12, 18)`.

- `fetch math` reads `math.rax` from the folder of the file that fetches
  it, or else from the [standard library](library.md) (the repository's
  `lib/` folder).
- `fetch` lines come before the first cell (`ERROR 30`).
- A file sees only the files it fetched itself. Each file is read once,
  however many files fetch it.
- A fetched file's names are its own: `math.abs` and your own `abs` are
  different cells.
- A fetched file gives its cells and its [orbit](#another-files-orbit)'s
  variables and latches (`math.PI`), which are read-only there. A name it
  doesn't have, like `math.pi`, is `ERROR 30`.
- A fetched file needs no `main`; if it has one, it is an ordinary cell.

Errors in a fetched file are reported with its name:
`[ERROR 28 - ... on ln 3 in shapes.rax]`. See
[Use and write libraries](../tasks/libraries.md).

### extern cell

```text
extern = "extern" "cell" type NAME "(" [ param { "," param } ] ")"
```

An `extern cell` declares a C function from the C or math library, which
every program is linked with. It has no body, and is called like any
cell:

```
extern cell i32 abs(i32 n);
extern cell i32 strlen(text s);

cell i32 main() {
    print(abs(-5) + strlen("four"));
}
```

```output
9
```

Its parameters and result may be ints, floats, flags and texts; collections
can't go to C (`ERROR 28`). How each type is passed, and what to watch
out for, is described in [Call C functions](../tasks/c-functions.md).

## Memory

Texts, collections and shapes live on the heap and are freed
automatically: each when the block that declared its variable ends, also
when `stop`, `skip` or `return` leave the block early. A text, collection
or shape a cell returns is handed to the caller instead of being freed.
An orbit variable's lives until the program ends. A
[scroll](#scrolls-files) is closed the same way, at the end of its block,
after writing the lines pushed to it. A shape frees its
texts, collections and shapes with it. Nothing has to be freed by
hand ([`dump`](#dump-and-hold) does it earlier when that helps), and there
is no garbage collector: when memory is freed is known when the
program is compiled. See [Values, copies and
sharing](../concepts/overview.md#values-copies-and-sharing).

### dump and hold

```text
dump    = "dump" NAME
declare = "hold" type NAME [ "=" expr ]
```

`dump x` frees `x` now instead of at the end of its block, for a big value
that is only needed for a while. For a scroll it closes the file.

```
cell i32 main() {
    trail numbers = [];
    repeat i in [1..1000] {
        push(numbers, i * i);
    }
    i32 count = len(numbers);
    dump numbers;                ## its memory is free from here on
    print("${count} numbers");
    numbers = [1, 2];            ## a new value: it can be used again
    print(numbers);
}
```

```output
1000 numbers
[1, 2]
```

After a `dump` the variable has no value. The compiler follows every way
the cell can run, and using the variable where it may have been dumped is
an error, until it gets a new value:

```text
[ERROR 38 - Expected a variable that has a value (t may have been dumped on ln 4; give it a new value first), Got t on ln 6]
```

- That includes a `dump` on one side of an `if`, and one in a loop that
  the next round would run into again.
- So nothing is freed twice or used after it is freed, and nothing has to
  be checked while the program runs.
- Only a variable declared in the cell can be dumped: not a parameter, the
  variable of a `repeat`, a latch, an orbit variable (give it an empty
  value: `cache = []`), or a field or element. A collection can't be dumped
  inside a `repeat` that goes through it.
- A `dump` isn't needed: what isn't dumped is freed at the end of its
  block, also when only some ways through the cell dump it.

`hold` in front of a declaration turns that last part off for one
variable: nothing frees it but `dump`. The compiler warns when there is a
way out of its block without one. `return x` counts, since it hands the
value to the caller.

```
cell i32 main() {
    hold trail(text) names = ["Ada", "Alan"];
    print(join(names, ", "));
    dump names;
}
```

```output
Ada, Alan
```

`hold` works for texts, collections, shapes and scrolls; anything else has
nothing to free (`ERROR 38`).

### @memory trace

`@memory trace` at the top of the program's file, above its `fetch` lines,
shows all of this while the program runs: one line on stderr for each
text, collection, shape or scroll that is made, needs more room, or is
freed. Each gets a number (`#1`), so its lines can be matched.

```text
@memory trace

cell i32 main() {
    trail(i32) t = [1, 2];
    if len(t) == 2 {
        text s = "inside";
    }
    t = [7];
    print(t[0]);
}
```

```text
[memory] ln 4 in main: made trail #1
[memory] ln 6 in main: made text #2
[memory] ln 7 in main: freed text #2, made on ln 6 in main ("inside")
[memory] ln 8 in main: made trail #3
[memory] ln 8 in main: made trail #4
[memory] ln 8 in main: freed trail #1, made on ln 4 in main (2 elements)
[memory] ln 8 in main: freed trail #3, made on ln 8 in main (1 element)
7
[memory] ln 10 in main: freed trail #4, made on ln 8 in main (1 element)
[memory] 4 made, 4 freed
```

- What a block made is freed on the line of its `}`.
- `t = [7]` makes two trails: the `[7]` itself, and the copy of it that
  `t` gets. `t`'s old elements are freed.
- `not yet freed (still in use)` is an element that was taken out of its
  collection while a cell or a `repeat` still used it. It is freed when
  they are done.
- A runtime error ends the program without freeing what it had: the last
  line then lists what was never freed.

The setting doesn't change what the program does or prints, only a
program's own file can have it, and `trace` is the only setting so far
(`ERROR 37`).

## Not supported yet

- Collections of flags, and collections inside collections.
- Character literals (`'a'`) and the `sym` type: a character is a
  one-character text.
- `none`, `mass`. Without `none`, a shape can't have
  an optional field or hold itself (use a `trail` of them).
- Shapes in C functions (`extern shape`), and making a shape without
  naming its fields.
- Enums whose values carry data, and turning a number into an enum.
- Exponent number literals (`1e9`).
- Shortcuts other than `+=` and `-=` (like `x *= 2`).
- Block comments.
- Binary files, and changing a file in the middle (a scroll reads lines
  and adds them at the end).

What is planned is on the [Roadmap](../project/roadmap.md).
