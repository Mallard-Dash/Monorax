# calculus: integrals, limits and differential equations

Calculus on any function, numerically: integrals (also up to
infinity), arc lengths and volumes, limits, sums, the lowest and highest
point of a curve, and differential equations `y' = f(x, y)`. A function is
any cell that takes and gives an `f64`, passed by name. It fetches
[math](math.md); derivatives are in [algebra](algebra.md#functions).

Source: [`lib/calculus.rax`](../../lib/calculus.rax).

## Cheat sheet

The type before each cell is what it gives. `fetch calculus` at the top of a
file makes every cell available as `calculus.<cell>`.

```
fetch calculus;                             ## then calculus.<name>

## f is a cell f64(f64): cell f64 f(f64 x) { ... }, or math.sin ...
## integrals
f64    calculus.integral(f, f64 a, f64 b);  ## to about 10 decimals
f64    calculus.integral_inf(f, f64 a);     ## from a to infinity
f64    calculus.trapezoid(f, a, b, i32 n);  calculus.midpoint(f, a, b, i32 n);
f64    calculus.average(f, f64 a, f64 b);   ## the mean value
f64    calculus.arc_length(f, f64 a, f64 b);
f64    calculus.volume(f, f64 a, f64 b);    ## turned around the x axis
f64    calculus.centroid(f, f64 a, f64 b);

## limits and sums
f64    calculus.limit(f, f64 x);            ## limit(sin(x)/x, 0) is 1
f64    calculus.left(f, f64 x);   calculus.right(f, f64 x);
f64    calculus.at_infinity(f);
f64    calculus.sum(f, i32 from, i32 to);   calculus.product(f, i32 from, i32 to);

## extremes
math.Point  calculus.minimum(f, f64 a, f64 b);
math.Point  calculus.maximum(f, f64 a, f64 b);

## differential equations y' = f(x, y): f is a cell f64(f64, f64)
f64    calculus.ode(f, f64 x0, f64 y0, f64 x1, i32 steps);   ## y(x1), RK4
f64    calculus.euler(f, f64 x0, f64 y0, f64 x1, i32 steps);
trail(math.Point)  calculus.ode_path(f, x0, y0, x1, steps); ## the curve
```

## Reference

A function is a cell that takes an `f64` and gives an `f64`
(`cell f64(f64)`), passed by name: your own cell, or `math.sin`,
`math.exp` ... A differential equation `y' = f(x, y)` is a
`cell f64(f64, f64)`.

```
fetch calculus;
fetch math;

cell f64 bell(f64 x) {
    return math.exp(-x * x);
}

cell f64 grow(f64 x, f64 y) {
    return y;
}

cell i32 main() {
    print("${calculus.integral(math.sin, 0.0, math.PI)|.6}");
    print("${calculus.integral_inf(bell, 0.0) * 2.0|.6}");
    math.Point low = calculus.minimum(math.cos, 0.0, 6.0);
    print("${low.x|.6}");
    print("${calculus.ode(grow, 0.0, 1.0, 1.0, 100)|.6}");
}
```

```output
2.000000
1.772454
3.141593
2.718282
```

| Cell | Gives |
|---|---|
| `calculus.integral(f, a, b)` | the integral from `a` to `b`, to about 10 decimals (adaptive Simpson); for `b < a`, minus the integral from `b` to `a` |
| `calculus.integral_inf(f, a)` | the integral from `a` to infinity, for an `f` that goes to 0 fast enough |
| `calculus.trapezoid(f, a, b, n)` `calculus.midpoint(f, a, b, n)` | the integral with the trapezoid or midpoint rule on `n` strips (to compare with `integral`) |
| `calculus.average(f, a, b)` | the mean value of `f` from `a` to `b` |
| `calculus.arc_length(f, a, b)` | the length of the curve `y = f(x)` |
| `calculus.volume(f, a, b)` | the volume when the curve turns around the x axis |
| `calculus.centroid(f, a, b)` | the x of the centre of mass of the area under `f` |
| `calculus.limit(f, x)` | the limit at `x` (the mean of `left` and `right`): `limit(sin(x)/x, 0)` is 1 |
| `calculus.left(f, x)` `calculus.right(f, x)` | the limit from below and from above |
| `calculus.at_infinity(f)` | the limit as `x` grows without end |
| `calculus.sum(f, from, to)` `calculus.product(f, from, to)` | `f(from) + ... + f(to)` and `f(from) * ... * f(to)`, for whole numbers |
| `calculus.minimum(f, a, b)` `calculus.maximum(f, a, b)` | the lowest or highest point between `a` and `b`, a `math.Point` (a scan, then golden-section search) |
| `calculus.ode(f, x0, y0, x1, steps)` | `y(x1)` for `y' = f(x, y)` with `y(x0) = y0` (Runge-Kutta RK4) |
| `calculus.euler(f, x0, y0, x1, steps)` | the same with Euler's method (less exact) |
| `calculus.ode_path(f, x0, y0, x1, steps)` | the solution curve, a `trail(math.Point)`, ready for `plot.line` |

The derivatives of a function are in algebra:
[`algebra.slope` and `algebra.bend`](algebra.md#functions).
