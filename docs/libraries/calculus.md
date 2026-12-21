# calculus: integrals, limits and differential equations

Calculus on any function, numerically: integrals (also up to
infinity), arc lengths and volumes, limits, sums, the lowest and highest
point of a curve, and differential equations `y' = f(x, y)`. A function is
any cell that takes and gives a `dec`, passed by name. It fetches
[math](math.md); derivatives are in [algebra](algebra.md#functions).

Source: [`lib/calculus.mx`](../../lib/calculus.mx).

## Cheat sheet

The type before each cell is what it gives. `fetch calculus` at the top of a
file makes every cell available as `calculus.<cell>`.

```
fetch calculus;                             ## then calculus.<name>

## f is a cell dec(dec): cell dec f(dec x) { ... }, or math.sin ...
## integrals
dec    calculus.integral(f, dec a, dec b);  ## to about 10 decimals
dec    calculus.integral_inf(f, dec a);     ## from a to infinity
dec    calculus.trapezoid(f, a, b, num n);  calculus.midpoint(f, a, b, num n);
dec    calculus.average(f, dec a, dec b);   ## the mean value
dec    calculus.arc_length(f, dec a, dec b);
dec    calculus.volume(f, dec a, dec b);    ## turned around the x axis
dec    calculus.centroid(f, dec a, dec b);

## limits and sums
dec    calculus.limit(f, dec x);            ## limit(sin(x)/x, 0) is 1
dec    calculus.left(f, dec x);   calculus.right(f, dec x);
dec    calculus.at_infinity(f);
dec    calculus.sum(f, num from, num to);   calculus.product(f, num from, num to);

## extremes
math.Point  calculus.minimum(f, dec a, dec b);
math.Point  calculus.maximum(f, dec a, dec b);

## differential equations y' = f(x, y): f is a cell dec(dec, dec)
dec    calculus.ode(f, dec x0, dec y0, dec x1, num steps);   ## y(x1), RK4
dec    calculus.euler(f, dec x0, dec y0, dec x1, num steps);
trail(math.Point)  calculus.ode_path(f, x0, y0, x1, steps); ## the curve
```

## Reference

A function is a cell that takes a `dec` and gives a `dec`
(`cell dec(dec)`), passed by name: your own cell, or `math.sin`,
`math.exp` ... A differential equation `y' = f(x, y)` is a
`cell dec(dec, dec)`.

```
fetch calculus;
fetch math;

cell dec bell(dec x) {
    return math.exp(-x * x);
}

cell dec grow(dec x, dec y) {
    return y;
}

cell num main() {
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
