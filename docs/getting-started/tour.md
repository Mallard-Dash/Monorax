# A tour of Monorax

Every example on this page is a complete program. Save one in a file such as
`hello.rax` and build it with the [`monorax` command](install.md#the-monorax-command):

```sh
monorax hello.rax     # creates ./hello
./hello; echo $?      # runs it and shows the exit code
```

The examples build on each other, from a first `print` to collections shared
between cells. Each one links to the reference page that explains the rules
behind it.

## Hello, world

```
cell i32 main() {
    print("Hello, world!");
}
```

```output
Hello, world!
```

Every program needs a [`cell`](../reference/language.md#keywords) called `main`. It takes
no parameters and returns an `i32`. A cell that ends without `return` returns
`0`, so this program exits with `0`.

`print` always takes parentheses and ends the line; its twin
[`emit`](../reference/builtins.md#emit) doesn't end the line. Text goes
in double quotes; see [Text](../reference/language.md#text).

## Variables and arithmetic

```
cell i32 main() {
    i32 a = 17;
    i32 b = 5;
    print("${a} / ${b} = ${a / b}");
    print("${a} % ${b} = ${a % b}");
    print("2 ** 10 = ${2 ** 10}");
}
```

```output
17 / 5 = 3
17 % 5 = 2
2 ** 10 = 1024
```

- `i32` is a 32-bit integer. `i32` and `i32` mean the same; see
  [Numbers](../reference/language.md#whole-numbers) for smaller and bigger ones,
  and for decimals.
- `/` rounds toward zero and `%` is the remainder. `**` is the power.
  `x += 5` is short for `x = x + 5`, and `x -= 5` for `x = x - 5`.
  The full list, with precedence, is in [Operators](../reference/language.md#operator-precedence).
- `${...}` puts the value of any expression into text; see
  [Values in text](../reference/language.md#values-in-text).
- A statement ends with `;`, as in C. The `;` is optional: a line break
  ends a statement too, so you may leave it out. A block's `}` needs no
  `;`. See
  [Statements and line breaks](../reference/language.md#line-breaks-end-statements).

## Big numbers and decimals: i64 and float

```
cell i32 main() {
    i64 stars = 100000000000;
    print("${stars * 4} stars");

    f64 price = 2.50;
    i32 count = 3;
    f64 total = price * count;
    print("total: ${total}");
    print("rounded: ${10 / 3.0|.2}");
    print("whole: ${i32(total)}");

    i8 small = 127;
    small = wrap(small + 1);
    print("small: ${small}");

    i32 empty;
    print("empty: ${empty}");
}
```

```output
400000000000 stars
total: 7.5
rounded: 3.33
whole: 7
small: -128
empty: 0
```

- Whole numbers come in four sizes: `i8`, `i16`, `i32` and `i64`, and
  without negative numbers as `u8`, `u16`, `u32` and `u64` (a `u8` is a
  byte, 0 to 255). A result that gets too big for its int stops the
  program with a runtime error (and numbers written in the code that don't
  fit are a compile error), so a mistake never goes unnoticed. When going
  around is what you want, as for `small` here, say so with `wrap(...)`:
  127 + 1 then becomes -128.
- `f64` is a number with decimals. An `i32` mixed with an `f64` gives a
  `f64`, so `10 / 3.0` is `3.333...`, while `10 / 3` is still `3`.
  `${...|.2}` shows two decimals, and `i32(d)` drops the decimals. `f32`,
  `f16` and `f8` are smaller and less exact.
- A variable declared without a value starts at `0` (`""` for a text, `[]`
  for a collection).

See [Numbers](../reference/language.md#whole-numbers) for all the rules.

## The exit code

The value `main` returns becomes the program's exit code.

```
cell i32 main() {
    return 300;
}
```

```sh
./exit; echo $?
```

```output
44
```

The shell only keeps the lowest 8 bits, so `300` shows up as `44`.

## Conditions: if and else

```
cell i32 sign(i32 n) {
    if n > 0 {
        return 1;
    } else if n < 0 {
        return -1;
    }
    return 0;
}

cell i32 main() {
    print(sign(-7));
    print(sign(0));
    print(sign(12));
}
```

```output
-1
0
1
```

Parentheses around a condition are optional: `if n > 0 {` and
`if (n > 0) {` are the same. `else` must be on the same line as the `}`
before it, or the parser reports `ERROR 14`. Combine conditions with `&&`,
`||` and `!`.

## Picking by a value: route

A long `if` / `else if` chain on one value is a `route`: each arm lists
values or ranges, and the first that holds the value runs. Only that arm
runs, then the program goes on after the route.

```
cell text day_kind(i32 day) {
    route day {
        [1..5] {
            return "work";
        }
        6, 7 {
            return "weekend";
        }
        else {
            return "no such day";
        }
    }
}

cell i32 main() {
    print(day_kind(3));
    print(day_kind(7));
    print(day_kind(9));
    route "stop" {
        "go" {
            print("moving");
        }
        "stop" {
            print("halt");
        }
    }
}
```

```output
work
weekend
no such day
halt
```

The value is an `i32` or a `text`; the arm values are written out (or
latches), and each may be in one arm only (see
[route](../reference/language.md#route)).

## Yes or no: flag

```
cell flag is_leap(i32 year) {
    return year % 4 == 0 && year % 100 != 0 || year % 400 == 0;
}

cell i32 main() {
    flag found;
    repeat year in [1897..1905] {
        if !found && is_leap(year) {
            print("first leap year: ${year}");
            found = 1;
        }
    }
    print(found);
}
```

```output
first leap year: 1904
1
```

A `flag` holds `0` or `1`. It starts at `0`, and a condition takes it as
it is: `if found {`, `if !found {`. It only takes values that are always
0 or 1, like a comparison or another flag; `flag(x)` turns an int into one.
See [Numbers](../reference/language.md#whole-numbers).

## Loops: chase

`chase` is a while loop. This program adds 1 to 10 and returns the total.

```
cell i32 main() {
    i32 total = 0;
    i32 i = 1;
    chase i <= 10 {
        total = total + i;
        i = i + 1;
    }
    return total;
}
```

```output
55
```

(That is the exit code; see [The exit code](#the-exit-code).)

## Loops: repeat

`repeat` counts through a range. A square bracket includes that end, a
round one leaves it out: `[1..5]` is 1 to 5, `[1..5)` is 1 to 4.

```
cell i32 main() {
    repeat i in [1..5] {
        print("${i|2} squared is ${i * i|3}");
    }
}
```

```output
 1 squared is   1
 2 squared is   4
 3 squared is   9
 4 squared is  16
 5 squared is  25
```

Set a step with `by`. With a step below 0 the loop counts down:

```
cell i32 main() {
    repeat i in [10..0] by -5 {
        print(i);
    }
}
```

```output
10
5
0
```

The `|2` and `|3` after a value pad it to that width; see
[Formatting numbers](#formatting-numbers). The exact rules for ranges,
steps and direction are in [What the parser accepts](../reference/language.md#repeat-over-a-range).

## Leaving a loop: stop and skip

`skip` goes on with the next round and `stop` leaves the loop. This program
prints the prime numbers below 50.

```
cell i32 is_prime(i32 n) {
    if n < 2 {
        return 0;
    }
    i32 d = 2;
    chase d * d <= n {
        if n % d == 0 {
            return 0;
        }
        d = d + 1;
    }
    return 1;
}

cell i32 main() {
    repeat n in [1..50] {
        if !is_prime(n) {
            skip;
        }
        print(n);
    }
}
```

```output
2
3
5
7
11
...
47
```

And `stop`, to find the first square bigger than 200:

```
cell i32 main() {
    i32 n = 1;
    chase 1 {
        if n * n > 200 {
            stop;
        }
        n = n + 1;
    }
    print("${n} * ${n} = ${n * n}");
}
```

```output
15 * 15 = 225
```

`chase 1` runs forever, because any value other than `0` is true. `stop`
and `skip` must be inside a loop in the same cell (`ERROR 20`).

## Cells and recursion

A cell can call any cell in the file, including itself:

```
## Prints the first 20 Fibonacci numbers, using a recursive cell.
cell i32 fib(i32 n) {
    if n < 2 {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}

cell i32 main() {
    i32 i = 0;
    chase i < 20 {
        print(fib(i));
        i = i + 1;
    }
}
```

```output
0
1
1
2
3
5
...
4181
```

A comment starts with `##`. An `i32` parameter is a copy, so changing `n`
inside `fib` doesn't change the caller's value. A cell has at most 32
parameters.

## Cells as values

A cell can be handed to another cell by its name. The parameter's type
says what the cell takes and gives, `cell f64(f64)`, and it is called like
any cell:

```
cell f64 square(f64 x) {
    return x * x;
}

cell f64 half(f64 x) {
    return x / 2.0;
}

cell i32 show(cell f64(f64) f) {
    print("${f(1.0)} ${f(2.0)} ${f(3.0)}");
    return 0;
}

cell i32 main() {
    show(square);
    show(half);
}
```

```output
1.0 4.0 9.0
0.5 1.0 1.5
```

That is how the [algebra library](../libraries/algebra.md) finds
the slope, the zeros and the area of any function:
`algebra.slope(square, 3.0)` is about `6.0`. See
[Cells as values](../reference/language.md#cells-as-values).

## Formatting numbers

Options after `|` inside `${...}` change how a number is shown.

```
cell i32 main() {
    i32 n = 42;
    print("decimal ${n}");
    print("hex     ${n|x}");
    print("binary  ${n|b|08}");
    print("padded  [${n|5}]");
    print("zeros   [${n|05}]");
}
```

```output
decimal 42
hex     2a
binary  00101010
padded  [   42]
zeros   [00042]
```

Options can be combined in any order. All of them are listed in
[Options](../reference/language.md#format-options).

## Bits: & | ^ << >> ~

```
cell i32 main() {
    i32 a = 12;
    i32 b = 10;
    print("${a|04|b} and ${b|04|b}");
    print("&  ${a & b|04|b}");
    print("|  ${(a | b)|04|b}");
    print("^  ${a ^ b|04|b}");
    print("<< ${a << 2}, >> ${a >> 2}, ~ ${~a}");
    if a & 1 == 0 {
        print("a is even");
    }
}
```

```output
1100 and 1010
&  1000
|  1110
^  0110
<< 48, >> 3, ~ -13
a is even
```

The bitwise operators bind tighter than comparisons, so `a & 1 == 0` is
`(a & 1) == 0`. Inside `${...}` a bitwise `|` needs brackets, since a
single `|` there starts an option. See
[Bitwise operators](../reference/language.md#bitwise-operators).

## Collections: trail

A `trail` grows and shrinks, like a Python list.

```
cell i32 main() {
    trail t = [3, 1, 4];
    push(t, 1);
    push(t, 5);
    print(t);
    print(rev[t]);
    print("length ${len(t)}, last ${pull(t)}");
    print(t);
}
```

```output
[3, 1, 4, 1, 5]
[5, 1, 4, 1, 3]
length 5, last 5
[3, 1, 4, 1]
```

An `array` works the same way but keeps its length, so `push` and `pull`
only work on a `trail`. See [Using one](../reference/builtins.md#collections) for every
operation.

## Collections: atlas

An `atlas` maps keys to values, like a Python dict. A missing key reads as
`0`, which makes counting short:

```
cell i32 main() {
    trail rolls = [3, 1, 3, 6, 1, 3];
    atlas counts = [];
    repeat r in rolls {
        counts[r] = counts[r] + 1;
    }
    repeat k in counts {
        print("${k}: ${counts[k]}");
    }
    print(has(counts, 2));
}
```

```output
3: 3
1: 2
6: 1
0
```

Keys come back in the order they were added. `has` tells a missing key
from a key whose value is `0`. See
[Going through one](../reference/language.md#repeat-over-a-collection-or-text).

## Collections and cells

Passing a collection to a cell **shares** it: the cell changes the
caller's collection.

```
cell i32 add_squares(trail t, i32 n) {
    repeat i in [1..n] {
        push(t, i * i);
    }
    return len(t);
}

cell i32 main() {
    trail sq = [];
    add_squares(sq, 4);
    print(sq);
}
```

```output
[1, 4, 9, 16]
```

A cell can also make a collection and return it. The caller gets it to keep:

```
cell trail evens(i32 n) {
    trail out = [];
    repeat i in [0..n] by 2 {
        push(out, i);
    }
    return out;
}

cell i32 main() {
    trail e = evens(10);
    print(e);
}
```

```output
[0, 2, 4, 6, 8, 10]
```

Collections are freed automatically when the block that made them ends;
see [Memory](../reference/language.md#memory) and
[Sharing, copying and freeing](../concepts/overview.md#values-copies-and-sharing).

## Collections of text

```
cell i32 main() {
    trail parts = split("Celeron|Ryzen|Xeon", "|");
    push(parts, "Pentium");
    print(parts);
    repeat p in parts {
        print("${p} has ${len(p)} letters");
    }
    atlas(text: i32) price = ["Celeron": 800, "Ryzen": 2500];
    price["Xeon"] = 6000;
    print("A Ryzen costs ${price["Ryzen"]} Cr");
    print(join(parts, ", "));
}
```

```output
["Celeron", "Ryzen", "Xeon", "Pentium"]
Celeron has 7 letters
Ryzen has 5 letters
Xeon has 4 letters
Pentium has 7 letters
A Ryzen costs 2500 Cr
Celeron, Ryzen, Xeon, Pentium
```

A collection holds numbers or texts: `trail(text)`, `trail(f64)`,
`atlas(text: i32)` and so on. `parts` gets its kind from `split`, which gives a `trail(text)`.
See [What it holds](../reference/language.md#what-a-collection-holds).

## Shapes

A shape puts values that belong together under one name: a point's `x`
and `y`, or an enemy's position, health and name. Declare it next to the
cells, one field per line, with a start value if it needs one:

```
shape Enemy {
    i32 x;
    i32 y;
    i32 hp = 3;
    text name = "drone";
}

cell i32 hit(Enemy e, i32 damage) {
    e.hp -= damage;
    return e.hp;
}

cell i32 main() {
    Enemy boss = Enemy(x: 70, y: 4, name: "boss");
    hit(boss, 1);
    print("${boss.name} has ${boss.hp} hp");

    trail(Enemy) wave = [Enemy(x: 10, y: 1), Enemy(x: 20, y: 2)];
    repeat e in wave {
        e.x -= 5;
    }
    wave[1].hp = 9;
    print(wave);
}
```

```output
boss has 2 hp
[Enemy(x: 5, y: 1, hp: 3, name: "drone"), Enemy(x: 15, y: 2, hp: 9, name: "drone")]
```

`Enemy(x: 70, ...)` names the fields it sets, in any order; the others
keep their start values. Shapes behave like collections: `=` copies one,
and a cell that gets one shares it, so `hit` changes `boss`. In a
`trail(Enemy)`, `wave[1]` and the `e` of `repeat` are the elements
themselves. See [Shapes](../reference/language.md#shapes).

## Enums

An enum is a type with a few named values. It can't be mixed up with a
number, and it prints its name:

```
enum Light { RED, GREEN }

cell i32 main() {
    Light l = Light.GREEN;
    route l {
        Light.RED {
            print("stop");
        }
        Light.GREEN {
            print("go");
        }
    }
    print(l);
}
```

```output
go
GREEN
```

A `route` on an enum must handle every value (or have an `else`), so one
added later is never forgotten. See [Enums](../reference/language.md#enums).

## Menus

```
cell i32 main() {
    trail options = ["Status", "Reboot", "Exit"];
    i32 running = 1;
    chase running {
        route menu(options) {
            0 {
                print("All good");
            }
            1 {
                print("Rebooting...");
            }
            else {
                print("Bye!");
                running = 0;
            }
        }
    }
}
```

In a terminal the options are picked with the arrow keys and Enter, and
the chosen one is highlighted. Here the input is a file, so `menu` shows
numbers and reads them instead:

```input
2
1
3
```

```output
1. Status
2. Reboot
3. Exit
> Rebooting...
1. Status
2. Reboot
3. Exit
> All good
1. Status
2. Reboot
3. Exit
> Bye!
```

`menu` gives the position of the option picked (`0` for the first), or
`-1` when the user leaves with `q` or Esc, which the `else` arm also
catches. See
[Menus](../reference/builtins.md#menu).

## Text

A `text` holds characters. It works much like a string in Python: `+`
joins, `*` repeats, `[i]` and `[a:b]` pick characters, and comparisons
compare character by character.

```
cell i32 main() {
    text name = "Monorax";
    text line = "=" * len(name);
    print(name);
    print(line);
    print("${name[:4]} + ${name[4:]}");
    print(rev[name]);
    print(has(name, "rax"));
}
```

```output
Monorax
=======
Mono + rax
xaronoM
1
```

A negative index counts from the end, so `name[-1]` is `"x"`. A text never
changes: to change one, give the variable a new text, like
`name = name + "!"`. `repeat c in t` goes through the characters:

```
cell i32 count_letter(text t, text letter) {
    i32 n = 0;
    repeat c in t {
        if c == letter {
            n = n + 1;
        }
    }
    return n;
}

cell i32 main() {
    print(count_letter("banana", "a"));
}
```

```output
3
```

A cell gets its own copy of a text, so `count_letter` can't change the caller's.
Every rule is in [Working with text](../reference/language.md#text-expressions).

## Text functions

Python's string methods are functions in Monorax: `upper(t)`, `strip(t)`,
`find(t, part)`, `replace(t, old, new)`, `i32(t)` and more.

```
cell text title_case(text t) {
    text out = "";
    text before = " ";
    repeat c in t {
        if before == " " {
            out = out + upper(c);
        } else {
            out = out + c;
        }
        before = c;
    }
    return out;
}

cell i32 main() {
    print(title_case("the monorax manual"));
    text answer = "  Yes ";
    if lower(strip(answer)) == "yes" {
        print("You said yes");
    }
    text date = "2026-12-05";
    i32 year = i32(date[:4]);
    print("Next year is ${year + 1}");
    print("${replace(date, "-", "/")} has ${count(date, "-")} dashes");
}
```

```output
The Monorax Manual
You said yes
Next year is 2027
2026/12/05 has 2 dashes
```

`i32(t)` turns text into a number, like Python's `int()`; use
`isnum(t)` first when the text might not be one. All of them, and `ord`,
`chr` and `${t|asc}` for characters, are in
[Text functions](../reference/builtins.md#text-functions) and
[Characters](../reference/builtins.md#characters).

## Reading input: scan

`scan` is the opposite of `print`: it reads one line into a variable.
With a prompt, the question and the answer share a line:

```
cell i32 main() {
    text name;
    scan("Name: ", name);
    i32 age;
    chase !scan("Age: ", age) {
        print("Please type a whole number.");
    }
    print("Hello ${name}, next year you'll be ${age + 1}.");
}
```

In a terminal:

```text
Name: Ada
Age: thirty
Please type a whole number.
Age: 36
Hello Ada, next year you'll be 37.
```

`scan` gives `1` when it stored a value and `0` when it didn't, here
because `thirty` isn't a whole number. (`text name` and `i32 age` start
empty: `""` and `0`, so they need no value.) At the end of the input it gives
`0` too, so a program can read numbers until there are no more:

```
cell i32 main() {
    i32 n;
    i32 total;
    i32 count;
    chase scan(n) {
        total = total + n;
        count = count + 1;
    }
    print("${count} numbers, total ${total}");
}
```

```input
4
8
15
16
23
42
```

```output
6 numbers, total 108
```

Type the numbers and end with `Ctrl+D`, or send a file in:
`./sum < numbers.txt`. See [Reading input](../reference/builtins.md#scan).

## Files: scroll

A `scroll` is an open file. `push` adds a line at its end, and `pull`,
`has` and `repeat` read its lines from the start, the same words as for a
trail:

```
cell i32 main() {
    scroll diary = scroll("diary.txt");
    push(diary, "Monday: started Monorax");
    push(diary, "Tuesday: wrote a file");
    repeat line in diary {
        print(line);
    }
}
```

```output
Monday: started Monorax
Tuesday: wrote a file
```

Run it again and the diary has four lines: a scroll adds to the file. A
file that isn't there yet reads as empty, and is made at the first
`push`; `found("diary.txt")` tells whether it's there, and `wipe(diary)`
empties it. The lines are written to the file when the scroll's block
ends, or earlier with `save(diary)`, and also when the program stops
with an error or Ctrl-C, so no line is lost on the way. See
[Scrolls](../reference/language.md#scrolls-files).

## Using other files: fetch

`fetch` brings in the cells of another `.rax` file, like Python's
`import`. The standard library comes with Monorax; `math` is in it:

```
fetch math;

cell i32 main() {
    repeat n in [1..30] {
        if math.is_prime(n) {
            print("${n|2} is prime");
        }
    }
    print("gcd(84, 36) = ${math.gcd(84, 36)}");
}
```

```output
 2 is prime
 3 is prime
 5 is prime
 7 is prime
11 is prime
13 is prime
17 is prime
19 is prime
23 is prime
29 is prime
gcd(84, 36) = 12
```

Your own files work the same way: put `shapes.rax` next to your program and
write `fetch shapes`, then `shapes.area(2, 3)`. Its cells keep their own
names, so they never clash with yours. See [Using other files](../reference/language.md#fetch)
and the [Standard library](../reference/library.md).

## Globals and constants: Orbit and latch

A file keeps its global variables in an `Orbit` block, and a `latch`
is a value that can never change:

```
fetch math;

Orbit {
    i32 games = 0;
    trail(text) winners;
    latch i32 POINTS = 3;
}

cell i32 record(text winner) {
    games = games + 1;
    push(winners, winner);
    return games * POINTS;
}

cell i32 main() {
    record("Ada");
    record("Linus");
    print("${games} games, ${winners}, ${games * POINTS} points");
    print("pi is about ${math.PI|.2}");
}
```

```output
2 games, ["Ada", "Linus"], 6 points
pi is about 3.14
```

- `Orbit` is always written with a capital O, the only keyword that is,
  so it stands out. A file has at most one, and it holds only declarations.
- Every cell of the file uses its variables by name. Their start values
  are fixed: numbers, texts, lists and latches, not calls.
- Another file reads them with its name in front, like `math.PI`, but
  can't change them: only the file itself does.
- A latch can be declared in a cell too: `latch i32 LIMIT = 10`.

See [Orbits and latches](../reference/language.md#orbits-and-latches).

## Command-line options: Args

An `Args` block declares the options a program's user can give on the
command line. Each becomes a variable the cells use, and `--help` shows a
cheat sheet made from the block:

```
Args "count: counts to a number" {
    i32  upto    "-u, --upto"   "Where to stop"     = 3;
    flag quiet   "-q, --quiet"  "Only print the total";
}

cell i32 main() {
    i32 total = 0;
    repeat i in [1..upto] {
        total += i;
        if !quiet {
            print(i);
        }
    }
    print("total ${total}");
}
```

```output
1
2
3
total 6
```

Run as `./count --upto 5 -q`, it prints only `total 15`. A misspelled
option, like `--utpo`, prints "did you mean --upto?" and the cheat sheet,
and the program ends with exit code 2. See
[Command-line options](../reference/language.md#command-line-options-args).

## When something goes wrong

The compiler stops at the first error and says what it expected. Words from
other languages get a hint:

```
cell i32 main() {
    repeat i in [1..10] {
        if i == 3 {
            break;
        }
    }
}
```

```output
[ERROR 27 - Expected a statement (did you mean 'stop' instead?), Got break on ln 4]
```

Some errors can only happen while the program runs. They stop it with exit
code `1`, after everything printed so far:

```
cell i32 main() {
    trail t = [1, 2, 3];
    print(t[5]);
}
```

```output
[RUNTIME ERROR - index 5 is outside the trail (indexes 0 to 2) on ln 3]
```

Every error code is listed in [Error codes](../reference/errors.md#compile-errors), and the
runtime errors in [Runtime errors](../reference/errors.md#runtime-errors).
