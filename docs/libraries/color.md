# color: colored text in the terminal

Color and style text in the terminal. Each cell wraps a text in ANSI
escape codes and turns the color off again at its end, so colored pieces
can be joined freely: `print("[" + color.green("OK") + "]")`.

Source: [`lib/color.rax`](../../lib/color.rax).

## Cheat sheet

The type before each cell is what it gives. `fetch color` at the top of a
file makes every cell available as `color.<cell>`.

```
fetch color;                                ## then color.<name>

## colors: each takes and gives a text
color.black(t); color.red(t); color.green(t); color.yellow(t);
color.blue(t); color.magenta(t); color.cyan(t); color.white(t); color.gray(t);

## styles
color.bold(t); color.dim(t); color.italic(t); color.underline(t); color.invert(t);

## 256 colors
text   color.fg(i32 n, text t);             ## n from 0 to 255
text   color.bg(i32 n, text t);             ## a background
i32    color.rgb(i32 red, i32 green, i32 blue); ## each 0 to 5
text   color.paint(text codes, text t);     ## any codes: "1;31"
```

## Reference

```
fetch color;

cell i32 main() {
    print(color.red("Wrong password!"));
    print("DATABASE-CONNECTION [${color.green("OK")}]");
    print(color.bold(color.cyan("***Welcome to the computer store***")));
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
[Escapes](../reference/language.md#text-literals)).
