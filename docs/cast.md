---
layout: default
title: cast() Family
nav_order: 6
permalink: /cast
---

# `cast()` Family -- Visible, Hookable Casts

Needful replaces invisible parenthesized casts with named, semantically
differentiated macros. You can spot them in code, they communicate intent,
and in C++ builds they can run validation hooks.

## Quick Selection Guide

| Cast | Use For |
|---|---|
| `cast(T, expr)` | Safe default; runs debug-build validation hooks |
| `generic_cast(T, expr)` | `cast()` that also accepts casts needing no cast (same type, upcast); for generic code only ([detail](#generic-cast)) |
| `raw_cast(T, expr)` | Unhooked; data not yet valid (fresh `malloc()`, uninitialized) |
| `fast_cast(T, expr)` | Unhooked; data is valid but hook overhead is unacceptable on hot path |
| `m_cast(T, expr)` | Remove const: `const T*` → `T*` |
| `i_cast(T, expr)` | Integer-to-integer: `enum E` ↔ `int` |
| `ii_cast(T, expr)` | Unwrap `Option(int)` to `int` (optimized) |
| `p_cast(T, expr)` | Pointer ↔ `intptr_t` |
| `f_cast(T, expr)` | Function pointer to function pointer |
| `v_cast(T, expr)` | `va_list*` ↔ `void*` |
| `c_cast(T, expr)` | fallback; exact C semantics, stands out better than plain parentheses |
| `downcast expr` | Base pointer/expression to derived target type by context |
| `upcast(T, expr)` | Assignment-safe implicit conversion with const mirrored from source |

All are no-ops in C builds -- they expand to `(T)(expr)`.

## Why `cast()` Runs Hooks

The most natural question a newcomer asks is: *why does the plainest name run
validation, when the built-in C cast does nothing?*

The answer is the **pit of success**: the easiest thing to type should be the
safest thing to do.  People reach for `cast` without thinking.  If that got
them raw, unchecked behavior, they would have to remember to opt *in* to
safety everywhere.  Instead, opting *out* requires an explicit, named choice:

- **`raw_cast`** -- "I know this memory isn't valid yet (fresh allocation)."
- **`fast_cast`** -- "I know it's valid, but I can't afford hooks on this path."
- **`c_cast`** -- "I need exact C semantics and have thought about why."

Each name is a declaration of intent that stands out in code review.  An
auditor can `grep` for `raw_cast` and `fast_cast` to find every place that
skips validation, and evaluate whether each has a good reason.  If `cast` were
the raw one, every cast would look the same regardless of whether the author
had thought about it.

There is also a **long-term maintenance argument**.  As a codebase grows,
`cast()` calls accumulate far ahead of the people writing CastHook
specializations for new types.  Making `cast` hookable means those
specializations can be added incrementally, and all existing call sites
immediately benefit -- no sweep of the codebase required.  If `cast` were raw,
adding a new validation rule would require auditing every cast to decide which
ones should have been `h_cast` all along.

Finally, this **reflects what the word means**.  Naming the hooked macro
`h_cast` and leaving plain `cast` as the synonym for "I didn't bother" would
teach the wrong lesson: that instrumentation is opt-in, exceptional, for
special cases only.  In Needful, instrumentation is the norm.  The special
cases are the ones that opt out.

### Gradual Adoption

If you are adding Needful to an existing codebase incrementally, it can help
to start by redefining `cast` as `raw_cast` -- so the first pass is just
making old-style parentheses casts visible without changing behaviour:

```c
#define cast(T, expr)  raw_cast(T, expr)  // temporary: migration in progress
```

Once every call site is named, you can tighten them one by one: leave the
frequent/hot-path ones as `raw_cast` or `fast_cast`, and flip the rest to
plain `cast` once you are confident they are casting already-valid data.  When
the migration is complete, remove the override and let `cast` mean what it
always should have.

## Constness Behavior

By default the casts are *lenient*: if you cast `const T*` to `U*`, you get
`const U*` back rather than an error. This makes casts less verbose:

```c
void f(const Base* base) {
    const Derived* d = cast(Derived*, base);  // not const Derived*
    // C++ build gives you const Derived* and doesn't complain
}
```

*Rigid* variants (`needful_rigid_hookable_cast`, etc.) error if you omit const.

## Hooks

In C++ builds with `NEEDFUL_CPP_ENHANCED`, `cast()` dispatches through a
`CastHook<From, To>` template you partially specialize to validate data at
runtime. For example, to verify that a `Number*` really contains a `Float`
before downcasting:

```cpp
template<typename F>
struct CastHook<const F*, const Float*> {
    static const bool legal = false;  // by default, only allow up/down casts

    static void Validate_Bits(const F* p) {
        if (not p)
            return;  // null is allowed; nothing to validate
        assert(raw_cast(const Number*, p)->is_float);
    }
};
```

Hooks fire only when `NEEDFUL_CAST_CALLS_HOOKS` is defined (typically in debug
builds); release builds see zero overhead.

The `legal` flag gives you a place to add template logic on what's allowed
to convert.  So can extend the allowed type conversions by filtering `F`
with `<type_traits>` tools.  This gives you granular control to enable or
prohibit casting combinatorics.

### Null pointer casts and the hook

Null pointer casts are passed through to the hook rather than short-circuited
in the cast machinery. This is intentional for two reasons:

**Policy belongs in the hook.** Most hooks return early on null (there are no
bits to validate), but a hook can also `crash` or assert -- making null casts to
that type a hard error in debug builds. If the machinery silently skipped null,
hooks would lose that ability.

**C++11/MSVC compatibility.** Intercepting null in the generic cast machinery
requires an `if` whose condition depends on a type trait
(`std::is_pointer<T>::value`) -- and MSVC raises warning C4127
("conditional expression is constant") on exactly that pattern, even when
wrapped in helper structs. With `/WX` (warnings-as-errors), that is a build
failure. The clean C++ solution would be `if constexpr`, but that requires
C++17. Working around it in C++11 while keeping the check in the machinery
means disguising the constant as a runtime value (e.g. via an overloaded
function returning `const void*`) -- but that introduces a real function call
in unoptimized debug builds, precisely where cast performance matters most.
Since hooks receive a concrete pointer argument, the null check there is a
plain runtime branch: no warning, no workaround overhead.

The conventional null guard is:

```cpp
if (not p)
    return;  // null is allowed; nothing to validate
```

Omit or replace it with a hard error to make null casts illegal for that type.

## `v_cast` -- `va_list` ↔ `void*`

`va_list` is implementation-defined in a way that makes regular casts
unsafe across platforms. On GCC/Linux x86-64 (and others), `va_list` is a
typedef for a fixed-size *array* type. Arrays in C decay to a pointer to
their first element -- so `(void*)ap` when `ap` is an array-based `va_list`
gives you a pointer *into* the array, not a pointer *to the `va_list` object
itself*. When the receiving function casts that `void*` back to `va_list*`,
it gets a `va_list*` pointing at an element, not at the `va_list` -- and
code that works correctly on struct-based platforms fails silently on
array-based ones.

The fix is to always pass `&ap` (pointer to the `va_list` object) rather
than `ap` itself, and to cast *that* to `void*`:

```c
void process_args(void* vp) {
    va_list* ap = v_cast(va_list*, vp);
    // use *ap with va_arg...
}

void call_it(int first, ...) {
    va_list ap;
    va_start(ap, first);
    process_args(v_cast(void*, &ap));  // &ap, not ap
    va_end(ap);
}
```

`v_cast` enforces this in C++ builds: only `va_list* ↔ void*` is
permitted (not bare `va_list`). Needful includes `<stdarg.h>` to pull in
the `va_list` definition; suppress this with `NEEDFUL_DONT_INCLUDE_STDARG_H`.

## `c_cast_known` -- Combined Cast and Type Assertion

`c_cast_known(T, expr)` is a combined form of `c_cast(T, known(T, expr))`
that sidesteps a C preprocessor limitation: when `T` contains commas (as
C++ template types do), the macro parser splits on those commas before it
knows they are part of a type name:

```c
// Fails: preprocessor sees 3 arguments to known(), not 2
cast(std::pair<int, char>*, known(std::pair<int, char>*, expr))

// Works: single macro call; T is the first argument verbatim
c_cast_known(std::pair<int, char>*, expr)
```

Lenient and rigid variants mirror the behavior of the base cast:

| Variant | Constness behavior |
|---|---|
| `c_cast_known(T, expr)` | Lenient -- alias for `lenient_c_cast_known` |
| `lenient_c_cast_known(T, expr)` | Passes `const` through |
| `rigid_c_cast_known(T, expr)` | Errors on constness mismatch |

## `downcast` / `upcast` {#downcast}

`downcast` is a single-arity cast helper used like an expression:

```cpp
Derived* d = downcast base_ptr;
```

In enhanced C++ builds, `downcast` only participates when the reverse
conversion is valid (derived pointer to base pointer), which is what defines
the hierarchy relationship. It also preserves const safety through the cast
machinery:

- mutable source may be targeted as mutable or const
- const source may only be targeted as const

`upcast(T, expr)` is the opposite direction: it permits only implicit,
assignment-safe conversions and mirrors source constness onto `T`.

If you use clang-format with Needful syntax, see the
[clang-format FAQ note](/faq#clang-format-needful).

## `generic_cast` for Generic Macros {#generic-cast}

`cast()` refuses to do a cast that isn't needed. A cast you didn't need is
usually a sign you misunderstood what type you had, and being told so is
worth more than the convenience:

```cpp
Derived* d = ...;
Base* b = cast(Base*, d);       // ERROR: an upcast, the conversion is implicit
Base* b = d;                    // what you meant

Derived* d2 = cast(Derived*, d);  // ERROR: already a Derived*
```

There are two mechanisms behind this, described below: the general rule
(`NEEDFUL_CAST_REJECTS_IMPLICIT`), and a hook's `legal` list.

But a generic macro doesn't know what it was handed:

```cpp
#define Assert_Is_Float(n)  assert(Is_Float(generic_cast(Number*, (n))))
```

If `n` is a `void*`, that is a cast worth checking. If it is a `Float*`, it is
an upcast, and if it is a `Number*` it is no cast at all. The macro needs one
spelling that accepts all of them, and that is `generic_cast()`:

- A cast that needs no cast (same type, upcast, or only adding `const`) is
  accepted. For class pointers the hook's `Validate_Bits()` still runs, and
  the hook's `legal` list is not consulted.
- Anything else behaves exactly like `cast()`: same legality check, same
  runtime validation.

Before this existed, the only option for such a macro was `c_cast()`, which
gives up the hooks altogether.

Don't use it where you know the types. `cast()` tells you more.

### `NEEDFUL_CAST_REJECTS_IMPLICIT` {#cast-rejects-implicit}

When this switch is on, `cast()` between raw pointers is a compile error if
the source would convert to the target without a cast, or the cast is a
no-op. It is on by default whenever `NEEDFUL_CPP_ENHANCED` is; define it to
`0` before including `needful.h` to turn it off. C builds are unaffected,
since every cast there is a plain `(T)(expr)`.

Three kinds of cast are rejected, each with its own message:

| Rejected | Example | Instead |
|---|---|---|
| Same type | `cast(Foo*, foo_ptr)` | drop the cast |
| Differs only in `const` | `cast(Foo*, const_foo_ptr)` | `m_cast()` to remove `const`; drop the cast to add it |
| Implicit upcast | `cast(Base*, derived_ptr)` | drop the cast |

The rule applies to every type, not only those whose hook restricts `legal`,
and at any depth of pointer (`T**` to `const T* const*` counts as implicit).

Some things are deliberately left alone:

- **Casts to `void*`.** Arguments to variadic functions get no implicit
  conversion, so `printf("%p", cast(void*, p))` really does need its cast.
- **Non-pointer targets.** `cast(int, some_size_t)` is implicitly
  convertible, but it narrows, and the cast is there on purpose.
- **Wrapped types** such as `Option(T*)`.
- **`generic_cast()`**, which never goes through the check.

#### Types that are only sometimes distinct

The rule bites hardest where a type is its own type in some builds and an
alias in others. A cast that is meaningful in one build is then a same-type
cast in the other:

- A standard typedef that happens to match: `uint8_t` is `unsigned char` on
  every common platform, and `int64_t` is `long` on 64-bit Linux but
  `long long` on macOS and Windows.
- A codebase's own types that are distinct classes only in checking builds
  (a subclass hierarchy, or a pointer wrapper), and plain typedefs otherwise.

There are three ways to deal with one of these:

1. **Use `generic_cast()`.** It says "this cast may or may not be needed,
   depending on what the types turn out to be", which is exactly the case.
2. **Remove the need for the cast.** Often the cast was papering over
   something. Reading a `uint32_t` out of a byte buffer through
   `cast(uint32_t*, bytes)` is better done with `memcpy()`, which also avoids
   misaligned reads and strict aliasing violations. Calling a `long*`
   builtin with an `int64_t*` is better done with a type-generic builtin.
3. **Make the build configurations line up.** If a codebase checks its own
   types only in some builds, require those checks whenever
   `NEEDFUL_CPP_ENHANCED` is on, so that enhanced builds never see the
   aliased form.

#### Cost and diagnostics

The check is a `static_assert` in a class template instantiated through
`sizeof()`, so it emits no code, even in unoptimized builds.

To report every call site rather than only the first cast of a given pair
of types, the template takes `__LINE__` as a parameter. GCC and Clang then
report each one. MSVC reports a given `static_assert` only once per
translation unit, so there you fix one and the next one appears. The call
site is in the "see reference to class template instantiation" note, which
also shows the two types.

### The hook's `legal` list

Separately, a hook can restrict which types may be cast to a target, by
defining `legal` (see Hooks, above). An upcast to such a target is not on
the list, so `cast()` rejects it even with `NEEDFUL_CAST_REJECTS_IMPLICIT`
off:

```cpp
Base* b = cast(Base*, d);   // ERROR: source type not accepted
```

`generic_cast()` accepts it, as above.

## `m_cast` for Mutability

`m_cast()` is friendlier than C++'s `const_cast<>` in that you can use it to
cast away constness along with casting to any needful_upcast()-able type.
So you can do things like:

```cpp
const Derived* d = ...;
Base* b = m_cast(Base*, d);
```

It also works at any depth of pointer. You name the type you want, with
`const` wherever you want it kept, and `m_cast()` adds or removes the rest:

```cpp
const int* const* p = ...;
int** a = m_cast(int**, p);              // strip all of it
const int** b = m_cast(const int**, p);  // strip just one level
```

What it won't do is anything that isn't about mutability: a downcast or a
cast to an unrelated type is a compile error.

If using NEEDFUL_CPP_ENHANCED, the mutable cast can work on "wrapped"
types as well, removing constness through the wrapper.  See the enhanced
feature `NEEDFUL_DECLARE_WRAPPED_FIELD()` for more details.

## `i_cast` vs `ii_cast`

needful_integer_cast() has been honed to slow down build times about as
little as possible, while having zero runtime cost even in unoptimized builds
(an important property one seeks for something as fundamental as an integer
cast).  But it's still slow--enough so that replacing all integer casts with
i_cast() in one codebase made it take 2x as long to compile.

So day-to-day dev builds should probably leave i_cast() as a macro for the
plain c_cast().  However if you're using wrapper classes needful_integer_cast()
can actually be zero cost in debug builds where a C cast would not be; so
judicious use of ii_cast() on hot paths in extracting integers from wrappers
can be a good idea.

## Related

- [nocast](/nocast) -- bridge `void*` and enum zero without a cast
- [`downcast` / `upcast`](/cast#downcast) -- inheritance-aware casting
- [clang-format + Needful](/faq#clang-format-needful) -- keep cast-like spacing
    for `downcast`/`nocast`

---

## Compile-Time Tests

### Basic cast usage

<!-- doctest: positive-test -->
```cpp
#include <assert.h>

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#include "needful.h"

int main() {
    int i = cast(int, 3.7);  // narrowing: double -> int
    assert(i == 3);

    const int ci = 5;
    const int* cp = &ci;
    // m_cast removes const; must cast to Base type or same type
    int* mp = m_cast(int*, cp);
    assert(*mp == 5);

    return 0;
}
```

### `m_cast` changes const at any pointer level

<!-- doctest: positive-test -->
```cpp
#include <assert.h>

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#include "needful.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};  // no extra fields -- same layout
#else
  typedef Base Derived;  // Derived identical to Base if not enhanced
#endif

int main() {
    int value = 10;
    const int* slot = &value;
    const int* const* p = &slot;

    int** a = m_cast(int**, p);              // strip const at both levels
    const int** b = m_cast(const int**, p);  // strip only the outer one
    int* const* c = m_cast(int* const*, p);  // strip only the inner one
    assert(**a == 10 && **b == 10 && **c == 10);

    const int** q = &slot;
    int** d = m_cast(int**, q);  // const only below the top level
    assert(**d == 10);

    Derived derived;
    derived.x = 20;
    const Derived* cd = &derived;
    const Derived* const* cdp = &cd;

    Base* base = m_cast(Base*, cd);    // unconst and upcast together
    Base** bp = m_cast(Base**, cdp);   // ...at two levels
    assert(base->x == 20 && (*bp)->x == 20);

    return 0;
}
```

### `cast` to and from wrapped types

`cast()` goes through `m_cast()` internally, including when the value being
cast is a wrapper such as `Option(T)`. (This is a regression test: a legality
check added to `m_cast()` once rejected these, since a wrapper only converts
to its contents explicitly.)

<!-- doctest: positive-test -->
```cpp
#include <assert.h>

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#define NEEDFUL_OPTION_SHORTHANDS  1
#include "needful.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};  // no extra fields -- same layout
#else
  typedef Base Derived;  // Derived identical to Base if not enhanced
#endif

#define NO_BASE  cast(Option(Base*), nullptr)  // a typed "none" constant

int main() {
    Option(Base*) none_base = NO_BASE;
    assert(! none_base);

    Derived derived;
    derived.x = 30;
    Base* b = &derived;

    Option(Base*) some = cast(Option(Base*), b);     // raw -> wrapper
    assert(some);

    Option(Derived*) down = cast(Option(Derived*), some);  // wrapper -> wrapper
    assert((unwrap down)->x == 30);

    Option(const Base*) csome = some;
    Option(const Derived*) cdown = cast(Option(const Derived*), csome);
    assert((unwrap cdown)->x == 30);

    return 0;
}
```

### `generic_cast` accepts upcasts that a restrictive hook rejects

<!-- doctest: positive-test -->
```cpp
#include <assert.h>

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#include "needful.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};  // no extra fields -- same layout

  namespace needful {  // a hook that restricts what may be cast to Base*
    template<typename F>
    struct CastHook<const F*, const Base*> {
        static const bool legal = false;  // nothing but void* (always legal)
        static void Validate_Bits(const F* p) { NEEDFUL_UNUSED(p); }
    };
  }
#else
  typedef Base Derived;  // Derived identical to Base if not enhanced
#endif

#define Get_X(p)  (generic_cast(const Base*, (p))->x)  // a generic macro

int main() {
    Derived derived;
    derived.x = 10;
    Derived* d = &derived;
    Base* b = d;  // implicit: no cast needed when you know the types
    void* v = d;
    const Derived* cd = d;

    assert(Get_X(d) == 10);   // upcast: allowed by generic_cast
    assert(Get_X(b) == 10);   // same type
    assert(Get_X(v) == 10);   // void*: a real cast, legal as with cast()
    assert(Get_X(cd) == 10);  // constness passes through

    Base* from_void = cast(Base*, v);  // cast() itself is unchanged
    assert(from_void->x == 10);
    return 0;
}
```

### `cast` of an upcast is a compile error under a restrictive hook

<!-- doctest: negative-test -->
```cpp
// MATCH-ERROR-TEXT: cast: source type not accepted for this target type

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#define NEEDFUL_CAST_REJECTS_IMPLICIT  0  // show the `legal` list alone
#include "needful.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};  // no extra fields -- same layout

  namespace needful {  // a hook that restricts what may be cast to Base*
    template<typename F>
    struct CastHook<const F*, const Base*> {
        static const bool legal = false;  // nothing but void* (always legal)
        static void Validate_Bits(const F* p) { NEEDFUL_UNUSED(p); }
    };
  }
#else
  typedef Base Derived;  // Derived identical to Base if not enhanced
#endif

int main() {
    Derived derived;
    Derived* d = &derived;
  #if NEEDFUL_CPP_ENHANCED
    Base* b = cast(Base*, d);  // ERROR: an upcast, write `Base* b = d;`
  #else
    Base* b = d;
  #endif
    NEEDFUL_UNUSED(b);
    return 0;
}
```

### `generic_cast` still rejects unrelated types

<!-- doctest: negative-test -->
```cpp
// MATCH-ERROR-TEXT: cast: source type not accepted for this target type

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#include "needful.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};  // no extra fields -- same layout

  namespace needful {  // a hook that restricts what may be cast to Base*
    template<typename F>
    struct CastHook<const F*, const Base*> {
        static const bool legal = false;  // nothing but void* (always legal)
        static void Validate_Bits(const F* p) { NEEDFUL_UNUSED(p); }
    };
  }
#else
  typedef Base Derived;  // Derived identical to Base if not enhanced
#endif

struct Unrelated { int y; };

int main() {
    struct Unrelated u;
    struct Unrelated* up = &u;
    Base* b = generic_cast(Base*, up);  // ERROR: not an upcast, not legal
    NEEDFUL_UNUSED(b);
    return 0;
}
```

### `m_cast` to an unrelated type is a compile error

<!-- doctest: negative-test -->
```cpp
// MATCH-ERROR-TEXT: m_cast() can only change constness and upcast

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#include "needful.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};  // no extra fields -- same layout
#else
  typedef Base Derived;  // Derived identical to Base if not enhanced
#endif

NEEDFUL_STATIC_ASSERT(sizeof(Base) == sizeof(Derived));  // same layout

int main() {
    const Base* cb = nullptr;
    Derived* d = m_cast(Derived*, cb);  // ERROR: invalid m_cast downcast
    NEEDFUL_UNUSED(d);
    return 0;
}
```

### `downcast` allows mutable source to const target

<!-- doctest: positive-test -->
```cpp

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#include "needful.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};  // no extra fields -- same layout
#else
  typedef Base Derived;  // Derived identical to Base if not enhanced
#endif

NEEDFUL_STATIC_ASSERT(sizeof(Base) == sizeof(Derived));  // same layout

int main() {
    Base* b = nullptr;

    Derived* d1 = downcast b;         // mutable source -> mutable target
    const Derived* d2 = downcast b;   // mutable source -> const target

    NEEDFUL_UNUSED(d1);
    NEEDFUL_UNUSED(d2);
    return 0;
}
```

### `raw_downcast` passes a `Result(T)` through

A function returning `Result(Derived*)` can downcast a `Result(Base*)` it got
from a helper. The holder `raw_downcast` makes then wraps a `Result`, which
has no default constructor, so this also checks that strict MSVC warning
levels accept it (see [C4623](/setup#c4623)).

<!-- doctest: positive-test -->
```cpp
#include <assert.h>

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#define NEEDFUL_RESULT_SHORTHANDS  1
#include "needful.h"
#include "needful-result-hooks-singlethreaded.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};  // no extra fields -- same layout
#else
  typedef Base Derived;  // Derived identical to Base if not enhanced
#endif

static Derived g_derived;

Result(Base*) Get_Base(void) {
    return &g_derived;
}

Result(Derived*) Get_Derived(void) {
    return raw_downcast Get_Base();
}

int main() {
    assert_not_failed (Derived* d = Get_Derived());
    assert(d == &g_derived);
    return 0;
}
```

### `downcast` rejects const-stripping targets

<!-- doctest: negative-test -->
```cpp
// MATCH-ERROR-TEXT: cannot initialize return object of type   <- Clang
// MATCH-ERROR-TEXT: operator To() const                       <- GCC
// MATCH-ERROR-TEXT: cannot convert from 'const T *' to 'To'   <- MSVC

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#include "needful.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};  // no extra fields -- same layout
#else
  typedef Base Derived;  // Derived identical to Base if not enhanced
#endif

NEEDFUL_STATIC_ASSERT(sizeof(Base) == sizeof(Derived));  // same layout

int main() {
    const Base* cb = nullptr;
    Derived* d = downcast cb;  // ERROR: would strip constness
    NEEDFUL_UNUSED(d);
    return 0;
}
```


### `cast` of a same-type pointer is a compile error

<!-- doctest: negative-test -->
```cpp
// MATCH-ERROR-TEXT: cast() not needed: same type

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#include "needful.h"

struct FooStruct { int x; };
typedef struct FooStruct Foo;

int main() {
    Foo foo;
    foo.x = 10;
    Foo* p = &foo;
  #if NEEDFUL_CPP_ENHANCED
    Foo* q = cast(Foo*, p);  // ERROR: already a Foo*
  #else
    Foo* q = p;
  #endif
    NEEDFUL_UNUSED(q);
    return 0;
}
```

### `cast` of an implicit upcast is a compile error, with or without a hook

<!-- doctest: negative-test -->
```cpp
// MATCH-ERROR-TEXT: cast() not needed: implicit upcast

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#include "needful.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};  // no hook for Base*: `legal` is unrestricted
#else
  typedef Base Derived;
#endif

int main() {
    Derived derived;
  #if NEEDFUL_CPP_ENHANCED
    Base* b = cast(Base*, &derived);  // ERROR: write `Base* b = &derived;`
  #else
    Base* b = &derived;
  #endif
    NEEDFUL_UNUSED(b);
    return 0;
}
```

### `generic_cast` accepts casts that need no cast

<!-- doctest: positive-test -->
```cpp
#include <assert.h>
#include <stdint.h>

#ifdef __cplusplus
  #define NEEDFUL_CPP_ENHANCED  1
#endif
#define NEEDFUL_CAST_SHORTHANDS  1
#include "needful.h"

struct BaseStruct { int x; };
typedef struct BaseStruct Base;

#if NEEDFUL_CPP_ENHANCED
  struct Derived : Base {};
#else
  typedef Base Derived;
#endif

int main() {
    Derived derived;
    derived.x = 10;
    Derived* d = &derived;

    Base* b = generic_cast(Base*, d);  // upcast
    assert(b->x == 10);

    Derived* d2 = generic_cast(Derived*, d);  // same type
    assert(d2 == d);

    const Derived* cd = generic_cast(const Derived*, d);  // adds const
    assert(cd == d);

    unsigned char byte = 0xAB;  // same type as uint8_t on common platforms
    uint8_t* u = generic_cast(uint8_t*, &byte);
    assert(*u == 0xAB);

    void* v = d;
    Base* from_void = cast(Base*, v);  // a real cast: cast() is fine
    assert(from_void->x == 10);

    assert(cast(void*, d) == v);  // to void*: exempt, e.g. for printf("%p")
    return 0;
}
```
