# Standard library

The standard library is the `lib/` folder of the Monorax repository: files
written in Monorax that any program can [fetch](language.md#fetch).
The compiler finds it next to its own folder (`build/` → `lib/`), so
there is nothing to install.

To add a library, put a `.mx` file in `lib/` and describe it on this
page.

## math

Whole-number math, in the spirit of Python's `math` module. Source:
[`lib/math.mx`](../../lib/math.mx).

```
fetch math

cell num main() {
    print(math.gcd(12, 18))
    print(math.is_prime(97))
}
```

```output
6
1
```

| Cell | Gives | Example |
|---|---|---|
| `math.abs(n)` | the distance of `n` from 0 | `math.abs(-5)` is `5` |
| `math.min(a, b)` | the smaller one | `math.min(3, 9)` is `3` |
| `math.max(a, b)` | the bigger one | `math.max(3, 9)` is `9` |
| `math.clamp(n, low, high)` | `n` moved into the range `low` to `high` | `math.clamp(15, 0, 10)` is `10` |
| `math.sign(n)` | `-1`, `0` or `1` | `math.sign(-8)` is `-1` |
| `math.gcd(a, b)` | the greatest common divisor | `math.gcd(12, 18)` is `6` |
| `math.lcm(a, b)` | the least common multiple (`0` if `a` or `b` is `0`) | `math.lcm(4, 6)` is `12` |
| `math.sqrt(n)` | the square root, rounded down; `-1` for a negative `n` | `math.sqrt(17)` is `4` |
| `math.is_prime(n)` | `1` if `n` is a prime number, else `0` | `math.is_prime(97)` is `1` |
| `math.factorial(n)` | `1 * 2 * ... * n` (`0` for a negative `n`) | `math.factorial(5)` is `120` |

Two [latches](language.md#orbits-and-latches) (constants), both `dec`s:

| Latch | Value |
|---|---|
| `math.PI` | `3.141592653589793` |
| `math.E` | `2.718281828459045` |

Every value is a `num`, so results wrap around when they don't fit in 32
bits: `math.factorial(13)` and higher are wrong, and `math.abs` of
`-2147483648` stays negative.

## color

Colored and styled text in the terminal, with ANSI escape codes. Source:
[`lib/color.mx`](../../lib/color.mx).

```
fetch color

cell num main() {
    print(color.red("Wrong password!"))
    print("DATABASE-CONNECTION [${color.green("OK")}]")
    print(color.bold(color.cyan("***Welcome to the computer store***")))
}
```

Each cell gives the text back with a code in front that turns a color or
style on, and a code after it that turns everything off again (like
colorama with `autoreset`). So a color never spills into the rest of the
line, and colored pieces can be joined with `+` or put in `${...}`.

| Cell | Gives |
|---|---|
| `color.black(t)` `color.red(t)` `color.green(t)` `color.yellow(t)` `color.blue(t)` `color.magenta(t)` `color.cyan(t)` `color.white(t)` | `t` in one of the 8 basic colors |
| `color.gray(t)` | `t` in dark gray |
| `color.bold(t)` `color.dim(t)` `color.italic(t)` `color.underline(t)` | `t` in that style (`dim` and `italic` aren't shown by every terminal) |
| `color.invert(t)` | text and background colors swapped, to highlight a line |
| `color.fg(n, t)` | `t` in color `n` of the 256-color palette (0-255) |
| `color.bg(n, t)` | `t` on a background of color `n` |
| `color.rgb(red, green, blue)` | the palette number for red, green and blue, each 0-5: `color.fg(color.rgb(5, 2, 0), "orange")` |
| `color.paint(codes, t)` | `t` with any SGR codes, like `"1;31"` (bold red) |

Styles can be wrapped: `color.bold(color.red("x"))`. A colored piece
inside another colored text ends the outer color where it ends, since its
closing code turns everything off.

The codes are plain characters in the text: a terminal shows them as
colors, but a file or a pipe gets them as they are, and `len` counts
them. They start with the ESC character, written `\e` in text (see
[Escapes](language.md#text-literals)).

## Planned

- **random**: random numbers, from a formula such as xorshift. Its state
  can live in the library's [`Orbit`](language.md#orbits-and-latches);
  the seed can come from the clock, through C's `time` (see
  [Call C functions](../tasks/c-functions.md)).

