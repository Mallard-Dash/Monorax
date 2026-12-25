# Use and write libraries

A library is an ordinary `.rax` file whose cells other files use with
`fetch`. This guide shows how to use one, how to split a program into
files, and how to write a library of your own.

## Use a library

Put `fetch` lines at the top of the file, before the first cell, and call
the library's cells with its name in front:

```
fetch math;

cell i32 main() {
    print(math.gcd(12, 18));
    print(math.is_prime(97));
}
```

```output
6
1
```

`fetch math` looks for `math.rax` in two places, in this order:

1. the folder of the file that has the `fetch` line;
2. the **standard library**, the repository's `lib/` folder.

The standard library's files are listed in
[Standard library](../reference/library.md).

## Split a program into files

Any file next to your program can be fetched the same way. With these two
files in one folder:

```text
store/
├── store.rax      the program: has main
└── prices.rax     a library: fetched as prices
```

`prices.rax`:

```text
## prices: what the parts cost.

cell i32 of(text part) {
    atlas(text: i32) price = ["Celeron": 800, "Ryzen": 2500]
    return price[part]
}

cell text label(text part) {
    return "${part}: ${of(part)} Cr"
}
```

`store.rax`:

```text
fetch prices

cell i32 main() {
    print(prices.label("Ryzen"))       ## Ryzen: 2500 Cr
}
```

Inside `prices.rax`, its own cells are called without a prefix (`of(part)`);
from outside, with one (`prices.of("Ryzen")`).

## The rules

- **Names stay apart.** `prices.of` and a cell `of` of your own are two
  different cells, so files never clash.
- **Only what you fetch.** A file sees the files it fetched itself, not
  the ones those fetched. If `store.rax` uses `units.x()`, it needs its own
  `fetch units`, even when `prices.rax` fetches it too. Each file is
  compiled once, however many files fetch it.
- **Cells, and its orbit to read.** A library gives its cells, and the
  variables and latches of its [`Orbit`](../reference/language.md#orbits-and-latches)
  to read: `math.PI`. Only the library changes its own orbit variables
  (`ERROR 31` elsewhere), so it can keep state, like a counter or a
  random seed, that no other file can break. A name the library has
  neither as a cell nor in its orbit is `ERROR 30`.
- **No `main` needed.** A library has no `main`; if it has one, it is an
  ordinary cell there.
- **Texts are copied, collections shared**, exactly as for your own cells.

## Write a library

1. Write the cells in a `.rax` file, with a comment at the top saying what
   it is and how to use it, like
   [`lib/math.rax`](../../lib/math.rax).
2. Check it on its own: `build/parser prices.rax` checks a file without
   requiring a `main`, and prints its syntax tree.
3. Use it from a small program, and for a library in `lib/`, add a page
   in `docs/libraries/`, listed on the
   [Standard library](../reference/library.md) page.

A library can also wrap C functions in friendlier cells: see
[Call C functions](c-functions.md).

## When something is wrong

An error in a fetched file names the file:

```text
[ERROR 28 - Expected an int (this gives a text), Got "a" on ln 3 in prices.rax]
```

A file that can't be found, a `fetch` after the first cell, or using a
file that wasn't fetched is `ERROR 30`, with a hint.
