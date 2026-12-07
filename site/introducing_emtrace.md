---
id: introducing_emtrace
aliases:
  - emtrace
tags:
  - C
  - C++
  - Rust
  - embedded
code:
  c:
    header_link: https://github.com/Gizzzzmo/emtrace/blob/c_v0.5.0/c/include/c/include/
    header_link_run: https://raw.githubusercontent.com/Gizzzzmo/emtrace/refs/tags/c_v0.5.0/c/include/c/include/
    run_args: "{options: '-std=gnu99 -O1', run: true}"
  cpp:
    header_link: https://github.com/Gizzzzmo/emtrace/blob/c_v0.5.0/c/include/cxx/include/
    header_link_run: https://raw.githubusercontent.com/Gizzzzmo/emtrace/refs/tags/c_v0.5.0/c/include/cxx/include/
    run_args: "{options: '-std=c++20 -O1', run: true}"
  rss: feed.xml
  tag_template: ./templates/technical-blog-tags.jinja2
description: I made a small logging/tracing library for C, C++, and Rust, designed for embedded applications.
extra_config:
  source_path: site/introducing_emtrace.md
title: Introducing emtrace
---

Embedded systems are usually highly resource-constrained in some combination of
bandwidth, compute, and memory. Failures due to embedded software bugs can also
be very hard to debug, unless diagnostic data and channels for retrieving that
data are carefully planned for in the design of, not just a particular firmware,
but the entire system.

Beyond logging for non-functional purposes often only being an afterthought, the
need for careful planning comes from the fact that collection of diagnostics
competes for the same scarce resources that the software requires just to
function. So one has to be very meticulous about how much one can afford to log,
what to log, how to make it accessible, and how to make it usable (API-wise from
the programmer's perspective).

# Logging with printf

The most basic form of logging, whether in an embedded system or not, is to use
plain old `printf`. If a certain thing happens in your program that you are
interested in you serialize that information to human readable text, and output
it... somewhere (let's just do stdout for now):

```c {run=compiler_explorer}
#include <stdio.h>

int main() {
    const char* sensor = "bme280";
    int temperature = 42;

    printf("%s: temperature=%d C\n", sensor, temperature);
    return 0;
}
```

Then you go one step further and introduce different log levels, corresponding
to how much detail to output (and probably also make this log level configurable
at runtime with cli flags, or environment variables).

```c {run=compiler_explorer}
#include <stdio.h>
#include <stdarg.h>

typedef enum {
    LOG_ERROR,
    LOG_WARN,
    LOG_INFO,
    LOG_DEBUG,
} log_level_t;

static log_level_t log_level = LOG_INFO;

static void log_message(log_level_t level, const char* fmt, ...) {
    static const char* const level_names[] = {
        "ERROR", "WARN", "INFO", "DEBUG",
    };

    if (level > log_level) {
        return;
    }

    printf("[%s] ", level_names[level]);

    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
}

int main() {
    log_message(LOG_INFO, "Temperature: %d C\n", 42);
    log_message(LOG_DEBUG, "Sensor raw value: %d\n", 1234);
    log_message(LOG_ERROR, "Sensor read failed\n");
    return 0;
}
```

Every popular language has tons of logging libraries that take care of the
boilerplate for this kind of pattern for you, but underneath it all there still
is always just some kind of printf-style string formatting going on.

The problem is, this formatting incurs several costs, that can often be too high
for embedded environments to bear:

- the serialization of format arguments to text takes valuable processor cycles,
  restricting how much one is able to log without fatally degrading performance
- the amount of log-bytes required to make the output human readable, is quite
  wasteful relative to how much *actual* information it contains
- at least in C/C++ the default printf-implementation (if one is available at
  all) usually brings in a lot of code and requires dynamic memory management,
  which is often avoided entirely in embedded systems for memory safety reasons
  (although [this](https://github.com/eyalroz/printf) is a very nice small, and
  heap-free printf implementation)

# Emtrace

emtrace is the little library I made as my solution to this. If you know about
the Rust crate [defmt](https://docs.rs/defmt/latest/defmt/), it uses
fundamentally the same "**de**ferred **f**or**m**a**t**ting" approach, but it
has a C, C++, *and* Rust implementation (and all three can interoperate).

In C basic usage looks like this:

```c {run=compiler_explorer}
#include "emtrace/emtrace.h"

EMTRACE_MAGIC();

int main() {
    // On Windows only also call this
    // emtrace_init_stdout_win();

    EMTRACELN("Hello from emtrace!");

    int a = 1;
    int b = 1;

    EMTRACELN_F("{} + {} = {}", VAL(int, b), VAL(int, b), VAL(int, a+b));
    return 0;
}
```

The premise is this: emtrace only logs the format arguments as raw bytes in
their native memory representation, meaning:

- serialization is mostly nothing more than a simple `memcpy`
- the format string is neither part of the log stream, nor does it even have to
  be part of the shipped binary itself

So why is there a format string at all?

When compiling the example above, the `EMTRACE` macros all put some special
information into the binary, among which are both of the format strings. And
using this information, a small parser tool (written in python, install with
`pip install emtrace`) can decode the trace-bytestream produced at runtime.

Assuming the above code is in main.c:

```bash
gcc main.c -o main
emtrace run main
```

You should get:

```
Hello World!
1 + 1 = 2
```

By default this example's compiled executable outputs the raw log to stdout, so
you can also run it directly, maybe piping to a file, and then decode the file
to produce the same output:

```bash
./main > raw-log
emtrace run main -i raw-log
```

Notice how `run` still requires the executable as its first argument, since it
contains the necessary data to decode the raw log. More precisely this data is
stored in a dedicated "section" of the executable.

For supported executable formats (native binaries on Linux, Windows, and Mac-OS
should all work) the cli tool also allows you to extract this data into a
separate file, and remove it from the original executable completely, at which
point it will still run:

```bash
emtrace export main -o format-data.json
emtrace strip main
./main > raw-log
emtrace run format-data.json -i raw-log
```

# Stdout? What stdout?

Ok, cool but how is someone supposed to use something that outputs to stdout in
a deeply embedded MCU?

The output channel is, in fact, completely customizable, although doing so
(particularly in C) is a little involved. I have yet to write a detailed
tutorial for how to do it. Broadly speaking there are two ways:

1. Define your own macro(s) to replace `EMTRACE` (and `EMTRACELN`, and
   `EMTRACE_F`, etc.). The header contains helper macros `EMT_TRACE_F`, and
   `EMT_TRACE_F_FORWARD` for this purpose, and indeed the default macros are
   also just wrappers around them. Through these one can customize several
   things when emitting a trace - one of which being the output channel. For
   now, if you need more info, see the
   [doc comments in the header](https://github.com/Gizzzzmo/emtrace/blob/180c64dcadf178698179557b235b5e5b93b3aa2d/c/include/c/include/emtrace/emtrace.h#L662)
   and
   [this small example](https://github.com/Gizzzzmo/emtrace/blob/180c64dcadf178698179557b235b5e5b93b3aa2d/c/examples/demo_socket.c)
   where the output data is passed through a network socket to any client who
   connects.

2. Replace `EMTRACE_MAGIC()`. In the example [[#emtrace|above]] its job is
   twofold: First it defines a special "magic" global variable (forward declared
   [in the header](https://github.com/Gizzzzmo/emtrace/blob/180c64dcadf178698179557b235b5e5b93b3aa2d/c/include/c/include/emtrace/emtrace.h#L227))
   that lands in the `.emtrace` section of the executable, and tells the python
   tool how to decode the bytes emitted whenever something is logged. Secondly,
   it defines four special global `emt_default_` functions which are called by
   the default `EMTRACE` macro. These too are
   [forward declared](https://github.com/Gizzzzmo/emtrace/blob/180c64dcadf178698179557b235b5e5b93b3aa2d/c/include/c/include/emtrace/emtrace.h#L219).
   So instead of doing `EMTRACE_MAGIC()` you would have to

   - create the magic global variable (with the correct name, and section
     attribute):
     `EMT_DEFAULT_ATTR emt_magic_t g_emt_default_magic = EMT_MAGIC(...);`
   - define these four special function

   For now you will have to infer the exact role of each function - and of the
   arguments to `EMT_MAGIC()` - by just looking at the header (although
   obviously AI can make that significantly easier these days).

The advantage of the second method is that by defining your own magic variable,
and special functions *just once*, all logging calls via the default macros will
just use those no matter where the callsite is (i.e. could also come from an
outside pre-compiled library).

The disadvantage is that the function calls hidden behind the macro evaluation
will only resolve at link time, which can often mean less optimized code
generation. Also there are some things beyond the output channel that can only
be customized at the logging callsite.

# Format Arguments

In the initial example the format arguments were three `int`s. It is possible to
log any value of a primitive type using `VAL` in the same way. Note, though,
that the *literal name* of the type must currently be one of a set of common
type names from the C standard library. So e.g. custom `typedef`ed identifiers
won't be decodable by the cli tool, even though the code compiles:

```c {run=compiler_explorer}
#include "emtrace/emtrace.h"
#include <stdint.h>
#include <stddef.h>

EMTRACE_MAGIC();

int main() {
    // more primitive types
    EMTRACELN_F("double: {}, float: {}, pointer: {}",
        VAL(double, 3.14),
        VAL(float, 2.71),
        VAL(void*, NULL),
    );

    uint8_t x = 10;
    int16_t y = 12;
    size_t z = x + y;

    // these are all fine, and will decode correctly
    // to `10 + 12 = 22`
    EMTRACELN_F("{} + {} = {}",
        VAL(uint8_t, x),
        VAL(int16_t, y),
        VAL(size_t, z)
    );

    typedef int my_int_t;

    // this will compile and run, but the decoder
    // won't recognize what type has been logged.
    EMTRACELN_F("My int is {}", VAL(my_int_t, 10));

    return 0;
}
```

In addition to primitive types you can also log arrays / sequences of them, as
well as strings:

```c {run=compiler_explorer}
#include "emtrace/emtrace.h"

EMTRACE_MAGIC();

int main() {
    int arr[] = {1, 2, 3, 4, 5};

    EMTRACELN_F("My array: {}", ARR(int, arr));
    EMTRACELN_F("Slice of my array: {}", STS(int, &arr[2], 2));
    int slice_len = 3;
    EMTRACELN_F("Slice of my array: {}", SLC(int, &arr[2], slice_len));

    const char* str = "string";
    EMTRACELN_F("A {}", STR(str));

    return 0;
}
```

The decoded log for this program would be:

```text
My array: [1, 2, 3, 4, 5]
Slice of my array: [3, 4]
Slice of my array: [3, 4, 5]
A string
```

Regarding the different ways of logging sequences: `ARR`, `STS`, and `SLC` all
require the type of individual sequence elements as the first argument. `ARR`
then takes an array of that type, while `STS`, and `SLC` both take a *pointer*
to the type together with a length. The difference between these two is that the
length given to `STS` must be known *at compile time* (`STS` is supposed to
stand for "**st**atic **s**lice"), while the length given to `SLC` may be
computed at runtime.

I'm working on being able to log structs in C as well, something which is
already possible using [[#c|the C++ implementation]].

# Formatting Syntax

The format string, and the format arguments are combined using python's
[`str.format`](https://docs.python.org/3/library/stdtypes.html#str.format)
function, where a pair of curly braces `{}` indicate a format argument
placeholder, and inside the curly braces we can set format specifiers to affect
how the value ends up being displayed. The syntax inside the braces is described
in the
[Format Specification Mini-Language](https://docs.python.org/3/library/string.html#format-specification-mini-language).

All integer-type format arguments are turned into python-`int`-objects. So the
format specification syntax matches those exactly. Some examples of what can be
done with them:

```c {run=compiler_explorer}
#include "emtrace/emtrace.h"

EMTRACE_MAGIC();

int main() {
    int a = 17;

    // refer to the same format argument multiple times
    EMTRACELN_F("a in hex={0:x}, octal={0:o}, binary={0:b}", VAL(int, a));

    // width, zero-padding, sign, and grouping
    EMTRACELN_F("padded={0:08x}, signed={0:+d}", VAL(int, a));
    EMTRACELN_F("grouped={0:,}", VAL(int, 1234567));

    // arguments can be referenced in any order
    EMTRACELN_F("{1} + {0} = {2}",
        VAL(int, a),
        VAL(int, 25),
        VAL(int, a + 25)
    );

    return 0;
}
```

The decoded output should be:

```text
a in hex=11, octal=21, binary=10001
padded=00000011, signed=+17
grouped=1,234,567
25 + 17 = 42
```

The same syntax applies to other argument types. Floating-point arguments become
python `float`s, for example, so they accept precision and alignment specifiers,
and `STR` arguments become python strings:

```c {run=compiler_explorer}
#include "emtrace/emtrace.h"

EMTRACE_MAGIC();

int main() {
    EMTRACELN_F("pi={0:.2f}, aligned={0:>10.2f}",
        VAL(double, 3.14159)
    );

    const char* name = "emtrace";
    EMTRACELN_F("right='{0:>10}', center='{0:^10}'", STR(name));

    return 0;
}
```

Expected output:

```text
pi=3.14, aligned=      3.14
right='   emtrace', center=' emtrace  '
```

Through the generic macros `EMT_TRACE_F`, and `EMT_TRACE_F_FORWARD` (those that
allow you to also [[#stdout-what-stdout|change the output channel]]), you can
actually switch to python's C-style `%` formatting. This might be preferable if
you want to replace existing `printf`s with `EMTRACE`. Although you would of
course still have to wrap the format arguments in `VAL`, or `STR` or whatever,
and add explicit type annotations.

# Beyond C

I also created implementations for Rust and C++20, both of which can interact
seamlessly with C. The default logging macro in both resolves through the same
C-linkage `emt_default_` functions, again with an option to also specify a
different output "sink". And their equivalents to `EMTRACE_MAGIC()` also
*create* these functions with C linkage, meaning one can link together object
files created from all three languages.

## C++

First off the C header can also be used in C++, as long as you have a compiler
that supports at least C++11. All the previous examples will work in exactly the
same way. However, if you have a compiler that supports at least C++20, you will
probably want to use
[the dedicated C++ header](https://github.com/Gizzzzmo/emtrace/blob/c_v0.5.0/c/include/cxx/include/emtrace/emtrace.hpp),
which makes several things more convenient.

In its `MTRACE` macro for example, the compiler can infer the types of all
arguments, custom type identifiers don't break decoding, options can be passed
without having to redefine the macro, you can make arbitrary types "traceable"
by specializing the `emt::Trace<T>` class template, and many STL types are
traceable by default. This is a small example:

```cpp {run=compiler_explorer}
#include "emtrace/emtrace.hpp"
#include <vector>

MTRACE_MAGIC();

struct Point {
    int x;
    int y;
};

// This makes `Point` traceable
template<>
struct emt::Trace<Point> : SimpleStruct<Point,
    EMT_MEMBER(Point, x),
    EMT_MEMBER(Point, y)
> {};

auto main() -> int {
    // On Windows only also call this
    // emt::init_stdout_win();

    MTRACELN("No annotations required: {} + {} = {}", 1, 1, 1 + 1);

    Point location{.x = 0, .y = 0};
    MTRACELN("My location: {}", location);

    std::vector<Point> points{};
    points.emplace_back(2, 3);
    points.emplace_back(10, 10);

    // vectors of traceable types are traceable
    MTRACELN("Some other points: {}", points);

    const char* str = "C";
    // use different formatter just once
    MTRACELN("%s style formatting.", str, emt::opt_c_style_fmt);
}
```

Everything that is possible in C has an analogue in C++20, so you really
shouldn't need the C header. To customize the output channel, for instance, you
would specialize the `emt::Sink<T>` class template. For details consult the
header and check out
[some of the examples](https://github.com/Gizzzzmo/emtrace/blob/c_v0.5.0/c/examples/cpp/demo_global_sink.cpp).

## Rust

For rust there is an [emtrace rust crate](https://crates.io/crates/emtrace) on
crates.io, that can be added to an existing rust project using
`cargo add emtrace`.

```rust
use emtrace::{magic, init, traceln};

fn main() {
    magic!(); // magic!
    init(&mut std::io::stdout().lock()).unwrap();
    traceln!("Hello World!");

    let a = 1;
    let b = 2;
    traceln!("{} + {} = {}", i32: a, i32: b, i32: a + b);
}
```

Relative to C it has similar advantages as the C++20 implementation, although
type annotations are still required, and making your own types traceable is, at
the moment, still more involved than in C++.

I have some improvements planned in this regard, so the interface should also be
considered a little more unstable. If you need a crate like this, and *only need
it to work in rust* you should probably prefer the aforementioned
[defmt](https://docs.rs/defmt/latest/defmt/).

# Diving Deeper

If you run just the proprocessor over the initial C example, you can see exactly
what the `EMTRACE` macro expands to, and at first it might seem like something
of an abomination. Using clang on linux just the first
`EMTRACELN("Hello from emtrace!");` line expands to roughly this:

```c
do {
    struct emt_fmt_info {
        unsigned char framing[14];
        emt_size_t record_size;
        emt_size_t endianness_probe;
        emt_size_t layout[7 + (0)];
        char fmt[sizeof("Hello from emtrace!"
                        "\n"
                        "")];
        char file[sizeof("/path/to/source.c")];
    };
     __attribute__((used, section(".emtrace"), aligned((1 << 8))))
    const static struct emt_fmt_info emt_info_unlikely_to_shadow = {
        {'E', 'M', 'T', 10,
         (unsigned char) offsetof(struct emt_fmt_info, record_size),
         (unsigned char) offsetof(struct emt_fmt_info, layout),
         (unsigned char) offsetof(struct emt_fmt_info, endianness_probe),
         (unsigned char) sizeof(emt_size_t), 3, 0, 'T', 'R', 'C', 'E'},
        sizeof(struct ),
        ((emt_size_t) 0x0706050403020100),
        {3,
         0,
         (0),
         offsetof(struct emt_fmt_info, fmt),
         ((emt_size_t) 1),
         offsetof(struct emt_fmt_info, file),
         9},
        "Hello from emtrace!"
        "\n"
        "",
        "/path/to/source.c",
    };
    emt_default_begin(
        (const void*) &emt_info_unlikely_to_shadow,
        (0),
        ((void*) 0)
    );
    emt_default_serialize_pointer(
        &emt_info_unlikely_to_shadow,
        emt_default_out,
        ((void*) 0)
    );
    emt_default_finish(
        (const void*) &emt_info_unlikely_to_shadow,
        (0),
        ((void*) 0)
    );
} while (0)
```

And the one that carries actual format format arguments looks even worse:

```c
do {
    struct emt_fmt_info {
        unsigned char framing[14];
        emt_size_t record_size;
        emt_size_t endianness_probe;
        emt_size_t layout[7 + (0 + 5 + 5 + 5)];
        char fmt[sizeof("{} + {} = {}"
                        "\n")];
        char type0[sizeof("int")];
        char type1[sizeof("int")];
        char type2[sizeof("int")];
        char file[sizeof("/path/to/source.c")];
    };
    __attribute__((used, section(".emtrace"), aligned((1 << 8))))
    const static struct emt_fmt_info emt_info_unlikely_to_shadow = {
        {'E', 'M', 'T', 10,
         (unsigned char) offsetof(struct emt_fmt_info, record_size),
         (unsigned char) offsetof(struct emt_fmt_info, layout),
         (unsigned char) offsetof(struct emt_fmt_info, endianness_probe),
         (unsigned char) sizeof(emt_size_t), 3, 0, 'T', 'R', 'C', 'E'},
        sizeof(struct emt_fmt_info),
        ((emt_size_t) 0x0706050403020100),
        {3,
         0,
         (0 + 1 + 1 + 1),
         offsetof(struct emt_fmt_info, fmt),
         offsetof(struct emt_fmt_info, type0),
         sizeof(int),
         ((emt_size_t) 0),
         0,
         0,
         offsetof(struct emt_fmt_info, type1),
         sizeof(int),
         ((emt_size_t) 0),
         0,
         0,
         offsetof(struct emt_fmt_info, type2),
         sizeof(int),
         ((emt_size_t) 0),
         0,
         0,
         ((emt_size_t) 0),
         offsetof(struct emt_fmt_info, file),
         13},
        "{} + {} = {}"
        "\n",
        "int",
        "int",
        "int",
        "/path/to/source.c",
    };
    emt_default_begin(
        (const void*) &emt_info_unlikely_to_shadow,
        (0 + sizeof(int) + sizeof(int) + sizeof(int)),
        ((void*) 0)
    );
    emt_default_serialize_pointer(
        &emt_info_unlikely_to_shadow,
        emt_default_out,
        ((void*) 0)
    );
    {
        int temp = (a);
        emt_default_out((const void*) &temp, sizeof(int), ((void*) 0));
    }
    {
        int temp = (b);
        emt_default_out((const void*) &temp, sizeof(int), ((void*) 0));
    }
    {
        int temp = (a + b);
        emt_default_out((const void*) &temp, sizeof(int), ((void*) 0));
    }
    emt_default_finish(
        (const void*) &emt_info_unlikely_to_shadow,
        (0 + sizeof(int) + sizeof(int) + sizeof(int)),
        ((void*) 0)
    );
} while (0)
```

How could this ever be efficient? Well the first thing to realize is that the
bulk of both code snippets - everything before `emt_default_begin` - is not
executed at runtime at all. It's just a `typedef`, and then a definition of a
static variable of the type-just-defined. In C static and global variables are
always initialized at compile time.

This particular variable is put into the `.emtrace` section using the
GNU-specific `__attribute__((section()))` syntax. And it's constructed carefully
so it contains all the information - in a particular structured
[format](https://gizzzzmo.github.io/emtrace/docs/docs_v0.1.0/) - that the
`emtrace` cli tool uses to decode the raw bytes that are emitted thereafter
through the `emt_default_` functions.

For example, in the latter macro expansion, you can see that the types of the
format arguments appear as strings `"int", "int", "int"` in the contents of the
variable. The decoder works with just the data in the `.emtrace` section - it
doesn't require the executable to have been compiled with any kind of debug
information. So from those `"int"`s it knows that these are signed integers, but
it also has to understand how many bytes they take up, since this can vary
between architectures, so if you look carefully you will notice `sizeof(int)`
also appears three times.

Here is the part of the code again that *actually* runs:

```c
emt_default_begin(
    (const void*) &emt_info_unlikely_to_shadow,
    (0 + sizeof(int) + sizeof(int) + sizeof(int)),
    ((void*) 0)
);
emt_default_serialize_pointer(
    &emt_info_unlikely_to_shadow,
    emt_default_out,
    ((void*) 0)
);
{
    int temp = (a);
    emt_default_out((const void*) &temp, sizeof(int), ((void*) 0));
}
{
    int temp = (b);
    emt_default_out((const void*) &temp, sizeof(int), ((void*) 0));
}
{
    int temp = (a + b);
    emt_default_out((const void*) &temp, sizeof(int), ((void*) 0));
}
emt_default_finish(
    (const void*) &emt_info_unlikely_to_shadow,
    (0 + sizeof(int) + sizeof(int) + sizeof(int)),
    ((void*) 0)
);
```

What it does then depends, in general, on what those four `emt_default_`
functions do. I have [[#stdout-what-stdout|already told you]] that
`EMTRACE_MAGIC()` defines all four. These implementations do the following:

- `emt_default_serialize_pointer` serializes, and writes *just a pointer* to the
  static format info variable to stdout - no *contents* of that variable are
  ever touched
- `emt_default_out` writes the bytes of temporary variables that have been
  assigned the expressions passed as format arguments (in this case `a`, `b`,
  and `a + b`)
- `emt_default_begin` and `emt_default_finish` lock and unlock stdout, so if
  multiple threads are trying to log something at the same time the bytes
  inbetween don't interleave.

From this it hopefully becomes clearer what is actually written to stdout, and
how the cli tool is able to reconstruct the intended log messages from it. In a
loop it

- reads the pointer bytes
- uses those to locate the format info variable in the `.emtrace` section
- based on the format info for the log message, turns the next few bytes into
  one python object per format argument
- calls the formatter with the string from the format info, and the python
  objects that were just constructed

This decoding process can be fragile: If the bytestream is emitted through an
unreliable connection instead of via stdout, having just a single byte be
corrupted or dropped can desynchronize the entire decoding process. For example
if the decoder can't correctly match pointer bytes to a format info variable, it
doesn't know how many of the following bytes belong to format arguments, and
thus doesn't know when the next pointer bytes start.

What we would like is some way of *framing* our bytestream, i.e. turning it into
packets, where one packet corresponds to exactly one log message. And the
decoder should always be able to resynchronize to the next packet boundary, if
one packet's content was corrupted.

## COBS

Just like [defmt](https://docs.rs/defmt/latest/defmt/) does by default, emtrace
can be configured to use the
[COBS encoding](https://www.stuartcheshire.org/papers/COBSforToN.pdf) for packet
framing. COBS frames data by putting in a delimiting null-byte after each
packet, and inbetween encodes each packet's payload in such a way that it
*doesn't* contain any null bytes. This internal encoding is a little more
intelligent than using a simple escape-byte, which could double the size our
encoded payload if the original data consisted of only null-bytes. For more
details also see
[the Wikipedia page](https://en.wikipedia.org/wiki/Consistent_Overhead_Byte_Stuffing).

To use COBS encoding in C, instead of `EMTRACE_MAGIC()` one can write
`EMTRACE_MAGIC_COBS()` which both defines the `emt_default_` functions to encode
data as cobs before writing to stdout, and tells the decoder, via the contents
of the created magic `.emtrace`-section variable, that the bytestream is
COBS-encoded.

```c {run=compiler_explorer}
#include "emtrace/emtrace.h"

EMTRACE_MAGIC_COBS();

int main() {
    // On Windows only also call this
    // emtrace_init_stdout_win();

    EMTRACELN("Hello from emtrace!");

    int a = 1;
    int b = 1;

    EMTRACELN_F("{} + {} = {}", VAL(int, a), VAL(int, b), VAL(int, a+b));
    return 0;
}
```

In C++ you can pass the `emt::Cobs` sink adapter to achieve the same effect:

```cpp {run=compiler_explorer}
#include "emtrace/emtrace.hpp"

MTRACE_MAGIC(emt::Cobs{});

auto main() -> int {
    // On Windows only also call this
    // emt::init_stdout_win();

    MTRACELN("Hello from emtrace!");

    int a = 1;
    int b = 1;

    MTRACELN("{} + {} = {}", a, b, a + b);
    return 0;
}
```

And in the current Rust implementation this is the simplest way to achieve the
same thing:

```rust
use emtrace::{CobsConsumer, expect, init, magic, traceln};

fn main() {
    magic!(.cobs);

    let mut sink = CobsConsumer::new(std::io::stdout().lock());
    init(&mut sink).unwrap();
    drop(sink);

    traceln!("Hello from COBS Rust!");
    traceln!("{} + {} = {}", i32: 2, i32: 3, i32: 5);
}
```
