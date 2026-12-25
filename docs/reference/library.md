# Standard library

The standard library is the `lib/` folder of the Monorax repository: files
written in Monorax that any program can [fetch](language.md#fetch).
The compiler finds it next to its own folder (`build/` → `lib/`), so
there is nothing to install.

To add a library, put a `.rax` file in `lib/`, give it a page in
`docs/libraries/` (a short description, a cheat sheet, the reference)
and add it to the table below.

Each library has a page of its own, with a short description, a cheat
sheet of every cell and the full reference:

| Library | What it is for | Use it with |
|---|---|---|
| [math](../libraries/math.md) | Numbers and trigonometry | `fetch math` |
| [algebra](../libraries/algebra.md) | Polynomials and functions | `fetch algebra` |
| [calculus](../libraries/calculus.md) | Integrals, limits and differential equations | `fetch calculus` |
| [linalg](../libraries/linalg.md) | Matrices and vectors | `fetch linalg` |
| [complex](../libraries/complex.md) | Complex numbers | `fetch complex` |
| [stats](../libraries/stats.md) | Statistics and random numbers | `fetch stats` |
| [plot](../libraries/plot.md) | Graphs in the terminal and in a window | `fetch plot` |
| [keys](../libraries/keys.md) | Keyboard input for games: single key presses | `fetch keys` |
| [color](../libraries/color.md) | Colored text in the terminal | `fetch color` |

```
fetch math;

cell i32 main() {
    print(math.gcd(12, 18));
}
```

```output
6
```

After `fetch math`, the program can use every cell of the library with
the library's name in front: `math.gcd(12, 18)`. How `fetch` finds a
file, and how to write a library of your own, is in
[Use and write libraries](../tasks/libraries.md).

## Planned

- **random**: a library of its own, from a formula such as xorshift, with
  its state in the library's [`Orbit`](language.md#orbits-and-latches)
  (today [stats](../libraries/stats.md) has random numbers, from C's `drand48`).
- **plot**: a window of its own (SDL or Tk) instead of a web page, once
  Monorax can call C with pointers and structs.
