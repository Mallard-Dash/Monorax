# stats: statistics and random numbers

Statistics for data: averages, spread, quantiles, correlation and
linear regression; the normal, binomial and Poisson distributions; and
random numbers. Data is a [linalg](linalg.md) vector, written as text
(`linalg.vec("2 4 4 5")`) or made from a trail of whole numbers
(`stats.from([3, 1, 2])`). It fetches [math](math.md) and linalg.

Source: [`lib/stats.mx`](../../lib/stats.mx).

## Cheat sheet

The type before each cell is what it gives. `fetch stats` at the top of a
file makes every cell available as `stats.<cell>`.

```
fetch stats;                                ## then stats.<name>
fetch linalg;                               ## for linalg.vec("...")

## data (d) is a linalg.Matrix with one column
Matrix stats.from(trail t);                 ## from([3, 1, 2])
dec    stats.total(d); stats.mean(d); stats.median(d);
dec    stats.lowest(d); stats.highest(d);
Matrix stats.sorted(d);                     ## smallest first
dec    stats.quantile(d, dec p);            ## p = 0.25: lower quartile
dec    stats.variance(d);  stats.stdev(d);  ## sample (n - 1)
dec    stats.pvariance(d)  stats.pstdev(d); ## population (n)
dec    stats.zscore(d, dec x);

## two sets of data
dec    stats.covariance(xs, ys);   stats.correlation(xs, ys);
Line   stats.regression(xs, ys);            ## y = .k x + .m, and .r2

## distributions
dec    stats.choose(num n, num k);          ## choose(5, 2) is 10.0
dec    stats.normal_pdf(dec x, dec mu, dec sigma);
dec    stats.normal_cdf(dec x, dec mu, dec sigma);
dec    stats.binomial(num n, num k, dec p);
dec    stats.poisson(num k, dec lambda);
dec    stats.log_gamma(dec x);

## random numbers
num    stats.seed(num(64) s);   stats.seed_time();
dec    stats.random();                      ## 0.0 up to 1.0
num    stats.between(num low, num high);    ## both ends included
dec    stats.gauss(dec mu, dec sigma);
Matrix stats.sample(num n, dec mu, dec sigma);
```

## Reference

```
fetch stats;
fetch linalg;

cell num main() {
    linalg.Matrix data = linalg.vec("2 4 4 4 5 5 7 9");
    print("${stats.mean(data)} ${stats.median(data)} ${stats.pstdev(data)}");
    linalg.Matrix xs = stats.from([1, 2, 3, 4, 5]);
    stats.Line l = stats.regression(xs, linalg.vec("2.1 3.9 6.2 8.0 9.9"));
    print("y = ${l.k|.2}x + ${l.m|.2}, r2 ${l.r2|.3}");
    print("${stats.normal_cdf(1.96, 0.0, 1.0)|.3}");
}
```

```output
5.0 4.5 2.0
y = 1.97x + 0.11, r2 0.998
0.975
```

Data is a [linalg](linalg.md) vector: `linalg.vec("1 2 3")`, or
`stats.from(t)` for a trail of nums. Too little data stops the program
with `[RUNTIME ERROR - stats.<cell>: ...]`.

| Cell | Gives |
|---|---|
| `stats.from(t)` | a trail of nums as data |
| `stats.total(d)` `stats.mean(d)` `stats.median(d)` | sum, mean, middle value |
| `stats.lowest(d)` `stats.highest(d)` `stats.sorted(d)` | smallest, biggest; the data smallest first |
| `stats.quantile(d, p)` | the value below which the fraction `p` lies (0.25: the lower quartile) |
| `stats.variance(d)` `stats.stdev(d)` | sample variance and standard deviation (divide by n - 1) |
| `stats.pvariance(d)` `stats.pstdev(d)` | population variance and standard deviation (divide by n) |
| `stats.zscore(d, x)` | how many standard deviations `x` is from the mean |
| `stats.covariance(xs, ys)` `stats.correlation(xs, ys)` | sample covariance; Pearson's correlation (-1 to 1) |
| `stats.regression(xs, ys)` | the least-squares line, a `stats.Line` (`k`, `m`, `r2`): `y = kx + m` |
| `stats.choose(n, k)` | how many ways to choose `k` of `n` |
| `stats.normal_pdf(x, mu, sigma)` `stats.normal_cdf(x, mu, sigma)` | the normal distribution: density, and the chance of a value at most `x` |
| `stats.binomial(n, k, p)` `stats.poisson(k, lambda)` | the chance of exactly `k` |
| `stats.log_gamma(x)` | `ln(Γ(x))`: `ln((n-1)!)` for a whole `n` |
| `stats.seed(s)` `stats.seed_time()` | start the random numbers from a seed (the same every run) or from the clock |
| `stats.random()` `stats.between(low, high)` | a random `dec` from 0.0 up to 1.0; a random whole number, both ends included |
| `stats.gauss(mu, sigma)` `stats.sample(n, mu, sigma)` | one number, or `n` as data, from the normal distribution |

The random numbers come from C's `drand48`: without a seed every run gets
the same ones.
