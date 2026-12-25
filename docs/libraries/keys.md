# keys: keyboard input for games

Read single key presses the moment they happen, without waiting for
Enter: what a game, or any program that reacts to keys live, needs.
`keys.wait()` waits for a key, `keys.get()` never waits (a game loop keeps
running), and `keys.within(ms)` waits a little: a key, or `""` when none
came.

Source: [`lib/keys.rax`](../../lib/keys.rax); the terminal handling is in
the runtime, [`src/runtime/keys.c`](../../src/runtime/keys.c).

## Cheat sheet

The type before each cell is what it gives. `fetch keys` at the top of a
file makes every cell available as `keys.<cell>`.

```
fetch keys;                                 ## then keys.<name>

text   keys.wait();                         ## wait for a key
text   keys.get();                          ## the key pressed, or "" (never waits)
text   keys.within(i32 ms);                 ## wait at most ms; "" when none came
i32    keys.off();                          ## back to normal typing (scan does it too)

## a key is a text: the character itself, or a name
"a"  "A"  "7"  "?"  "é";
"space"  "enter"  "esc"  "tab"  "backspace";
"up"  "down"  "left"  "right";
"home"  "end"  "pageup"  "pagedown"  "insert"  "delete";
"ctrl-a" ... "ctrl-z";
"";                                         ## no key
```

## Reference

```
fetch keys;

cell i32 main() {
    print("Press keys, q to quit");
    text k = keys.wait();
    chase k != "q" {
        print("you pressed ${k}");
        k = keys.wait();
    }
}
```

```input
ab
q
```

```output
Press keys, q to quit
you pressed a
you pressed b
you pressed enter
```

| Cell | Gives |
|---|---|
| `keys.wait()` | the next key; waits as long as it takes (`""` only at the end of the input) |
| `keys.get()` | the key pressed since the last read, or `""` when there is none; it never waits |
| `keys.within(ms)` | the next key, or `""` when none came within `ms` milliseconds |
| `keys.off()` | leaves key mode at once (see below); gives 0 |

Keys pressed while the program is busy wait in line: each read gives the
next one. Holding a key down sends it again and again, as in a text
editor; a terminal can't tell when a key is let go.

### A game loop

`keys.within` reads a key and sets the pace at the same time: the loop
below draws about 10 pictures a second, and moves at once when a key
comes.

```
fetch keys;

cell i32 main() {
    i32 x = 0;
    flag playing = 1;
    chase playing {
        print("\e[H\e[2J" + " " * x + "@");  ## clear the screen, draw
        text key = keys.within(100);
        route key {
            "left" {
                x = x - 1;
            }
            "right" {
                x += 1;
            }
            "q", "esc" {
                playing = 0;
            }
        }
    }
}
```

`"\e[H\e[2J"` moves the cursor to the top left and clears the terminal
(see [Escapes](../reference/language.md#text-literals)); [color](color.md)
colors the picture.

### Key mode

The first key read puts the terminal in **key mode**: keys arrive one by
one, without Enter, and aren't shown. The terminal goes back to normal by
itself when the program ends, also with Ctrl-C (which keeps stopping the
program) or a runtime error, and before every `scan`, so a program can
mix keys and lines of text. `keys.off()` does it at once.

When the input isn't a terminal (a pipe or a file), the keys are read
from it as they come, with the same names: `printf 'ab\033[A' | ./game`
gives `a`, `b` and `up`. A line break is `"enter"`.
