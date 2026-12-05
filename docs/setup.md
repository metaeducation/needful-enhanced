---
layout: default
title: Setup
nav_order: 60
permalink: /setup
---

# Setting Up `NEEDFUL_CPP_ENHANCED`

There are only two moving parts:

- [`needful.h`][needful-h] for the normal header-only C experience
- [`needful-enhanced/`][needful-enhanced-repo] for the optional C++ checking layer

If you never define `NEEDFUL_CPP_ENHANCED`, you can stop at `needful.h`.
If you do define it, Needful expects the companion `needful-enhanced/`
directory to be present and compiled as C++11 or later.

## What Goes Where

The checked build is intentionally simple: keep `needful-enhanced/` **next to**
`needful.h` in your include tree. `needful.h` reaches the companion headers by
relative path:

```
your-project/
    include/
        needful.h               ← the single header
        needful-enhanced/       ← this repository (cloned here)
            needful-contra.hpp
            needful-casts.hpp
            ...
```

## Getting the Files

`needful-enhanced/` is a separate git repository. Put it beside `needful.h`
using whatever integration style fits your project:

**Clone directly:**
```sh
git clone https://github.com/metaeducation/needful-enhanced \
    path/to/your/include/needful-enhanced
```

**As a git submodule** (keeps it pinned to a commit):
```sh
git submodule add https://github.com/metaeducation/needful-enhanced \
    path/to/your/include/needful-enhanced
```

**Via CMake FetchContent:**
```cmake
include(FetchContent)
FetchContent_Declare(
    needful_enhanced
    GIT_REPOSITORY https://github.com/metaeducation/needful-enhanced
    GIT_TAG        main
    SOURCE_DIR     ${CMAKE_SOURCE_DIR}/include/needful-enhanced
)
FetchContent_MakeAvailable(needful_enhanced)
```

## Enabling the Enhancements

Once the companion directory is in place, opt in with one define before
including the header:

```c
#ifdef __cplusplus  // C builds alert if NEEDFUL_CPP_ENHANCED defined nonzero
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#include "needful.h"
```

That translation unit must be compiled as **C++11 or later**. Needful will
`#error` if you set the flag in a C build.

Checked builds also verify that `needful.h` and `needful-enhanced/` agree on
a shared compatibility version. If they drift apart, inclusion fails early
with a direct mismatch error instead of falling through to opaque template
errors.

## Customizing Runtime Assertions

Needful's internal runtime invariant checks go through `NEEDFUL_ASSERT(expr)`.
If you do nothing, `needful.h` falls back to the platform `assert()` by
including `<assert.h>` itself.

In enhanced C++ debug builds, `NEEDFUL_ASSERT(expr)` rejects expressions
convertible to `const char*`. This catches a bare string literal such as
`NEEDFUL_ASSERT("unexpected state")`, which is missing the idiomatic `!` to
negate the condition and would otherwise pass. To test a string pointer,
write `NEEDFUL_ASSERT(ptr != nullptr)`.

`NEEDFUL_ASSERT_MSG(msg)` requires an expression convertible to
`const char*` in enhanced C++ debug builds. Write
`NEEDFUL_ASSERT_MSG("unexpected state")` to report a failure with that
message. Plain C builds use the same macros without the compile-time type
guards.

If your project uses a custom assert implementation, define
`NEEDFUL_ASSERT_HOOK(expr, text)` before including `needful.h`. The hook
receives the condition to test and its diagnostic text.

```c
#define NEEDFUL_ASSERT_HOOK(expr, text)  my_project_assert(expr, text)
#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#include "needful.h"
```

If you already replace `assert()` globally via a project header, you can route
Needful through that too:

```c
#include "assert-fix.h"
#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#include "needful.h"
```

This only affects Needful's own runtime checks. Your code can still use
whatever assertion mechanism it wants.

## `.gitignore` Considerations

If you clone `needful-enhanced/` into a tracked part of your tree, ignore it so
your project does not accidentally absorb a separate repository:

```gitignore
# needful-enhanced/ is a separate repo cloned for development-time checks
src/include/needful-enhanced/
```

This is the intended workflow for teams that want checked builds available
without making the companion tree part of the main repository.

## Running Both Modes in CI

The intended CI story is one normal build and one checking build:

```yaml
# C build (production)
- run: gcc -o app main.c

# C++ build (type-checking)
- run: g++ -x c++ -std=c++17 -Werror -DNEEDFUL_CPP_ENHANCED=1 -o app main.c
```

No source changes are needed between the two. In the C build, Needful stays a
transparent macro layer. In the checked C++ build, the same source gets the
extra type enforcement.

That holds once the source parses as C++. For a codebase that does not yet,
[Building C as C++](/c-as-cpp) lists what breaks and the fix for each, and
shows how to run the checked build as a
[syntax-only pass](/c-as-cpp#lint-pass) that never has to link.

Two details in that second line are load-bearing, and leaving either out
quietly disables part of what you think you are checking:

- **`-std=c++17`, not `c++11`.** `[[nodiscard]]` is the only spelling that
  works on a *class*, and `Result(T)` and `Fallible(T)` are classes in enhanced
  builds. Below C++17 the checked build still enforces type separation, but
  drops the must-use property -- so a dropped `Result(T)` sails through a build
  you believed was your strictest. If you must build at C++11 or C++14, add
  `-DNEEDFUL_PRECPP17_NODISCARD=1`, which takes compilers up on accepting the
  attribute early and silences the resulting `-Wc++17-extensions` pedantry.
- **`-Werror`.** Most of what Needful rejects arrives as a *warning*.
  Discarding a must-use value produces a diagnostic and then an exit code of
  zero, so without escalation CI stays green over exactly the mistakes you
  added Needful to catch.

Both points are covered in detail, per compiler and per standard, under
[which builds actually check this](/fallible#enforcement).

## Enhanced Builds Have Their Own ABI {#abi}

**Don't link code built with `NEEDFUL_CPP_ENHANCED` against code built
without it**, or with different `NEEDFUL_*_USES_WRAPPER` settings. Treat the
enhanced build as a separate configuration: build and link *everything* in
it, or only compile it as a check and ship the plain build.

(The precise rule is about what crosses between the two. A file compiled as
plain C can be linked into an enhanced build if no wrapped type appears in
anything it shares with the enhanced files: see
[Leaving Whole Files as C](/c-as-cpp#leave-as-c).)

In the plain build `Option(int)` *is* an `int`. In the enhanced build it's a
C++ class holding an `int`, and calling conventions don't always treat those
the same. For example, x64 MSVC returns any class with constructors through a
hidden pointer, regardless of its size:

| `Option(int) f(void)` | Plain build | Enhanced build |
|---|---|---|
| Return value | in `eax` | caller passes a hidden pointer; value stored through it |
| Other arguments | normal registers | shifted by one register |

Parameters of wrapped type happened to be passed the same way in that test,
but returns weren't, and no compiler flag changes MSVC's rule. Other
platforms differ: 32-bit x86 Linux also returns structs through memory, while
x86-64 Linux/macOS and ARM64 usually return small trivially-copyable structs
in registers (so a mismatch may *seem* to work there, until it doesn't).

How a mismatch shows up depends on the boundary:

- **C++-linkage functions** fail to link, since the wrapper types are part of
  the mangled names. Loud, so not a real danger.
- **`extern "C"` functions returning a wrapper** are rejected by MSVC (error
  C2526). GCC and Clang accept them (Clang warns with
  `-Wreturn-type-c-linkage`), and a mismatch is then silent.
- **Anything the linker never checks** is silent: tables of function
  pointers, plugins loaded with `dlopen()`/`LoadLibrary()`, and callbacks.

If your project has such a boundary (a plugin interface, or an API exported
through a table), consider recording at build time whether
`NEEDFUL_CPP_ENHANCED` was on, and having the two sides compare it when they
connect, so a mismatch is reported instead of corrupting return values.

## Strict Warning Levels (MSVC C4623) {#c4623}

If you build with MSVC's `/Wall` (or opt into C4623 with `/w44623`) and
treat warnings as errors, there is one warning Needful's own templates would
trigger. Needful silences it itself, so you don't need to disable it.

Prefix operators like `nocast` and `downcast` work by returning a small
"holder" struct that converts to whatever type is being assigned to. Those
holders are *aggregates*, built as `Holder<T>{value}`: no constructor call, so
nothing extra runs in unoptimized debug builds.

An aggregate can't declare any constructor, not even a deleted default one,
because since C++20 a user-declared constructor makes a class not an
aggregate. When the held type itself has no default constructor (a
`Result(T)` does not, for example), the holder's default constructor is then
implicitly deleted, and MSVC's off-by-default warning C4623 reports exactly
that. The deletion is harmless, since a holder is only ever built from a
value. So the holders are wrapped in
`#pragma warning(push)`/`disable: 4623`/`pop`. For this warning, MSVC uses
the state in effect where the template is *defined*, so the pragma covers
instantiations in your code too (the test suite checks that it does).

## Configuration Switches {#configuration-switches}

All of these are defined **before** including `needful.h`.

| Switch | Default | Effect |
|---|---|---|
| `NEEDFUL_CPP_ENHANCED` | `0` | Pull in `needful-enhanced/`; requires C++11+ |
| `NEEDFUL_DEFINE_ALL_SHORTHANDS` | `0` | Alias every `needful_xxx` as plain `xxx` |
| `NEEDFUL_<GROUP>_SHORTHANDS` | inherits the above | Per-group aliases: `OPTION`, `CAST`, `RESULT`, `FALLIBLE`, `STATUS`, `CONTRA`, `KNOWN`, `COMMENT`, `STATIC_ASSERT`, `USAGE` |
| `NEEDFUL_NO_NULLPTR_SHIM` | `0` | Don't define `nullptr` in pre-C23 C builds ([why it's on](#nullptr)) |
| `NEEDFUL_ASSERT_HOOK(expr, text)` | `assert(expr)` | Route Needful's runtime checks somewhere else |
| `NEEDFUL_ABORT_HOOK()` | `abort()` | Route `abort_if_none()` somewhere else |
| `NEEDFUL_PRECPP17_NODISCARD` | `0` | Use `[[nodiscard]]` below C++17 where compilers allow it |
| `NEEDFUL_FALLIBLE_C23_MUSTUSE` | `0` | Use C23 `[[nodiscard]]` in C; [breaks `static`](/fallible#the-static-restriction) |
| `NEEDFUL_DOES_CORRUPTIONS` | `0` | Scramble dead variables in debug builds |
| `NEEDFUL_INIT_CORRUPTS_LIKE_SINK` | `0` | Also scramble `Init(T)` slots, not just `Sink(T)` |
| `NEEDFUL_PSEUDO_RANDOM_CORRUPTIONS` | `1` | Vary the scramble byte; set `0` for a cheaper fixed fill |
| `NEEDFUL_CORRUPTION_USE_ATOMICS` | `1` | Thread-safe corruption countdown updates (enhanced corruption) |
| `NEEDFUL_CORRUPTION_ASSUME_SINGLE_THREADED` | `0` | Use non-atomic corruption countdown state (only for truly single-threaded processes) |
| `NEEDFUL_DECLARE_ATOMIC_VAR(name)` + `NEEDFUL_LOCK_VARIABLE(var)` + `NEEDFUL_UNLOCK_VARIABLE(var)` | unset | Project synchronization path for corruption countdowns; define all three or none |
| `NEEDFUL_DONT_INCLUDE_STDARG_H` | unset | Suppress the `<stdarg.h>` include (for `v_cast()`) |
| `NEEDFUL_<X>_USES_WRAPPER` | `NEEDFUL_CPP_ENHANCED` | Turn one wrapper family off: `NEED`, `OPTION`, `STATUS`, `RESULT`, `CONTRAS` |
| `NEEDFUL_CAST_CALLS_HOOKS` | `NEEDFUL_CPP_ENHANCED` | Run `CastHook` validation on `cast()` |
| `NEEDFUL_FAST_CAST_IS_SLOW` | unset | Make `fast_cast()` hookable, for debugging a hot path |
| `NEEDFUL_ICAST_SLOW_BUILD` | `0` | Make `i_cast()` the checked integer cast rather than `c_cast()` |

For details on configuring threaded programs (both `Result(T)` hooks and
corruption behavior), see [Threading](/threading).

### Why `nullptr`, not `NULL` {#nullptr}

C allows `NULL` to be defined as plain `0`, an `int`. That breaks in two
places Needful cares about:

- **Variadic calls.** A `NULL` passed where the callee reads a pointer with
  `va_arg()` pushes an `int`. On platforms where `int` and pointers differ in
  size or representation, the callee reads garbage. Strictly conforming C needs
  a cast at each such callsite (`(char*)NULL`).
- **`Option(T*)` in a C++ build.** An `Option(T*)` accepts a null *pointer*,
  but rejects a bare `0` (which could just as well be an integer), so
  `return NULL;` may not compile where `return nullptr;` does.

So by default `needful.h` gives pre-C23 C a `nullptr`:

```c
#define nullptr  ((void*)0)
```

C++ and C23 already have `nullptr` as a keyword, and are left alone. Define
`NEEDFUL_NO_NULLPTR_SHIM` to `1` if your C code defines `nullptr` some other
way. Needful's own macros use `NEEDFUL_NULLPTR` internally, so they work
either way.

## Shorthands and C++ Standard Headers {#shorthands-std-headers}

The shorthands are macros, and macros don't respect scope. Two of them are
also names that the C++ standard library uses for its own members:

| Shorthand | Group | Collides with |
|---|---|---|
| `none` | `OPTION` | `std::bitset::none()`, `std::locale::none`, `std::money_base::none`, `std::filesystem::perms::none` |
| `Init` | `CONTRA` | `std::ios_base::Init` |

So a C++ standard header included *after* `needful.h` with shorthands on
fails to compile, with errors that point deep inside the standard library
and at `needful_none` or `NeedfulInit` -- nothing that suggests the cause.
`<iostream>` hits both names. So do most headers that reach `<ios>`,
`<locale>` or `<bitset>`, which with libc++ includes `<vector>`, `<map>` and
`<functional>`.

This only concerns C++ translation units (your checked build, or C++ files
that share a header with your C). C standard headers don't use either name.

**Include the standard headers first.** That is the fix: once a header has
been read, a later macro can't reach into it.

<!-- doctest: positive-test -->
```cpp
#include <iostream>  // standard headers first...
#include <bitset>

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_DEFINE_ALL_SHORTHANDS  1
#include "needful.h"  // ...then Needful

int main() {
    Option(const char*) name = none;
    std::bitset<4> bits;  // fine: <bitset> was already parsed
    if (not name and bits.count() == 0)
        std::cout << "";
    return 0;
}
```

The standard library's own uses are then safe, but yours are not: after
`needful.h`, writing `bits.none()` or `std::ios_base::Init` yourself still
runs into the macro. If you need one of those, or can't control the include
order, drop the shorthand and use the long spelling:

```c
#include "needful.h"
#undef none  // write needful_none instead
#undef Init  // write NeedfulInit(T) instead
```

Turning off a whole group (`NEEDFUL_OPTION_SHORTHANDS` or
`NEEDFUL_CONTRA_SHORTHANDS` set to `0`) also works, at the cost of the
group's other names.

The list above was found by including every C++17 standard header after
`needful.h` with libc++ and with libstdc++. Other libraries, and your own
dependencies, may use other shorthand names; the symptom will look the same.

## Verifying the Setup

A quick smoke test -- if this compiles and runs, the enhancement layer is
working:

<!-- doctest: positive-test -->
```cpp
#include <assert.h>

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#include "needful.h"

int main() {
    int x = 42;
    NeedfulNeed(int) n = x;
    assert(n == 42);
    return 0;
}
```

## Note on Alternative Tokens (MSVC)

The C++ code in `needful-enhanced/` makes use of C++ standard "alternative
operator representations" (like `and`, `or`, and `not` instead of `&&`, `||`,
and `!`) as a principled stance on readability.

If you are compiling a C++ checked build with **MSVC** (Microsoft Visual C++),
the compiler does not treat these as keywords by default.

While you *could* pass compiler flags like `/permissive-` or `/Za` (which
enforce broader standards compliance, but have sweeping side effects that often
break legacy Windows code), the **safest and most narrow workaround** is to
simply include the standard header `<ciso646>`, which is done automatically
when you build with NEEDFUL_CPP_ENHANCED in MSVC.

[needful-h]: https://raw.githubusercontent.com/metaeducation/needful/refs/heads/main/needful.h
[needful-enhanced-repo]: https://github.com/metaeducation/needful-enhanced/
