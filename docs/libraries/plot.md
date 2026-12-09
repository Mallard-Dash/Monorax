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
fetch plot                                  ## then plot.<name>

## the quickest way
num    plot.graph(f, dec a, dec b)          ## draw f from a to b now

## making a plot (f is a cell dec(dec), points a trail(math.Point))
Plot   plot.new(text title, dec x_min, dec x_max)  ## x_min = x_max: fit
num    plot.add(Plot p, f, text name)       ## a function
num    plot.line(Plot p, points, text name) ## points joined by a line
num    plot.dots(Plot p, points, text name) ## points as dots (scatter)
num    plot.y_range(Plot p, dec low, dec high)  ## else it fits the data
num    plot.size(Plot p, num width, num height) ## terminal characters

## showing it
num    plot.draw(Plot p)                    ## in the terminal
num    plot.window(Plot p)                  ## in a browser window
num    plot.svg(Plot p, text path)          ## as an image file
text   plot.picture(Plot p, flag colors)    plot.svg_text(p)    plot.page(p)

## a point
math.Point(x: 1.0, y: 2.0)
```

## Reference

```
fetch plot
fetch math

cell num main() {
    plot.Plot p = plot.new("Waves", -math.PI, math.PI)
    plot.size(p, 32, 6)
    plot.add(p, math.sin, "sin")
    plot.add(p, math.cos, "cos")
    plot.draw(p)
}
```

```output
                   Waves
 1.1 ┤            ⣀⡤⠴⠒⡗⠦⢤⣀⣀⡤⠖⠒⠒⠦⢤⡀
     │          ⣠⠞⠁   ⡇⢀⡠⠞⠳⣄     ⠉⠳⣄
     │        ⣠⠞⠁     ⡷⠋   ⠈⠳⣄     ⠈⠳⣄
   0 ┤⠙⢯⡉⠉⠉⠉⣩⠟⠉⠉⠉⠉⠉⠉⣩⠏⡏⠉⠉⠉⠉⠉⠉⠉⠻⣍⠉⠉⠉⠉⠉⠉
     │  ⠙⢦⣤⠞⠁    ⢀⡴⠊⠁ ⡇        ⠈⠳⢤⡀
-1.1 ┤⠤⠴⠚⠉⠈⠓⠲⠤⠤⠴⠚⠉    ⡇           ⠉⠓⠦⠤
     └────────────────────────────────
     -3.14           0            3.14
      ━━ sin   ━━ cos
```

In a terminal, each series has its own color (no colors when the output
goes to a file or a pipe). Each character holds 2 x 4 dots (braille), so
a 64 x 16 graph (the size when `plot.size` isn't called) has 128 x 64
dots.

| Cell | Does |
|---|---|
| `plot.new(title, x_min, x_max)` | an empty plot for x from `x_min` to `x_max`; with `x_min` equal to `x_max` the x range fits the points added |
| `plot.add(p, f, name)` | add the function `f` (a `cell dec(dec)`), sampled at 801 points; values that aren't numbers (`log` of a negative) are left out |
| `plot.line(p, points, name)` `plot.dots(p, points, name)` | add a `trail(math.Point)` as a line through them, or as dots (a scatter plot) |
| `plot.y_range(p, low, high)` | fix the y range (without it, it fits the data): use it for functions that shoot off, like `tan` |
| `plot.size(p, width, height)` | the terminal graph's size in characters |
| `plot.draw(p)` | print the graph in the terminal |
| `plot.graph(f, a, b)` | draw `f` from `a` to `b` in the terminal right away |
| `plot.window(p)` | show the graph in a window: writes a web page to `/tmp` and opens it with `xdg-open` (`open` on a Mac). Moving the mouse over it shows the values. Gives 0, or 1 (and prints where the file is) when no window could open |
| `plot.svg(p, path)` | save the graph as an SVG image (it replaces the file) |
| `plot.picture(p, colors)` `plot.svg_text(p)` `plot.page(p)` | the terminal graph, the SVG or the web page as a text |

A jump from above the graph to below it (as `tan` makes) is drawn as a
gap, not a line. The window and the SVG follow the system's light or dark
look when a browser shows them.
