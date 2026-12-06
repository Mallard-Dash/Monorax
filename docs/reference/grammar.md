# Grammar

The complete syntax of Monorax, one rule per parse function in the
compiler (see [Parser and type checker](../development/parser.md)). The
rules say what can be written; what it means, and the type rules on top,
are in the [Language specification](language.md).

## Notation

```text
rule = what it is made of
"if"       that keyword or symbol
NAME       a name           NUMBER     a number
STRING     a text in quotes NEWLINE    the end of a statement (see below)
EOF        the end of the file
[ x ]      x, optionally
{ x }      x, any number of times
a | b      a or b
( ... )    grouping
```

`NEWLINE` is made by the lexer at a line break after a token that can end a
statement (a name, a number, a text, `)`, `]`, `}`, `return`, `print`,
`stop`, `skip`, `none`), outside `( )` and `[ ]`. See
[Line breaks end statements](language.md#line-breaks-end-statements).

## Programs and cells

```text
program    = NEWLINE* { "fetch" NAME NEWLINE NEWLINE* }
             part { NEWLINE* part } NEWLINE* EOF
part       = function | orbit | args            (at most one orbit per file;
                                                 args: once, in the program's file)
function   = "cell" type NAME "(" [ param { "," param } ] ")" block
           | "extern" "cell" type NAME "(" [ param { "," param } ] ")"
param      = type NAME
orbit      = "Orbit" "{" NEWLINE* { declare NEWLINE NEWLINE* } "}"
args       = "Args" [ STRING ] "{" NEWLINE* { option NEWLINE NEWLINE* } "}"
option     = ( "flag" | "num" [ "(" NUMBER ")" ] | "dec" | "text" )
             NAME STRING STRING [ "=" expr ]
           | "trail" "(" "text" ")" NAME [ STRING ]
declare    = [ "latch" ] type NAME [ "=" expr ]
           | ( "array" | "trail" ) [ "(" element ")" ] NAME "[" expr "]"
type       = "num" [ "(" NUMBER ")" ]           (8, 16, 32 or 64)
           | "flag" | "dec" | "text"
           | ( "array" | "trail" ) [ "(" element ")" ]
           | "atlas" [ "(" element ":" element ")" ]
element    = "num" | "text"
```

## Statements

```text
block      = "{" NEWLINE* { statement } "}"
statement  = ( "return" expr
             | declare
             | NAME ( "=" | "+=" ) expr
             | NAME "[" expr "]" ( "=" | "+=" ) expr
             | if
             | "chase" expr block
             | repeat
             | "stop"
             | "skip"
             | "print" "(" [ expr ] ")"
             | scan
             | call
             ) NEWLINE NEWLINE*
if         = "if" expr block [ "else" ( if | block ) ]
repeat     = "repeat" NAME "in" expr "->" expr [ "by" expr ] block
           | "repeat" NAME "in" ( NAME | rev ) block
```

## Expressions

From the loosest-binding operator to the tightest:

```text
expr       = and { "||" and }
and        = compare { "&&" compare }
compare    = bit_or [ ( "==" | "!=" | "<" | ">" | "<=" | ">=" ) bit_or ]
bit_or     = bit_xor { "|" bit_xor }
bit_xor    = bit_and { "^" bit_and }
bit_and    = shift { "&" shift }
shift      = sum { ( "<<" | ">>" ) sum }
sum        = product { ( "+" | "-" ) product }
product    = unary { ( "*" | "/" | "%" ) unary }
unary      = ( "-" | "!" | "~" ) unary | power
power      = primary [ "**" unary ]
primary    = NUMBER | STRING | NAME | NAME "." NAME | call | scan | rev | list
           | NAME "[" expr "]"
           | NAME "[" [ expr ] ":" [ expr ] "]"
           | "(" expr ")"
call       = [ NAME "." ] NAME "(" [ expr { "," expr } ] ")"
scan       = "scan" "(" [ expr "," ] NAME ")"
rev        = "rev" "[" NAME "]"
list       = "[" [ expr { "," expr } | expr ":" expr { "," expr ":" expr } ] "]"
```

- `call` also covers the built-in functions (`push`, `len`, `upper`,
  `menu` ...) and conversions (`num(x)`, `dec(x)`, `flag(x)`, `text(x)`),
  whose names are keywords. `NAME "."` in front is a fetched file:
  `math.abs(x)`.
- `NAME "[" ... ":" ... "]"` (a slice) is only for texts.
- A `-` directly in front of a `NUMBER` is part of the number, unless `**`
  follows (`-2 ** 2` is `-(2 ** 2)`).
- `compare` allows one comparison: `a < b < c` is `ERROR 10`.

## Text

Inside a `STRING`, the parser reads escapes and values:

```text
text       = '"' { character | escape | value } '"'
escape     = "\n" | "\t" | '\"' | "\\" | "\$" | "\e"
value      = "${" expr { "|" option } "}"
option     = "x" | "b" | width | "." digits | "asc"
width      = [ "0" ] digits                     (1 to 64)
```

The expression in a `value` is lexed and parsed like any other; a `|` that
isn't inside `( )` or `[ ]` ends it and starts the options.
