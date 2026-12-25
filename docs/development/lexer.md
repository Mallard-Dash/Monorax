# Lexer

Source: [`src/compiler/lexer.c`](../../src/compiler/lexer.c)

The lexer is the first stage of the compiler (see
[The compiler pipeline](../concepts/compiler.md)). It reads Monorax source text and
splits it into **tokens**, the smallest meaningful pieces such as keywords,
names, numbers and symbols. It stores them in an array of `Token`s that the
[parser](parser.md) reads. Built on its own (see below) it prints them instead.

## Building and running

From the top folder of the repository:

```sh
mkdir -p build

# The parser (uses the lexer through token.h)
gcc -Wall -Wextra -o build/parser src/compiler/*.c
build/parser program.rax

# The lexer on its own: prints one line per token
gcc -Wall -Wextra -DLEXER_MAIN -o build/lexer src/compiler/lexer.c
build/lexer program.rax
```

`lex()` stores its tokens in a `Token` array (see
[`token.h`](../../src/compiler/token.h)) and ends it with an `EOF` token. The
`main` that prints them is only compiled in with `-DLEXER_MAIN`.

The lexer takes exactly one argument: the path to a Monorax source file
(`.rax`). It reads the whole file into memory and tokenizes it.

Example input:

```
cell i32 main{
    return 42; ## the program's exit code
}
```

Output:

```
KEYWORD  cell
KEYWORD  i32
SYMBOL   (
NUMBER   32
SYMBOL   )
NAME     main
SYMBOL   {
KEYWORD  return
NUMBER   42
NEWLINE
SYMBOL   }
NEWLINE
```

The comment produces no output. The two `NEWLINE` tokens mark where the
`return` statement and the `cell` definition end. See
[Statement endings](#statement-endings).

### Exit codes and messages

| Situation | Message (on stderr) | Exit code |
|---|---|---|
| Success | none | `0` |
| No file given, or more than one | `usage: build/lexer <file.rax>` | `1` |
| File cannot be opened or read | `could not read <path>` | `1` |
| Unknown character in the source | `[ERROR 8 - Expected a valid character, Got <c> on ln <n>]` (for a `.`, with a hint that Monorax has no methods) | `1` |
| More tokens than the array passed to `lex()` holds (can't happen in the compiler, which makes the array big enough) | `[ERROR 9 - Expected a shorter program, Got too many tokens on ln <n>]` | `1` |
| Text without a closing `"` on its line | `[ERROR 21 - Expected " to close the text, Got end of line on ln <n>]` | `1` |

Error codes 8, 9 and 21 belong to the lexer, the others to the parser. See
[Errors](../reference/errors.md) for the full list.

## Token kinds

| Kind | Printed as | Example |
|---|---|---|
| Keyword | `KEYWORD  <word>` | `KEYWORD  cell` |
| Name | `NAME     <word>` | `NAME     main` |
| Number | `NUMBER   <digits>` | `NUMBER   42` |
| Symbol or operator | `SYMBOL   <text>` | `SYMBOL   {`, `SYMBOL   ==` |
| Text | `STRING   "<text>"` | `STRING   "total: ${n}"` |
| Statement end | `NEWLINE` | `NEWLINE` |
| End of file | `EOF` | `EOF` |

Every token is stored as a `Token` (see
[`token.h`](../../src/compiler/token.h)): its kind (`TOK_KEYWORD`, `TOK_NAME`,
`TOK_NUMBER`, `TOK_SYMBOL`, `TOK_STRING`, `TOK_NEWLINE` or `TOK_EOF`), a pointer to where it
starts in the source text, its length and its line number. The text is not
copied, so the source buffer must stay alive while the tokens are in use. The
last token is always `TOK_EOF`.

When it hits an error the lexer prints it on stderr, stops immediately and
`lex()` returns `-1`.

## How it works

### Reading the file

`main()` checks that exactly one argument was given, then calls
`read_file()`. That function:

1. Opens the file in binary mode and uses `fseek`/`ftell` to find its size.
2. Allocates `size + 1` bytes with `malloc`.
3. Reads the file into that buffer with `fread` and puts a `'\0'` after the
   last byte, so the rest of the lexer can treat it as an ordinary C string.

It returns `NULL` if any step fails. `read_file()` is shared through
`token.h`, so the parser uses it too.

`lex(source, out, max)` fills `out` with at most `max` tokens and returns how
many it stored, or `-1` on an error. It always keeps one slot free for the
final `TOK_EOF`.

### Tokenizing

The function `lex()` walks the input one character at a time. At each
position it checks these rules **in this order** and takes the first one
that matches:

1. **Line break**: maybe emit `NEWLINE` (see below), then skip it.
2. **Other whitespace**: skip it.
3. **Comment** (`##`): skip to the end of the line.
4. **Digit**: read every digit that follows and emit a `NUMBER`. After a
   leading `0x` or `0b` it reads hex or binary digits instead; the
   parser's `parse_number` works out the value in base 16 or 2.
5. **Name start** (letter or `_`): read every name character that follows.
   If the word is in the keyword list emit `KEYWORD`, otherwise emit `NAME`.
6. **Quote** (`"`): read up to the closing `"` and emit a `STRING`
   (the token includes both quotes). A backslash skips the character after
   it, so `\"` doesn't end the text. If the line or file ends first, report
   `ERROR 21`. Escapes and `${...}` are left for the parser to work out.
   A `STRING` can end a statement, like a name or number.
7. **Operator** (in the `OPERATORS` list, such as `==`): emit a
   two-character `SYMBOL`.
8. **Symbol** (in the `SYMBOLS` string): emit a one-character `SYMBOL`.
9. **Anything else**: report `ERROR 8` and stop.

Because operators are checked before symbols, `==` becomes one token rather
than two `=` tokens, while a lone `=` still matches rule 8.

`lex_from_line()` is the same as `lex()` but starts counting lines at a given
number. The parser uses it to lex the expression inside `"${...}"`, so errors
there show the line the text is on.

Because comments are checked before symbols, `##` always starts a comment.
A comment stops just before the line break, so a comment at the end of a line
does not hide that line's `NEWLINE`.

### Statement endings

A line break (or a `;`) ends a statement, but only when the statement looks
finished. The lexer keeps two pieces of state:

- `can_end`: could the last token end a statement? This is true after a
  name, a number, one of `ENDING_KEYWORDS` (`return`, `print`, `emit`, `stop`, `skip`, `none`)
  or one of `ENDING_SYMBOLS` (`)`, `]`, `}`). It is false after anything
  else, such as `{`, `=`, `+` or `,`.
- `depth`: how many `(` and `[` are open.

At a line break the lexer emits `NEWLINE` only if `can_end` is true and
`depth` is `0`. Otherwise the line break is skipped and the statement
continues on the next line. If the file does not end with a line break, the
same check runs once more at the end, so the last statement is still closed.

A `;` takes the same check as a line break: it emits `NEWLINE` if `can_end`
is true and is skipped otherwise, so `;` at the end of a line or `;;` gives
one `NEWLINE`. Inside `( )` and `[ ]` (`depth` above `0`) it is `ERROR 8`.

This gives these results:

| Source | Result |
|---|---|
| `return 42` then a line break | `NEWLINE` after `42` |
| A line ending in `{` | No `NEWLINE`. The block's first statement starts on the next line |
| `i32 y = x +` then `3` on the next line | One statement: no `NEWLINE` after `+` |
| `add(1,` then `2)` on the next line | One statement: line breaks inside `( )` and `[ ]` are ignored |
| Blank lines and comment-only lines | No `NEWLINE`. One is never emitted twice in a row |
| A `}` at the end of a line | `NEWLINE` after it |
| `x = 1; y = 2` | `NEWLINE` after `1`: two statements |
| `x = 1;` then a line break | One `NEWLINE` (the `;` gives it, the line break adds none) |

Go uses a similar rule. It has one side effect: `}` followed by a line break
always ends a statement, so a future `else` must go on the same line as the
`}` before it (`} else {`).

Keyword lookup (`is_keyword`) is a linear search through the `KEYWORDS` array,
comparing both length and characters. This means `return` matches but
`returned` does not.

## Changing the language

The top of `lexer.c` is the section that defines how Monorax is spelled.
Change the language there and leave "THE MACHINERY" below it alone.

| Setting | What it controls | Example change |
|---|---|---|
| `KEYWORDS[]` | Reserved words. The list must end with `NULL` | Add `"loop"` before `NULL` |
| `SYMBOLS` | Allowed one-character symbols | Add `@` |
| `OPERATORS[]` | Multi-character operators, checked before `SYMBOLS`. Must end with `NULL` | Add `"*="` |
| `COMMENT_START` | What starts a line comment. `""` turns comments off | Change to `"//"` |
| `is_name_start()` | Which characters can start a name | Also allow `$` |
| `is_name_part()` | Which characters can continue a name | Also allow `-` |
| `ENDING_KEYWORDS[]` | Keywords after which a line break ends a statement. Must end with `NULL` | Add `"print"` if a bare `print` is allowed |
| `ENDING_SYMBOLS` | Symbols after which a line break ends a statement | Remove `}` to let a statement continue after a block |
| `OPEN_BRACKETS` / `CLOSE_BRACKETS` | Brackets inside which line breaks are ignored | Add `{` / `}` (but then blocks lose their line endings) |

Keep `KEYWORDS[]` in step with the keyword table in the
[Language specification](../reference/language.md#keywords).

## Known limitations

- Error messages have a line number but no column number.
- `lex()` fills an array the caller provides. A source of n characters
  never has more than n + 2 tokens, so the parser and the stand-alone
  lexer make the array that long; there is no fixed limit.
- Every keyword has the same kind, `KEYWORD`. A parser will want a separate
  kind for each one, such as `TOK_CELL` or `TOK_CHASE`.
- There are no character literals (`'a'`).
- A `'\0'` byte inside a source file ends lexing early, because the text is
  handled as a C string.
- Brackets are only counted, not matched, so a `)` can close a `[`. A stray
  closing bracket is ignored rather than reported. Checking brackets
  properly is a job for the parser.

## Suggested next steps

1. Add character literals (`'a'`) for the `sym` type.
2. Add column numbers to error messages.
