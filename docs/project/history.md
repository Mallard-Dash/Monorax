# First design notes

`num` and `dec` on this page are the old names of `i32` and `f64`, and
`1->10` is the old way to write the range `[1..10]`.

These are the notes Monorax started from: the first keyword table, the
decisions for version 1 and the pseudocode the first parser was written
from. They are kept as history. Some details have changed since (the parser
now reads many cells, and much more than `return`); the current rules are
in the [Language specification](../reference/language.md) and on the [Parser](../development/parser.md) page.

## Keywords: common syntax to Monorax

| Common syntax | Monorax |
|---|---|
| `if`, `else` | `if`, `else` |
| `while` | `chase` |
| `for` | `repeat` (`repeat i in 1->10`) |
| integer | `num(32)` |
| `char` | `sym` |
| `break` | `stop` |
| `null` | `none` |
| `print` | `print` (always with parentheses: `print("text")`, `print(x)`) |
| `continue` | `skip` |
| `bool` | `bin` (binary) |
| `sizeof` | `mass` |
| `import` | `fetch` |
| `switch` | `route` |
| `struct` | `shape` |
| function | `cell` |
| `return` | `return` |

## Monorax v1 decisions

| # | Question | Decision |
|---|---|---|
| 1 | Function keyword | `cell` |
| 2 | Return keyword | `return` |
| 3 | Integer type | `num` |
| 4 | Is `(32)` optional? | yes |
| 5 | Order in a function | `cell num main(variables into cell)` |
| 6 | Parentheses after the name | required |
| 7 | Block markers | `{ }` |
| 8 | Statements end with | newline |
| 9 | Must a program have `main`? | yes |
| 10 | More than one statement per line? | no |
| 11 | Error message style | `[ERRORCODE n - Expected x, Got y on ln n]` |
| 12 | Include a code generator, so 42 actually runs? | yes |

## Pseudocode for the first parser

```text
peek():     return the current token
advance():  return the current token, move forward

fail(code, expected, got):
    print "[ERROR code - Expected ..., Got ... on ln got.line]"
    stop

expect(text):
    if peek() is not text: fail
    advance()

skip_newlines():
    while peek() is NEWLINE: advance()

parse_program():
    skip_newlines()
    function = parse_function()
    skip_newlines()
    if peek() is not EOF: fail
    if function name is not "main": fail
    return function

parse_function():
    expect "cell"
    parse_type()
    if peek() is not a NAME: fail
    name = advance()
    expect "(", expect ")", expect "{"
    expect NEWLINE, skip_newlines()
    body = parse_statement()
    expect "}"
    return Function(name, body)

parse_type():
    expect "num"
    if peek() is "(":
        advance()
        if peek() is not 32: fail
        advance()
        expect ")"

parse_statement():
    expect "return"
    value = parse_expr()
    expect NEWLINE, skip_newlines()
    return Return(value)

parse_expr():
    if peek() is not a NUMBER: fail
    return Expr(number from advance())
```
