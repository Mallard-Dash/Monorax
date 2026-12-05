# Standard library

The standard library is the `lib/` folder of the Monorax repository: files
written in Monorax that any program can [fetch](language.md#using-other-files-fetch).
The compiler finds it next to its own folder (`build/` → `lib/`), so
there is nothing to install.

To add a library, put a `.mx` file in `lib/` and describe it on this
page.

## math

Whole-number math, in the spirit of Python's `math` module. Source:
[`lib/math.mx`](../lib/math.mx).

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

Every value is a `num`, so results wrap around when they don't fit in 32
bits: `math.factorial(13)` and higher are wrong, and `math.abs` of
`-2147483648` stays negative.

## Planned

- **random**: random numbers. It needs a place to keep its state between
  calls (global variables) and a seed that differs between runs, such as
  the clock; neither exists yet.
- **color**: colored text in the terminal, with ANSI escape codes. It
  needs an escape for the ESC character in text (like `\e`).
