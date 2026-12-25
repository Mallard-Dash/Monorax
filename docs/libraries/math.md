# math: numbers and trigonometry

Everyday math, in the spirit of Python's `math` module: whole-number
helpers (`gcd`, `is_prime`, `factorial` ...), the C math library for
decimals (`sin`, `log`, `exp`, `floor` ...), the constants `PI`, `TAU` and
`E`, and second-degree equations. Most other math libraries fetch it, and
its `math.Point` and `math.Roots` shapes appear in their answers.

Source: [`lib/math.rax`](../../lib/math.rax).

## Cheat sheet

The type before each cell is what it gives. `fetch math` at the top of a
file makes every cell available as `math.<cell>`.

```
fetch math;                                 ## then math.<name>

## constants (f64)
math.PI;   math.TAU;   math.E;

## whole numbers: take and give int
i32    math.abs(i32 n);                     ## abs(-5) is 5
i32    math.min(i32 a, i32 b);   math.max(i32 a, i32 b);
i32    math.clamp(i32 n, i32 low, i32 high); ## clamp(15, 0, 10) is 10
i32    math.sign(i32 n);                    ## -1, 0 or 1
i32    math.gcd(i32 a, i32 b);   math.lcm(i32 a, i32 b);
i32    math.sqrt(i32 n);                    ## rounded down: sqrt(17) is 4
i32    math.is_prime(i32 n);                ## 1 or 0
i32    math.factorial(i32 n);               ## up to factorial(12)

## decimals: take and give float (angles in radians)
f64    math.sin(x); math.cos(x); math.tan(x); math.asin(x); math.acos(x); math.atan(x);
f64    math.atan2(f64 y, f64 x);            ## the angle of the point (x, y)
f64    math.sinh(x); math.cosh(x); math.tanh(x);
f64    math.exp(x); math.log(x); math.log10(x); math.log2(x); math.pow(x, y);
f64    math.root(x); math.cbrt(x); math.hypot(x, y);
f64    math.floor(x); math.ceil(x); math.round(x); math.trunc(x);
f64    math.absd(x); math.mind(a, b); math.maxd(a, b); math.clampd(x, low, high);
f64    math.rad(f64 degrees);   math.deg(f64 radians);

## second degree
math.Roots  math.pq(f64 p, f64 q);          ## x^2 + px + q = 0
math.Roots  math.quad(f64 a, f64 b, f64 c); ## ax^2 + bx + c = 0
f64         math.discriminant(f64 a, f64 b, f64 c);
math.Point  math.vertex(f64 a, f64 b, f64 c);

## shapes
math.Roots  count (0, 1 or 2), x1, x2;      ## r.count, r.x1
math.Point  x, y;
```

## Reference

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

Three [latches](../reference/language.md#orbits-and-latches) (constants), all `f64`s:

| Latch | Value |
|---|---|
| `math.PI` | `3.141592653589793` |
| `math.TAU` | `6.283185307179586` (`2 * PI`, a full turn) |
| `math.E` | `2.718281828459045` |

The cells above take and give `i32`s, so a result that doesn't fit in 32
bits stops the program with a runtime error: `math.factorial(13)` and
higher, and `math.abs` of `-2147483648` (see
[Overflow](../reference/language.md#overflow)).

### Decimals and trigonometry

These take and give `f64`s. Angles are in radians; `math.rad` and
`math.deg` convert.

```
fetch math;

cell i32 main() {
    print("${math.sin(math.rad(30.0))|.4}");
    print(math.deg(math.atan2(1.0, 1.0)));
    print("${math.root(2.0)} ${math.floor(-2.5)} ${math.log(math.E)}");
}
```

```output
0.5000
45.0
1.4142135623730951 -3.0 1.0
```

| Cell | Gives |
|---|---|
| `math.sin(x)` `math.cos(x)` `math.tan(x)` | sine, cosine, tangent of `x` radians |
| `math.asin(x)` `math.acos(x)` `math.atan(x)` | the angle (in radians) of a sine, cosine, tangent |
| `math.atan2(y, x)` | the angle of the point `(x, y)`, from `-PI` to `PI` |
| `math.sinh(x)` `math.cosh(x)` `math.tanh(x)` | the hyperbolic functions |
| `math.exp(x)` | `e` to the power `x` |
| `math.log(x)` `math.log10(x)` `math.log2(x)` | the natural logarithm (ln), base 10, base 2 |
| `math.pow(x, y)` | `x` to the power `y` (the same as `x ** y`) |
| `math.root(x)` `math.cbrt(x)` | the square root (`-1.0` for a negative `x`), the cube root |
| `math.hypot(x, y)` | the length of `(x, y)`: `math.hypot(3.0, 4.0)` is `5.0` |
| `math.floor(x)` `math.ceil(x)` `math.round(x)` `math.trunc(x)` | rounded down, up, to the nearest (halves away from 0), toward 0 |
| `math.absd(x)` `math.mind(a, b)` `math.maxd(a, b)` `math.clampd(x, low, high)` | `abs`, `min`, `max` and `clamp` for floats |
| `math.rad(degrees)` `math.deg(radians)` | degrees to radians and back |

The ones from `sin` to `trunc` (but `root`) are the C math library's
functions, declared as [extern cells](../reference/language.md#extern-cell); like any
cell, they can be passed as a [value](../reference/language.md#cells-as-values):
`algebra.slope(math.sin, 0.0)`. Outside their range they give C's answer:
`math.log(0.0)` is `-inf`, `math.asin(2.0)` is `nan`.

### Second degree

`math.pq(p, q)` solves `x^2 + px + q = 0` with the pq-formula,
`math.quad(a, b, c)` solves `ax^2 + bx + c = 0`. Both give a `math.Roots`:
how many solutions there are (`count`, 0 to 2), and them (`x1 <= x2`;
unused ones are `0.0`).

```
fetch math;

cell i32 main() {
    math.Roots r = math.pq(-5.0, 6.0);
    print("${r.count}: ${r.x1} and ${r.x2}");
    print(math.quad(1.0, 2.0, 5.0));
    print(math.vertex(1.0, -4.0, 3.0));
}
```

```output
2: 2.0 and 3.0
Roots(count: 0, x1: 0.0, x2: 0.0)
Point(x: 2.0, y: -1.0)
```

| Cell | Gives |
|---|---|
| `math.pq(p, q)` | the solutions of `x^2 + px + q = 0`: `x = -p/2 ± root((p/2)^2 - q)` |
| `math.quad(a, b, c)` | the solutions of `ax^2 + bx + c = 0`; with `a = 0`, of `bx + c = 0` |
| `math.discriminant(a, b, c)` | `b^2 - 4ac`: above 0 for two solutions, 0 for one, below 0 for none |
| `math.vertex(a, b, c)` | the turning point of `y = ax^2 + bx + c`, a `math.Point` (`x`, `y`) |
