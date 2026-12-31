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
program    = NEWLINE* { setting NEWLINE NEWLINE* }   (only in the program's file)
             { "fetch" NAME NEWLINE NEWLINE* }
             part { NEWLINE* part } NEWLINE* EOF
setting    = "@" "memory" "trace"
part       = function | shape | enum | orbit | args    (at most one orbit per file;
                                                 args: once, in the program's file)
function   = "cell" type NAME "(" [ param { "," param } ] ")" block
           | "extern" "cell" type NAME "(" [ param { "," param } ] ")"
param      = type NAME
shape      = "shape" NAME "{" NEWLINE* { field NEWLINE NEWLINE* } "}"
field      = type NAME [ "=" expr ]             (a number, enum value or text written out)
enum       = "enum" NAME "{" NEWLINE* NAME { "," NEWLINE* NAME } [ "," ] NEWLINE* "}"
orbit      = "Orbit" "{" NEWLINE* { declare NEWLINE NEWLINE* } "}"
args       = "Args" [ STRING ] "{" NEWLINE* { option NEWLINE NEWLINE* } "}"
option     = ( "flag" | int | float | "text" )
             NAME STRING STRING [ "=" expr ]
           | "trail" "(" "text" ")" NAME [ STRING ]
declare    = [ "latch" | "hold" ] type NAME [ "=" expr ]
           | [ "hold" ] ( "array" | "trail" ) [ "(" element ")" ] NAME "[" expr "]"
int        = "i8" | "i16" | "i32" | "i64" | "u8" | "u16" | "u32" | "u64"
float      = "f8" | "f16" | "f32" | "f64"
type       = int | float | "flag" | "text" | "scroll"
           | "cell" type "(" [ type { "," type } ] ")"   (a cell value)
           | ( "array" | "trail" ) [ "(" element ")" ]
           | "atlas" [ "(" element ":" element ")" ]
           | shape_name | enum_name
element    = int | float | "text" | shape_name | enum_name  (a key: "i32" or "text")
shape_name = NAME | NAME "." NAME               (Point, or geom.Point of a fetched file)
enum_name  = NAME | NAME "." NAME
```

## Statements

```text
block      = "{" NEWLINE* { statement } "}"
statement  = ( "return" expr
             | declare
             | place ( "=" | "+=" | "-=" ) expr
             | place "[" expr "]" ( "=" | "+=" | "-=" ) expr
             | if
             | route
             | "chase" expr block
             | repeat
             | "stop"
             | "skip"
             | "dump" NAME
             | ( "print" | "emit" ) "(" [ expr ] ")"
             | scan
             | call
             ) NEWLINE NEWLINE*
if         = "if" expr block [ "else" ( if | block ) ]
route      = "route" expr "{" NEWLINE* { arm NEWLINE* }
             [ "else" block NEWLINE* ] "}"   (else also as } else {)
arm        = value { "," value } block
value      = expr | range                   (fixed values; ranges for ints)
range      = ( "[" | "(" ) expr ".." expr ( "]" | ")" )
repeat     = "repeat" NAME "in" range [ "by" expr ] block
           | "repeat" NAME "in" ( place | rev ) block
place      = NAME { "." NAME | "[" expr "]" }   (fields, and elements of
                                                 collections of shapes: t[i].x)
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
primary    = NUMBER | STRING | place | NAME "." NAME | call | new | scan | rev | list
           | "scroll" "(" expr ")"
           | place "[" expr "]"
           | place "[" [ expr ] ":" [ expr ] "]"
           | "(" expr ")"
           | enum_name "." NAME               (Status.SEA)
call       = [ NAME "." ] NAME "(" [ expr { "," expr } ] ")"
new        = shape_name "(" [ NAME ":" expr { "," NAME ":" expr } ] ")"
scan       = "scan" "(" [ expr "," ] place ")"
rev        = "rev" "[" place "]"
list       = "[" [ expr { "," expr } | expr ":" expr { "," expr ":" expr } ] "]"
```

- A `NAME` (or `NAME "." NAME`) that is a cell, without `( )`, is the cell
  as a value; `NAME "(" ... ")"` with `NAME` a cell variable calls it.
- `call` also covers the built-in functions (`push`, `len`, `upper`,
  `menu` ...) and conversions (`i32(x)`, `f64(x)`, `flag(x)`, `text(x)`),
  whose names are keywords. `NAME "."` in front is a fetched file:
  `math.abs(x)`.
- `"scroll" "(" expr ")"` opens a file, and is only the value of a
  `scroll` declaration (`ERROR 35` elsewhere).
- `NAME "[" ... ":" ... "]"` (a slice) is only for texts.
- In a `place`, `"." NAME` is a field of a shape, and `"[" expr "]"` an
  element of a collection of shapes (an element of any other collection
  ends the place). `NAME "." NAME` that isn't a field is a fetched file's
  orbit variable (`math.PI`). The lexer makes a `.` only right after a
  name or a `]` and right before a name.
- A `-` directly in front of a `NUMBER` is part of the number, unless `**`
  follows (`-2 ** 2` is `-(2 ** 2)`).
- `compare` allows one comparison: `a < b < c` is `ERROR 10`.

## Text

Inside a `STRING`, the parser reads escapes and values:

```text
text       = '"' { character | escape | value } '"'
escape     = "\n" | "\t" | "\r" | '\"' | "\\" | "\$" | "\e"
value      = "${" expr { "|" option } "}"
option     = "x" | "b" | width | "." digits | "asc"
width      = [ "0" ] digits                     (1 to 64)
```

The expression in a `value` is lexed and parsed like any other; a `|` that
isn't inside `( )` or `[ ]` ends it and starts the options.
