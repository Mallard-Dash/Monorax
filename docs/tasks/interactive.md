# Build an interactive program

This guide builds a small terminal program, a computer store, step by
step: it asks for a name, shows a menu the user moves through with the
arrow keys, keeps a cart, and colors its output. Along the way it shows
the patterns most interactive Monorax programs use.

You need: [`scan`](../reference/builtins.md#scan),
[`menu`](../reference/builtins.md#menu), collections of text
([What a collection holds](../reference/language.md#what-a-collection-holds))
and, at the end, [`lib/color.rax`](../libraries/color.md).

## 1. Read input and check it

`scan(prompt, x)` shows a prompt and reads one line into `x`. It gives `1`
when it stored a value and `0` when it didn't, so a `chase` loop can ask
until the answer is good:

```
text name;
chase !scan("Your name: ", name) || len(strip(name)) == 0 {
    print("Please type a name.");
}
```

For a number, `scan` itself checks that the line is a whole number:

```
i32 age;
chase !scan("Your age: ", age) {
    print("That's not a whole number, try again.");
}
```

`scan` also gives `0` at the end of the input (Ctrl+D, or the end of a
file piped in). A loop like the one above would then ask forever, so a
program that may read from a file should stop when `scan` fails twice, or
read with `chase scan(x) { ... }` instead.

## 2. A menu loop

`menu(options)` shows the options, lets the user pick one with the arrow
keys and Enter, and gives its position (`0` for the first), or `-1` when
they press `q` or Esc. The program decides what each choice does, usually
in a `chase` loop, with a [`route`](../reference/language.md#route) on
the answer:

```
trail options = ["Buy a part", "Show cart", "Leave"];
i32 running = 1;
chase running {
    route menu(options) {
        0 {
            ## buy something
        }
        1 {
            ## show the cart
        }
        else {
            running = 0;         ## "Leave", or -1 for q / Esc
        }
    }
}
```

Putting the leaving case in the `else` arm makes `-1` leave too, so `q`
and Esc always work.

## 3. Menus built from data

The options are an ordinary `trail(text)`, so they can be built while the
program runs. Here a second menu lists the parts with their prices, and
its answer is an index into the list of parts:

```
trail parts = ["Celeron", "Ryzen", "Xeon"];
atlas(text: i32) price = ["Celeron": 800, "Ryzen": 2500, "Xeon": 6000];

trail(text) labels;
repeat p in parts {
    push(labels, "${p}: ${price[p]} Cr");
}
i32 part = menu(labels);
if part >= 0 {
    text chosen = parts[part];
    print("You picked a ${chosen}");
}
```

## 4. The whole program

```
cell i32 main() {
    text name;
    chase !scan("Your name: ", name) || len(strip(name)) == 0 {
        print("Please type a name.");
    }
    i32 balance = 5000;
    trail parts = ["Celeron", "Ryzen", "Xeon"];
    atlas(text: i32) price = ["Celeron": 800, "Ryzen": 2500, "Xeon": 6000];
    trail(text) cart;

    trail options = ["Buy a part", "Show cart", "Leave"];
    i32 running = 1;
    chase running {
        route menu(options) {
            0 {
                trail(text) labels;
                repeat p in parts {
                    push(labels, "${p}: ${price[p]} Cr");
                }
                i32 part = menu(labels);
                if part >= 0 {
                    text chosen = parts[part];
                    if price[chosen] > balance {
                        print("${chosen} costs ${price[chosen]} Cr, you have ${balance} Cr.");
                    } else {
                        balance = balance - price[chosen];
                        push(cart, chosen);
                        print("Bought a ${chosen}.");
                    }
                }
            }
            1 {
                print("${name}'s cart: ${cart}, ${balance} Cr left");
            }
            else {
                running = 0;
            }
        }
    }
    print("Bye, ${name}!");
}
```

In a terminal, the menus are moved through with the arrow keys. When the
input comes from a file or a pipe, as below, `menu` shows numbered lists
and reads numbers instead, which makes a program like this easy to test:

```input
Ada
1
2
1
3
2
3
```

```output
Your name: 1. Buy a part
2. Show cart
3. Leave
> 1. Celeron: 800 Cr
2. Ryzen: 2500 Cr
3. Xeon: 6000 Cr
> Bought a Ryzen.
1. Buy a part
2. Show cart
3. Leave
> 1. Celeron: 800 Cr
2. Ryzen: 2500 Cr
3. Xeon: 6000 Cr
> Xeon costs 6000 Cr, you have 2500 Cr.
1. Buy a part
2. Show cart
3. Leave
> Ada's cart: ["Ryzen"], 2500 Cr left
1. Buy a part
2. Show cart
3. Leave
> Bye, Ada!
```

(The answers read from the file aren't shown, so each prompt is followed
directly by the next output.)

## 5. Add color

[`lib/color.rax`](../libraries/color.md) wraps a text in terminal
color codes. Fetch it at the top of the file and wrap any text:

```
fetch color;

cell i32 main() {
    print(color.green("Bought a Ryzen."));
    print("Balance: ${color.bold(color.yellow("2500 Cr"))}");
    print(color.red("Not enough credits"));
}
```

Each cell turns its color off again at the end of its text, so colored
pieces can be mixed freely in one line. The codes are ordinary characters:
a terminal shows them as colors, but a file gets them as they are, and
`len` counts them.

## 6. Options on the command line

A program can also take options when it starts, such as `--name Ada`, so
the first question can be skipped. An `Args` block declares them, and
`./store --help` lists them:

```text
Args "store: a small computer store" {
    text name      "-n, --name"     "Your name (skips the question)"
    int  balance   "-b, --balance"  "Credits to start with"   = 5000
}
```

In `main`, ask for the name only when it wasn't given:
`if name == "" { ... scan ... }`. See
[Command-line options](../reference/language.md#command-line-options-args).

## Tips

- **Keep each screen in its own cell.** A cell like
  `cell i32 buy(trail(text) cart, atlas(text: i32) price, i32 balance)`
  shares the cart with its caller, so it can push to it and return the new
  balance.
- **Test without a terminal.** Pipe the answers in, as above, and compare
  the output.
- **Clear the screen** with C's `system`:
  `extern cell i32 system(text command)`, then `system("clear")`. See
  [Call C functions](c-functions.md).
