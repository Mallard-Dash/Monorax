# Call C functions

Monorax programs are linked with the C library (libc) and the math library
(libm), so the thousands of functions in them are one declaration away.
This guide shows how to declare and call them, and what to watch out for.

## Declare, then call

An `extern cell` is a cell's header without a body. Its name is the C
function's name, and its types say how values are passed:

```
extern cell i32 abs(i32 n);
extern cell f64 hypot(f64 x, f64 y);
extern cell i32 strlen(text s);
extern cell text getenv(text name);

cell i32 main() {
    print(abs(-5));
    print(hypot(3.0, 4.0));
    print(strlen("Monorax"));
    print(getenv("MONORAX_NOT_SET") == "");
}
```

```output
5
5.0
7
1
```

After the declaration, the function is called like any cell, from
anywhere in the file, and from other files through `fetch`
(`mylib.getenv("HOME")`).

## How types are passed

| Monorax | C | Notes |
|---|---|---|
| `i32` | `int` | |
| `u32` | `unsigned`, `uint32_t` | |
| `u8`, `u16`, `u64` | `unsigned char`, `unsigned short`, `size_t` or `uint64_t` | a result is cut to that size |
| `i8`, `i16` | `char`, `short` | a result is cut to that size |
| `i64` | `long`, `size_t`, `time_t`, a pointer kept as a number | |
| `f64` | `double` | passed in the floating-point registers |
| `f32` | `float` | turned into a C `float` for the call; a function with `...` (like `printf`) wants an `f64` |
| `flag` | `int` used as yes/no | a result is turned into `0` or `1` |
| `text` | `const char *` | a parameter gets the text's characters; a result is copied into a new text, and `NULL` gives `""` |

Collections, `f8` and `f16` can't go to C (`ERROR 28`), and an `extern cell` can't have
a body or be called `main`.

## Translate a C prototype

Take the prototype from the function's manual page (`man 3 usleep`) and
replace each C type:

| C prototype | Monorax declaration |
|---|---|
| `int usleep(useconds_t usec);` | `extern cell i32 usleep(i32 usec)` |
| `int system(const char *command);` | `extern cell i32 system(text command)` |
| `char *getenv(const char *name);` | `extern cell text getenv(text name)` |
| `double hypot(double x, double y);` | `extern cell f64 hypot(f64 x, f64 y)` |
| `time_t time(time_t *t);` | `extern cell i64 time(i64 t)`, called as `time(0)` |
| `int isatty(int fd);` | `extern cell flag isatty(i32 fd)` |
| `void srand(unsigned seed);` | `extern cell i32 srand(i32 seed)` (ignore the result) |

## Things to watch

- **Monorax trusts the declaration.** C has no way to check it: a wrong
  type or number of parameters makes the call misbehave while the program
  runs, as in C.
- **`void` functions** are declared as giving an `i32`; just don't use the
  result.
- **`printf` and other functions with `...`** work: declare exactly the
  arguments you pass, for example
  `extern cell i32 printf(text format, i32 n, f64 d)`. C's output and
  `print` share one buffer, so they appear in order.
- **Texts coming back are copied**, so they are safe to keep. Memory that
  the C function expects you to free (`strdup`) isn't freed.
- **Pointers and structs** aren't supported yet: functions that fill in a
  struct or a buffer (`read`, `stat`) can't be called. A pointer can be
  carried around as an `i64` when it only goes back to C.
- **At most 32 parameters**, as for any cell. Arguments that don't fit in
  registers (whole numbers past the 6th, floats past the 8th) go on the
  stack, the way C expects, so functions like `printf` with many values
  work.

## Wrap C in a library

A library can hide the C declarations behind cells that are easier to
use:

```text
## clock: waiting and the time.

extern cell i32 usleep(i32 microseconds)
extern cell i64 time(i64 t)

## Wait for ms milliseconds.
cell i32 wait(i32 ms) {
    return usleep(ms * 1000)
}

## Seconds since 1 January 1970.
cell i64 now() {
    return time(0)
}
```

Then `fetch clock` and `clock.wait(500)`. See
[Use and write libraries](libraries.md).

## How it works

The compiler calls an `extern cell` with C's own calling convention (the
System V x86-64 ABI): whole numbers and text pointers in `%rdi`, `%rsi`,
`%rdx`, `%rcx`, `%r8`, `%r9`, decimals in `%xmm0` to `%xmm7`, and `%al`
set to the number of decimals for variadic functions. The details are in
[Code generation](../development/codegen.md#calling-c-functions).
