# plot: graphs in the terminal and in a window

Draw graphs of functions and data. In the terminal a graph is drawn
with braille characters, in color; it can also be opened in a browser
window (with the values under the mouse) or saved as an SVG image. Make a
`Plot`, add functions and points to it, then draw it. It fetches
[math](math.md).

Source: [`lib/plot.mx`](../../lib/plot.mx).

## Cheat sheet

The type before each cell is what it gives. `fetch plot` at the top of a
file makes every cell available as `plot.<cell>`.

```
fetch plot;                                 ## then plot.<name>

## the quickest way
i32    plot.graph(f, f64 a, f64 b);         ## draw f from a to b now

## making a plot (f is a cell f64(f64), points a trail(math.Point))
Plot   plot.new(text title, f64 x_min, f64 x_max); ## x_min = x_max: fit
i32    plot.add(Plot p, f, text name);      ## a function
i32    plot.line(Plot p, points, text name); ## points joined by a line
i32    plot.dots(Plot p, points, text name); ## points as dots (scatter)
i32    plot.y_range(Plot p, f64 low, f64 high); ## else it fits the data
i32    plot.size(Plot p, i32 width, i32 height); ## terminal characters

## showing it
i32    plot.draw(Plot p);                   ## in the terminal
i32    plot.window(Plot p);                 ## in a browser window
i32    plot.svg(Plot p, text path);         ## as an image file
text   plot.picture(Plot p, flag colors);   plot.svg_text(p);   plot.page(p);

## a point
math.Point(x: 1.0, y: 2.0);
```

## Reference

A graph is made in three steps:

1. **Make a plot** with `plot.new(title, x_min, x_max)`: an empty graph
   for x from `x_min` to `x_max`.
2. **Add what to draw**: functions with `plot.add`, and data with
   `plot.line` (points joined by a line) or `plot.dots` (points on
   their own). A plot can hold any mix of them; each gets its own color
   and a line in the legend.
3. **Show it**: `plot.draw` prints it in the terminal, `plot.svg` saves
   an image, `plot.window` opens it in the browser.

`Plot` is a [shape](../reference/language.md#shapes) from another file,
so a variable that holds one is written `plot.Plot p`. The cells that
change a plot (`add`, `line`, `size` ...) share it and give `0`.

### The quickest graph

`plot.graph(f, a, b)` draws one function from `a` to `b` at once, at the
standard size (64 x 16 characters), without a title or a legend:

```text
fetch plot
fetch math

cell i32 main() {
    plot.graph(math.sin, -math.PI, math.PI)
}
```

### Functions

`plot.add(p, f, name)` adds a function. `f` is any cell that takes one
`f64` and gives an `f64` (its type is `cell f64(f64)`, see
[Cells as values](../reference/language.md#cells-as-values)): a cell of
[math](math.md) like `math.sin`, or one of your own. Write its name
without `( )`:

```
fetch plot;

cell f64 parabola(f64 x) {
    return x * x - 2.0;
}

cell i32 main() {
    plot.Plot p = plot.new("A parabola", -2.0, 2.0);
    plot.size(p, 32, 7);
    plot.add(p, parabola, "x*x - 2");
    plot.draw(p);
}
```

```output
                 A parabola
 2.2 ┤⢦               ⡇              ⡴
     │⠈⠳⡄             ⡇            ⢠⠞⠁
     │  ⠙⢦            ⡇           ⡴⠋
   0 ┤⠤⠤⠤⠬⠷⣤⠤⠤⠤⠤⠤⠤⠤⠤⠤⠤⡧⠤⠤⠤⠤⠤⠤⠤⠤⠤⣤⠾⠥⠤⠤⠤
     │     ⠈⠳⣄⡀       ⡇      ⢀⣠⠞⠁
     │        ⠙⠦⣄⡀    ⡇   ⢀⣠⠴⠋
-2.2 ┤           ⠉⠓⠒⠦⠤⡧⠴⠒⠚⠉
     └────────────────────────────────
     -2              0               2
      ━━ x*x - 2
```

- The function is **worked out when it is added**, at 801 points from
  `x_min` to `x_max`. Changing the x range later doesn't sample it again,
  so set the range in `plot.new` first.
- Points where the function gives no number (like `math.log` of a
  negative number, or a division by zero in a float) are left out, and the
  line has a gap there.
- `name` is the function's line in the legend; `""` leaves it out of the
  legend.

A function of your own must take and give `f64`s. A cell
`i32 f(i32 x)` is `ERROR 28`, and `plot.add(p, x * x, "")` doesn't work
either (there are no expressions as values): write a cell. A function
that needs more than `x`, like `k * x * x` for several values of `k`, can
read the rest from an [Orbit](../reference/language.md#orbits-and-latches)
variable. Because each function is sampled when it is added, changing the
variable between `add`s gives one curve for each value:

```
fetch plot;

Orbit {
    f64 k = 1.0;
}

cell f64 curve(f64 x) {
    return k * x * x;
}

cell i32 main() {
    plot.Plot p = plot.new("k x^2 for k = 1, 2, 3", -1.0, 1.0);
    plot.size(p, 32, 7);
    repeat i in 1->3 {
        k = f64(i);
        plot.add(p, curve, "k=${i}");
    }
    plot.draw(p);
}
```

```output
            k x^2 for k = 1, 2, 3
 3.15 ┤⢦               ⡇              ⡴
      │⠈⠳⡄             ⡇            ⢠⠞⠁
      │⢦⡀⠙⢦            ⡇           ⡴⠋⢀⡴
 1.44 ┤ ⠙⢦⣈⠳⣄          ⡇         ⣠⠞⣁⡴⠋
      │⠤⣄⡀⠈⠳⢌⡳⣄⡀       ⡇      ⢀⣠⢞⡡⠞⠁⢀⣠⠤
      │  ⠉⠓⠲⠤⣍⣳⢽⣦⣄⡀    ⡇   ⢀⣠⣴⡯⣞⣩⠤⠖⠚⠉
-0.15 ┤⠤⠤⠤⠤⠤⠤⠤⠬⠭⠽⠿⠿⠷⠶⠦⠤⡧⠴⠶⠾⠿⠿⠯⠭⠥⠤⠤⠤⠤⠤⠤⠤
      └────────────────────────────────
      -1              0               1
       ━━ k=1   ━━ k=2   ━━ k=3
```

### Data: line and dots

Data is a `trail(math.Point)`: points with an `x` and a `y`, both `f64`s
(so it needs `fetch math` too). Make the points from your own numbers with
`f64(...)`, since a trail of ints can't go to `plot.line` directly:

```
fetch plot;
fetch math;

cell i32 main() {
    trail temps = [-2, 0, 4, 9, 14, 18, 20, 19, 15, 9, 4, 0];
    trail(math.Point) points;
    repeat i in 0->len(temps) - 1 {
        push(points, math.Point(x: f64(i + 1), y: f64(temps[i])));
    }
    plot.Plot p = plot.new("Temperature by month", 1.0, 12.0);
    plot.size(p, 36, 8);
    plot.line(p, points, "degrees C");
    plot.draw(p);
}
```

```output
              Temperature by month
21.1 ┤                 ⣀⡠⠔⠤⠤⣀⡀
     │              ⢀⠖⠉      ⠈⠢⢄
     │            ⡠⠊⠁           ⠣⡀
     │          ⡠⠊               ⠈⢆
     │        ⡠⠋                   ⠉⠢⡀
     │     ⢀⡠⠊                       ⠈⢢⡀
   0 ┤⣀⣀⣀⣠⣔⣁⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣈⣢⣄
-3.1 ┤⠔⠊⠉
     └────────────────────────────────────
     1                6.5               12
      ━━ degrees C
```

`plot.line` joins the points in the order they are in the trail (sort
them by x first if they aren't). `plot.dots` draws each point on its own,
for a scatter plot; here with a trend line on top, made from two points:

```
fetch plot;
fetch math;

cell i32 main() {
    trail hours = [1, 2, 2, 3, 4, 5, 6, 7];
    trail score = [52, 58, 55, 63, 66, 74, 73, 82];
    trail(math.Point) seen;
    repeat i in 0->len(hours) - 1 {
        push(seen, math.Point(x: f64(hours[i]), y: f64(score[i])));
    }
    trail(math.Point) trend = [math.Point(x: 1.0, y: 52.0), math.Point(x: 7.0, y: 81.0)];
    plot.Plot p = plot.new("Score by hours of study", 0.0, 8.0);
    plot.size(p, 36, 9);
    plot.y_range(p, 20.0, 90.0);
    plot.dots(p, seen, "students");
    plot.line(p, trend, "trend");
    plot.draw(p);
}
```

```output
          Score by hours of study
90 ┤⡇
   │⡇                        ⢀⣀⡠⠤⠔⠒⠛
   │⡇                 ⣀⣀⠤⠤⠛⠒⠉⠁⠰⠆
   │⡇          ⢀⣀⢤⡤⠒⠒⠉⠛
54 ┤⡇   ⢀⡠⠤⠔⠒⣿⠉⠁
   │⡇   ⠈⠁
   │⡇
   │⡇
20 ┤⡇
   └────────────────────────────────────
   0                 4                 8
    •• students   ━━ trend
```

A trail of points can also be written out: `[math.Point(x: 1.0, y:
52.0), math.Point(x: 7.0, y: 81.0)]`.

### Ranges

- **x**: `plot.new(title, x_min, x_max)` sets it. With `x_min` equal to
  `x_max` (`plot.new("", 0.0, 0.0)`) it is fitted to the points, plus 5%
  on each side, so the labels may not be round numbers (`0.45 ... 12.55`
  for months 1 to 12): give the range yourself for round labels. A
  function added to a plot without an x range is drawn from -10 to 10.
- **y**: fitted to everything drawn inside the x range, plus 5% above and
  below. `plot.y_range(p, low, high)` fixes it instead: use it to start a
  graph at 0, to compare graphs on the same scale, or for a function that
  shoots off to infinity, like `tan`. A line that jumps from above the
  graph to below it is drawn as a gap, not as a line straight down:

```
fetch plot;
fetch math;

cell i32 main() {
    plot.Plot p = plot.new("tan", -3.0, 3.0);
    plot.size(p, 40, 8);
    plot.y_range(p, -4.0, 4.0);
    plot.add(p, math.tan, "tan");
    plot.draw(p);
}
```

```output
                      tan
 4 ┤       ⢰⠁           ⡇       ⡼
   │      ⢀⠏            ⡇      ⣰⠃
   │    ⢀⡴⠋             ⡇    ⣀⠴⠃
   │⣠⠤⠖⠚⠉               ⣇⣠⠤⠖⠋⠁
 0 ┤⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉⢉⣩⠽⠛⠋⠉⡏⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉⣉⡭⠽⠛⠋
   │            ⢠⠖⠉     ⡇            ⣠⠞⠁
   │           ⢠⠏       ⡇           ⣰⠁
-4 ┤           ⡞        ⡇          ⢀⠇
   └────────────────────────────────────────
   -3                  0                   3
    ━━ tan
```

The y axis has three labels: the top, the bottom, and the middle row (or
`0`, on the row of the x axis when it is inside the graph). The middle
label is the value at that row, so it may not be round. Labels show at
most 2 decimals. The axes (dimmer) are drawn where x = 0 and y = 0 are
inside the ranges.

### Size

`plot.size(p, width, height)` sets the terminal graph's size in
characters, without the labels around it (at least 8 x 3; the standard
size is 64 x 16). Each character holds 2 x 4 braille dots, so a 32 x 8
graph has 64 x 32 dots. The size doesn't change the SVG or the window,
which have their own.

### Showing it

| Cell | Does |
|---|---|
| `plot.draw(p)` | prints the graph. In colors (one per series, the axes dimmed) when the output is a terminal; without colors when it goes to a file or a pipe, as in the examples on this page |
| `plot.picture(p, colors)` | the same picture as a text, with colors when `colors` is `1`: to put it in a bigger screen of your own, or in a file |
| `plot.svg(p, path)` | saves an SVG image (replacing the file); it follows the light or dark look of the program that shows it |
| `plot.svg_text(p)` | the SVG as a text |
| `plot.window(p)` | writes a web page with the graph to `/tmp` and opens it in the browser (`xdg-open`, or `open` on a Mac). Moving the mouse over the graph shows the values. Gives `0`, or `1` and prints where the file is when no browser could be opened |
| `plot.page(p)` | that web page as a text |

`picture` gives the lines joined by line breaks, without one at the end,
so `split(pic, "\n")` gives one text a line:

```
fetch plot;
fetch math;

cell i32 main() {
    plot.Plot p = plot.new("", 0.0, 6.0);
    plot.size(p, 20, 4);
    plot.add(p, math.sin, "");
    plot.svg(p, "sin.svg");
    print(found("sin.svg"));
    text pic = plot.picture(p, 0);
    trail(text) rows = split(pic, "\n");
    print("${len(rows)} lines:");
    print(pic);
}
```

```output
1
6 lines:
 1.1 ┤⡇ ⣠⠴⠒⠒⠲⢤⡀
   0 ┤⣧⣞⣁⣀⣀⣀⣀⣀⣉⣢⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀
     │⡇         ⠙⢦⡀     ⢀⡴
-1.1 ┤⡇           ⠈⠳⠤⠤⠤⠞⠉
     └────────────────────
     0         3         6
```

### Things to know

- A plot draws what it holds when it is shown: add everything first,
  then call `draw` (calling it again after adding more draws it all
  again).
- Series get the colors blue, orange, teal, amber, pink, green, purple
  and red, in the order they were added, then gray.
- An empty plot is no error: it draws only its frame and axes.
- The braille characters need a font that has them (most terminal fonts
  do).
