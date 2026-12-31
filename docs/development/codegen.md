# Code generation

Source: [`src/compiler/gen_*.c`](../../src/compiler/gen_stmt.c)

The code generator is the third stage of the compiler (see
[The compiler pipeline](../concepts/compiler.md)). It walks the syntax tree
the [parser](parser.md) built and writes x86-64 assembly for the GNU
assembler. It never reports an error: by the time it runs, the program is
known to be valid. This page explains the shape of the code it writes,
from a cell's stack frame to calls, loops, texts and freeing memory.

## The output file

```sh
build/parser program.rax -o program.s      # write the assembly
gcc program.s src/runtime/*.c -lm -o program
```

The file is in AT&T syntax (`movl $1, %eax`: source first, destination
second), with the `.s` extension that the GNU assembler and `gcc` expect:

| Extension | Used for |
|---|---|
| `.s` | GNU assembler, AT&T syntax (what Monorax writes) |
| `.S` | the same, run through the C preprocessor first |
| `.asm` | NASM, FASM or MASM, Intel syntax |

`generate()` in [`gen_program.c`](../../src/compiler/gen_program.c) writes:

1. `.text`, then each cell in turn (`generate_function()`). `main` keeps
   its name and is the only global symbol. Every other cell gets `mxc_` in
   front (`fib` becomes `mxc_fib`), so a cell called `printf` or `free`
   can't clash with the C library or the runtime library (whose functions
   all start with `mx_`). A cell of a fetched file also gets the file's
   name: `math.abs` becomes `mxc_math.abs` (the assembler allows a dot in a
   name, Monorax doesn't, so it can't clash with a cell of your own).
   `extern cell`s get no code: they are C's. A `route`'s jump table and
   a text route's values are written right after its dispatch, into
   `.rodata` and `.data.rel.ro` (`.pushsection` ... `.popsection`), so the
   cell's code goes on in `.text` (see [Route](#route)).
2. Small helpers that some programs need, such as `.Lmx_div_zero` (only
   when the program divides by a variable), and the overflow stubs
   `.Lmx_overflow_ln<N>` with `.Lmx_overflow` (see below). With an `Orbit`, also
   `mx_orbits_start` (the hidden cell that gives every orbit variable its
   start value), `mx_orbits_end` (frees their texts and collections) and
   `main`, which runs start, the program's own `main` (then called
   `mxc_main`), end, and returns its exit code. A program whose orbits
   only hold number latches needs none of this. With `Args`, `main` keeps
   `argc` and `argv` and calls `mx_args(argc, argv, &.Largs)` after the
   start cell has set the defaults; `.Largs` (in `.data`, written by
   `gen_args_data()`) holds the description, the rest trail, the address
   of `mx_orbits_end` and one record per option, laid out like `MxArgs`
   and `MxOption` in `runtime.h`.
3. `.section .rodata`: the format strings for `print`, and the plain
   pieces of every text (`.Ltext_N`).
4. `.bss`: 8 bytes for each orbit variable, which start as `0`. The main
   file's `score` is `mxo_score`, a fetched file's `mxo_math.PI`;
   `where(v)` gives either a stack slot (`-8(%rbp)`) or such a label
   (`mxo_score(%rip)`), so the same code reads and writes both.
5. `.section .note.GNU-stack`, which tells the linker the program doesn't
   need an executable stack.

Labels inside a cell get a number (`.Lif_else_3`, `.Lrepeat_top_7`), from
a counter shared by the whole file, so they never clash.

## Stack frames

Each cell starts by setting up its **stack frame**:

```text
mxc_f:
    pushq %rbp              ## save the caller's frame pointer
    movq %rsp, %rbp         ## %rbp: the top of this frame
    subq $48, %rsp          ## room for the variables (a multiple of 16)
```

and ends with `leave` (undo the frame) and `ret`. Every variable gets an
8-byte **slot**: variable `i` lives at `-8*(i+1)(%rbp)`, so the first is
at `-8(%rbp)`. Eight bytes are room for an `i64`, an `f64`, or the
address of a text or collection; an `i32` uses the lower four. Because every
call gets a fresh frame, the variables of a recursive cell never overwrite
each other. The parameters arrive in registers (from the 7th on, on the
stack) and are stored in the first slots straight away, after which they are ordinary variables.

### Registers

A cell's five most-used int variables live in registers instead of slots:
`%ebx`, `%r12d`, `%r13d`, `%r14d` and `%r15d`, chosen by
`choose_registers()` from the counts the parser made (each use counts 8
times more inside a loop). The C calling convention says a function must
leave these five as it found them, so calls (to cells, the runtime or C)
never change them. Each cell saves the ones it uses in its frame at the
start and puts them back before `ret` (`gen_return()`). A variable stays
in its slot when its address is taken (`scan(x)`, `repeat x in t`) or the
slot ever holds a text or collection.

### Keeping the stack aligned

A `call` needs `%rsp` to be a multiple of 16. At the start of every
statement it is: the frame is a multiple of 16, and nothing is left pushed
between statements. Inside an expression, values are pushed and popped;
the generator counts them (`push_depth`), and when the count is odd at a
call it moves `%rsp` 8 bytes further first (`subq $8, %rsp`) and back
after. `gen_runtime_call()` and `gen_call()` both do this.

## Expressions

`gen_expr()` in [`gen_expr.c`](../../src/compiler/gen_expr.c) writes the
code for one expression and leaves its value in a fixed place:

| Type | Result in |
|---|---|
| `i32`, `flag` | `%eax` |
| `i64`, `u32`, `u64` | `%rax` |
| `f64`, `f32`, `f16`, `f8` | `%xmm0` |
| `text`, collection | `%rax` (the address) |

`gen_as(n, type)` computes a value as a given type (converting an int to an
`f64` with `cvtsi2sd`, for example), and `store_number()` stores it,
cutting an `i8` or `i16` to its width (`movsbl`, `movswl`). A
small int is always kept sign-extended to 32 bits, so reading one is the
same as reading an `i32`. A `u8`, `u16` and `u32` get zeros in front, and a
small float is always kept as the `double` it was rounded to
(`mx_round_dec`, called by `gen_settle()`). Only collections pack numbers in
their real size (`elem_load()` and `elem_store()` in `runtime/numbers.c`);
one of `i32`s keeps its own, faster code. The operators on a `u64` are in
`gen_unsigned.c`.

For an operator, `gen_operands()` puts the left side in `%eax` and the
right side in an operand: a number or variable is used where it is
(`$3`, `%ebx`, `-8(%rbp)`); anything else is computed first, pushed, and
popped into `%ecx` after the left side. With `x` in `%ebx` and `y` in
`%r12d`:

```text
cell i32 f(i32 x, i32 y) {       movq %rbx, -24(%rbp)   ## save the caller's
    return x + y * (x - 3)       movq %r12, -32(%rbp)   ## registers
}                                movl %edi, %ebx        ## x
                                 movl %esi, %r12d       ## y
                                 movl %ebx, %eax
                                 subl $3, %eax          ## x - 3
                                 movl %eax, %ecx
                                 movl %r12d, %eax
                                 imull %ecx, %eax       ## y * (x - 3)
                                 movl %eax, %ecx
                                 movl %ebx, %eax
                                 addl %ecx, %eax        ## x + ...
                                 movq -24(%rbp), %rbx   ## put them back
                                 movq -32(%rbp), %r12
                                 leave
                                 ret
```

The operators live in [`gen_math.c`](../../src/compiler/gen_math.c):

- **`i64`** operators (`gen_binary64()`) use the `q` instructions on
  `%rax` and `%rcx`; **`f64`** operators (`gen_binary_dec()`) use SSE
  (`addsd`, `mulsd` ...), with C's `fmod` and `pow` for `%` and `**`.
- **Division** checks the divisor first: on `0` it calls
  `.Lmx_div_zero`, which flushes the output, prints the runtime error and
  exits; on `-1` it negates instead, because `idiv` crashes on the
  smallest number divided by `-1` (and the negation is checked like any
  other).
- **Shifts** (`gen_bitwise()`) handle counts of 32 (or 64) and more
  themselves, because the CPU only looks at the lowest 5 or 6 bits of the
  count; a negative count calls `.Lmx_shift_negative`.
- **`**`** is a small square-and-multiply loop. It squares the base only
  while bits of the exponent are left, so a square that overflows means
  the answer does too.
- **Overflow.** After every `addl`, `subl`, `imull` and `negl` (and the
  `q` forms) on whole numbers, `gen_overflow_check()` writes one
  `jo .Lmx_overflow_ln<N>`: the processor sets the overflow flag when the
  signed result didn't fit, and the jump is almost never taken. Each line
  with a check gets one stub at the end of the file, `movl $N, %edi` and
  `jmp .Lmx_overflow`, an error helper like `.Lmx_div_zero`. Storing into
  a smaller int is checked by `gen_fits()`: the value is sign-extended
  from its width (`movsbl`, `movswl`, `movslq`) into `%r10` and compared
  with itself, so a value that changes didn't fit. It covers `i8` and
  `i16` variables, fields, parameters and results
  (`gen_settle()`), their unsigned forms (`movzbl`, `movzwl`, `movl`), an `i64` turned into an `i32` (`convert()` in
  `gen_util.c`) or put into a collection, or used as an index, a range's end or a size
  (`gen_num32()`), and `i32(d)`
  (`cvttsd2si` gives the smallest i64 for an `f64` too big, which
  `cmpq $1` catches as an overflow). Inside `wrap(...)` the global
  `wrapping` is above 0 and none of this is written; `may_wrap()` also
  lets a `wrap(...)` value be stored in a smaller int. The results of C
  functions are only narrowed (`gen_narrow()`), not checked: C gives
  them back that way.

## Conditions

A condition never makes a `1` or `0` first when it can jump directly
(`gen_branch()`): `if n < 2` is one `cmpl` and one jump, and `&&`, `||`
and `!` become jumps between the parts. Each statement then is:

```text
if <cond> {               <jump to .Lif_else_N if cond is false>
    <then>                <then>
} else {                  jmp .Lif_end_N
    <else>            .Lif_else_N:
}                         <else>
                      .Lif_end_N:

chase <cond> {        .Lchase_top_N:
    <body>                <jump to .Lchase_end_N if cond is false>
}                         <body>
                          jmp .Lchase_top_N
                      .Lchase_end_N:
```

`stop` is a `jmp` to the innermost loop's end label, and `skip` to its
`top` (chase) or `next` (repeat) label; `loops[]` lists the loops the
generator is inside. Before jumping, they free what the loop's body made
(see [Freeing](#freeing-texts-and-collections)).

## Loops

[`gen_loops.c`](../../src/compiler/gen_loops.c) writes both kinds of
`repeat`.

**Over a range**, `repeat i in [a..b] by s` keeps the counter and three
hidden slots (the end, the step size, the direction), computed once:

```text
    i = a;  end = b;  size = |s|;  up = (s >= 0)
    ..b):   end = end - 1  (down: + 1)
    [a..:   done if i is already past the end
    (a..:   jmp .Lrepeat_next_N  ## a itself is stepped over
.Lrepeat_top_N:
    <body>
.Lrepeat_next_N:                 ## skip jumps here
    if up:   done if i >= end, or if end - i < size
             i = i + size
    else:    done if i <= end, or if i - end < size
             i = i - size
    jmp .Lrepeat_top_N
.Lrepeat_end_N:                  ## stop jumps here
```

The distance to the end is compared as an unsigned number *before*
stepping, so the counter never passes the end and can't overflow, even
for `[0..2147483647]`. Without `by`, or with a step written as a number, only the
code for the known direction is written; `repeat i in [0..n)` with `i` in a
register steps with just `cmpl`, `jge` and `incl`.

**Over a collection**, `repeat x in t` asks the runtime for the next
element each round (`mx_walk`, or `mx_walk_any` when the elements are
texts), with a hidden slot for the position. `mx_walk_start` and
`mx_walk_end` around the loop tell the runtime a loop is going through the
collection, so it keeps every key in its place meanwhile (see
[Runtime library](runtime.md#atlas)). Over a text, `mx_walk_text` gives one
character at a time. Over a [scroll](runtime.md#scrolls), `mx_scroll_walk`
reads the next line into the loop's text; there is no position slot, since
the file keeps its own place. When `t` is in an element (`g[i].path`), its
address is kept in a second hidden slot and borrowed until the loop is
done (`stop` and `return` give it back too).

## Route

[`gen_route.c`](../../src/compiler/gen_route.c) writes `route`. The
parser ([`parse_route.c`](../../src/compiler/parse_route.c)) has already
checked the values (fixed, no overlaps) and put them in `route_items[]`;
each arm is a `STMT_ARM` statement reached only through its route.

The subject is worked out once into `%eax` (`%rax` for an `i64`).
Then the values, sorted, become one of two dispatches:

- **A jump table** when there are at least 4 values or ranges, all
  within 1024 numbers, and at least half of those numbers belong to an
  arm. Each entry is 4 bytes in `.rodata`: the distance from the table to
  the arm's code, so the program can be loaded anywhere (PIE):

  ```text
      subl $lo, %eax              ## 0 for the lowest value
      cmpl $(hi - lo), %eax
      ja .Lroute_else_N           ## below lo wraps to a big unsigned number
      leaq .Lroute_table_N(%rip), %rdx
      movslq (%rdx,%rax,4), %rax
      addq %rdx, %rax
      jmp *%rax
  ```

- **A chain of compares** otherwise, and always for an `i64`: `cmpl`
  and `je` per value; a range `[lo..hi]` is one unsigned compare,
  `leal -lo(%rax), %edx`, `cmpl $(hi - lo), %edx`, `jbe`.

A text route calls `mx_route_text` with the subject and a table of its
values (each a pointer to the `"..."` in `.rodata` and its length, in
`.data.rel.ro` because the loader fills in the addresses). It gives the
value's place, or `-1`, and frees a text made for the route; that number
is then dispatched like an int route's.

Each arm ends with a jump past the others, to `.Lroute_end_N`, so exactly
one runs; the else block (maybe empty) is at `.Lroute_else_N`.

## Calls

[`gen_call.c`](../../src/compiler/gen_call.c) writes calls.

**A cell** follows the C calling convention for whole numbers: arguments
1 to 6 in `%rdi`, `%rsi`, `%rdx`, `%rcx`, `%r8`, `%r9`, the result in
`%rax`. Each argument is computed and pushed first, then they are all
popped into their registers, so an argument that holds another call can't
overwrite one computed before it:

```text
add(1, square(2))            movl $1, %eax
                             pushq %rax
                             movl $2, %eax
                             pushq %rax
                             popq %rdi
                             call mxc_square     ## square(2) -> %eax
                             pushq %rax
                             popq %rsi           ## 2nd argument
                             popq %rdi           ## 1st argument
                             call mxc_add
```

From the 7th argument on, the arguments go on the stack, as in C: the
registers are loaded from the pushed values without popping them, then
`gen_stack_args()` pushes arguments 7, 8 ... again, last first, so the
7th sits right above the return address, with 8 bytes of padding before
them when `%rsp` would not be a multiple of 16 at the call. The cell's
prologue copies them from `16(%rbp)`, `24(%rbp)` ... into their slots
(`gen_stack_param()` in `gen_stmt.c`), so they are ordinary variables
like the others. After the call, the caller drops them all.

Between Monorax cells, an `f64` travels in an ordinary register as the 64
bits of its double, and a collection as its address (shared). A text goes
one of two ways, decided per parameter (`is_lent()` in `types.c`):

- **Lent**, when the cell never gives the parameter a new value (no `=`
  or `scan` on it; the parser marks those in `Function.changed_params`).
  A text never changes, so the cell can read the caller's text: a
  variable's text is passed as it is, with no copy. A text made for the
  call (a `"..."`, `a + b`, a result) stays on the stack during the call,
  and the caller frees it afterwards. The cell doesn't free a lent text,
  and `return t` of one returns a copy.
- **Given**, when the cell changes the parameter: it gets a text of its
  own (a variable's is copied with `mx_text_copy`) and frees it at the end.

One case is copied even for a lent parameter: `f(t, scan(t))`, where a
later argument scans into the same variable (`scans_into()`), since the
cell must see `t` from before the `scan`. That copy is freed after the
call like a `"..."`.

**An element** passed to a cell (`f(t[i])`, or a collection in it) belongs
to `t`, which frees it when the cell takes it out. `borrow_element()`
therefore calls `mx_borrow` on it before it is pushed, and
`mx_give_back` after the call (see
[Borrowed elements](runtime.md#borrowed-elements)). A whole variable, or a
field of one, needs none of this: it stays the same object for as long as
its owner's block runs.

**The runtime library** is called the same way, through
`gen_runtime_call()`, which also keeps the stack aligned. Its functions
often take, after their arguments, a flag saying which arguments are
temporary texts it should free, and the line number for runtime errors.

### Cells as values

A cell value is the address of the cell's code: `leaq mxc_square(%rip),
%rax`, kept in an 8-byte slot like a collection's address. A call through
one (`EXPR_CALL` with `value` -(v + 1), `gen_value_call`) passes the
arguments as for any cell (at most 6, all in registers) and ends with
`call *%r11`. An extern cell used as a value is reached through a wrapper,
`mxv_<name>` (`gen_value_wrappers`), which is called like a Monorax cell:
it moves float arguments from the integer registers into `%xmm0` ..., moves
the others down into the registers C expects, calls the C function and
puts the result back in `%rax`. So the caller never needs to know which
kind of cell it got.

A collection or shape argument that isn't a variable (`f([1, 2])`,
`show(derive(p))`) is made for the call, shared with it, and freed right
after it, the way a text made for a lent parameter is.

### Calling C functions

An `extern cell` is called with C's full convention, the System V x86-64
ABI (`gen_extern_call()`):

1. Each argument is computed and pushed. A text is turned into its C
   string with `mx_text_chars`; a temporary text is pushed a second time,
   to be freed after the call.
2. The registers are loaded from the stack: whole numbers and strings into
   `%rdi`, `%rsi`, `%rdx`, `%rcx`, `%r8`, `%r9` in order, floats into `%xmm0`
   to `%xmm7`. Whole numbers and strings past the 6th and floats past the
   8th go on the stack in the order they are written (`gen_stack_args()`).
3. `%al` is set to the number of `%xmm` registers used, which variadic
   functions like `printf` need.
4. `call name@PLT`, through the procedure linkage table, so the C library
   is found when the program starts.
5. The result is taken as Monorax keeps it: an `f64` is in `%xmm0`, a flag
   is turned into `0` or `1`, a small int is cut to its width, and a text
   (`char *`) is copied into a new text (`mx_text_from_c`).
6. The temporary texts are freed, and the pushed values dropped.

## Texts

A `"..."` with values in it is built at run time: an empty text is made
(`mx_new`), kept in a hidden slot while the values are computed (they may
call cells), and the parts are added one by one. Plain parts come from
`.rodata`; values go through the runtime with their options:

```text
print("n = ${n|x|4}")      movl $4, %edi              ## an empty text
                           movl $0, %esi
                           movl $0, %edx
                           call mx_new@PLT
                           movq %rax, -16(%rbp)       ## hidden slot
                           movq -16(%rbp), %rdi
                           leaq .Ltext_0(%rip), %rsi  ## "n = "
                           movl $4, %edx
                           call mx_text_add@PLT
                           movl %ebx, %eax            ## n (in a register)
                           movslq %eax, %rax
                           movq %rax, %rsi
                           movq -16(%rbp), %rdi
                           movl $16, %edx             ## hex
                           movl $4, %ecx              ## width 4
                           movl $0, %r8d              ## no zero padding
                           movl $32, %r9d             ## a 32-bit int
                           call mx_text_add_int@PLT
```

A text without values is made in one call (`mx_text_from`). `gen_text()`
writes any text expression and says whether the result is **temporary**
(a new text that must be freed after use) or **borrowed** (a variable's
own text). The code that uses it passes that on to the runtime, which
frees temporaries when it is done with them. `t = t + a + b` is special:
it appends to `t`'s own text in place (`mx_text_append`, whose room
doubles), so building a text in a loop takes time in proportion to its
length.

## Orbit variables and order

The generator computes the right side of an operator first when that is
faster (`gen_operands()`): a number or local variable on the left can be
read afterwards, because nothing in between can change it. A call can
change an orbit variable, though, or what is in a collection or shape, so
when the left side reads one of those and the right side calls something
(`left_first()`, with the walkers `may_change()` and `has_call()`), the
left side goes first, as written. The same rule holds for i64s
(`gen_binary64()`) and floats (`gen_binary_dec()`). A text or shape stays
at its address when it changes, and one in an element may even be freed,
so `gen_kept()` copies it when something worked out after it makes a call:
for `+` and comparisons, the arguments of the text functions and of C
functions, and a key before its value. It also holds for `g[f()]` and
`g[f():]`. `x = x + e` and `t = t + e` are only done
in place when `e` can't change `x`, and an orbit text is never lent to a
cell.

## Shapes and fields

A shape is on the heap, like a collection, and a variable holds its
address. Field `k` is at `16 + 8 * k` from that address (the runtime's
`MxShape`): an int, an `i64`, an `f64`'s bits, or the address of a text,
collection or shape of the shape's own, never NULL.

A field is a path variable (see [the parser](parser.md#shapes-and-fields)),
and `where(v)` gives every variable's operand. For a path it calls
`path_where()` in [`gen_shape.c`](../../src/compiler/gen_shape.c), which
writes the code that finds the place right before the instruction that
uses it (through `gen_out`, the file being written):

- **Fields only** (`e.pos.x`): a load of the root into `%r11`, one load
  per shape on the way, and the operand `24(%r11)`. Nothing else uses
  `%r11`, so no value in another register is touched.
- **Through an element** (`t[i].x`): the registers that may hold a value
  (`%rax`, `%rcx`, `%rdx`, `%rsi`, `%rdi`, `%r8`, `%r9`, `%xmm0`,
  `%xmm1`) are saved on the stack, the key is worked out, `mx_place()`
  finds the element (and adds an atlas key that is missing), and the
  place ends up in `%r11` with the registers back as they were.

Because a path's operand is only valid right away, `simple_operand()`
never gives one for a path (it would be used after other code ran), and
`x = x + e` is not done in place for a field.

Making a shape (`gen_new_shape()`) calls `mx_shape_new()` with the
shape's table, keeps the address in the node's hidden slot, and sets each
named field with `mx_shape_put()`. `gen_shape()` gives a shape's address
and whether it is fresh (made here, a cell's result, `pull`), which the
code using it must free or keep: `Point p = q` copies (`mx_shape_copy`),
`Point p = f()` keeps; `p = q` copies into the same shape
(`mx_shape_assign`, so whoever shares `p` sees the change). The shape
tables (`gen_shape_data()`) are the runtime's `MxShapeInfo` and
`MxField`, in `.data`: names, field kinds, start values.

## Freeing texts and collections

Texts and collections are freed at a point known while compiling:

- **Each block frees what it made.** While generating code, `owned[]`
  lists the text and collection variables declared so far, innermost
  block last. At a block's `}`, `gen_block()` frees the ones that block
  added (`mx_free`).
- **Leaving early.** `stop` and `skip` first free everything made inside
  the loop's body (`Loop.owned_height`); `return` frees everything the
  cell made, and ends any `repeat` walks first.
- **Handing over.** `return t`, where `t` is the cell's own text or
  collection, skips freeing `t` and gives its address to the caller, who
  now owns it. Returning a parameter returns a copy, because the caller
  still owns the original.
- **Results nobody keeps** (a call used as a statement, a result printed
  directly) are freed straight away.
- **`dump x`** calls `mx_free` and puts 0 in the variable's slot.
  `mx_free` leaves 0 alone, so the end of the block can still free it: no
  code has to know whether the `dump` ran. `x = value` after a `dump` is
  made like a declaration, or, when only some ways to it dumped `x`, first
  puts an empty value in a slot that is 0 (`gen_renew()`). A `hold`
  variable isn't in `owned[]`, so only `dump` frees it.
- **A collection variable keeps its address.** `t = other` copies the new
  elements into `t` (`mx_assign`) instead of pointing `t` at a new
  collection, so a cell that shares `t` still sees the right one.

`monorax --check-memory` builds a program with AddressSanitizer, which
reports anything never freed, freed twice or used after being freed.

## Making the code fast

The generator stays simple (one value in `%eax` at a time), but avoids
what costs the most:

- **Constants are worked out while parsing** (`fold()`), so `60 * 60` is
  `3600` in the code.
- **Numbers and variables are used in place** (`gen_operands()`) instead of
  being pushed and popped.
- **Dividing by a number never uses `idiv`**, which takes 20–40 cycles: by
  a power of two it is a shift, by any other number a multiplication by a
  "magic number" and a shift (`gen_divide_by_constant()`, from *Hacker's
  Delight*, chapter 10).
- **Conditions jump directly** (`gen_branch()`).
- **`x = x + e` changes `x` where it is** (`gen_update_in_place()`):
  `i = i + 1` is `addl $1, %ebx`.
- **Registers** for the busiest variables (see [Registers](#registers)).
- **Collections of ints keep their own runtime functions** (`mx_get`,
  `mx_set` ...); only collections with texts use the general `mx_*_any`
  ones.
- **A text a cell only reads is lent, not copied** (see [Calls](#calls)):
  passing a 1 KB text to a small cell 5 million times takes 0.35 s
  instead of 0.74 s.
- **`t = t + x` appends in place** (`gen_text_append()`, see
  [Texts](#texts)).

On the benchmarks these make number-heavy code 1.2 to 2.8 times faster than
the plain generator, between `gcc -O0` and `gcc -O2`.

## Changing the code generator

A change to the generator must not change what programs do: compile a
set of programs with the old and the new compiler and compare what they
print. A change that only moves code around should leave the generated
assembly byte for byte the same.
