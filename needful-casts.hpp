//
//  file: %needful-casts.hpp
//  summary: "Cast macros with added features when built as C++11 or higher"
//  homepage: https://needful.metaeducation.com/cast
//
//=/////////////////////////////////////////////////////////////////////////=//
//
// Copyright 2015-2026 metaeducation.com
//
// Licensed under the MIT License
//
// https://en.wikipedia.org/wiki/MIT_License
//
//=/////////////////////////////////////////////////////////////////////////=//
//
// This methodology is an evolution of code from this 2015 blog article:
//
//  http://blog.hostilefork.com/c-casts-for-the-masses/
//
//=//// NOTES /////////////////////////////////////////////////////////////=//
//
// A. Most casts use a static method of a templated struct vs. a templated
//    function.  This is because partial specialization of function templates
//    is not legal in C++ due to the fact that functions can be overloaded,
//    while structs and classes can't:
//
//      http://www.gotw.ca/publications/mill17.htm
//
//    "If you're writing a function base template, prefer to write it as a
//     single function template that should never be specialized or overloaded,
//     and then implement the function template entirely as a simple handoff
//     to a class template containing a static function with the same
//     signature. Everyone can specialize that -- both fully and partially,
//     and without affecting the results of overload resolution."
//
//    The exception is cast() which requires && for "universal references".
//    Hence Hookable_Cast_Helper is a function, not a struct.
//


//=//// c_cast(): C-STYLE CAST (AKA WHAT PARENTHESES WOULD DO) ////////////=//
//
// Unhookable cast which does not offer any validation hooks.  Use e.g. when
// casting a fresh allocation to avoid triggering validation of uninitialized
// structures in debug builds.
//

/* no need to override the C definition from %needful.h here */


//=//// VA_LIST POINTER CAST //////////////////////////////////////////////=//
//
// 1. `const va_list*` MAY be illegal, and va_list COULD possibly be any type
//    (including fundamentals like `char`), the generic machinery behind
//    cast() could be screwed up if you ever use va_list* with it.  We warn
//    you to use v_cast() if possible--but it's not always possible to warn,
//    since it might look like a completely mundane type.  :-(
//
//    (Good argument for building your code with more than one compiler...)
//
#if NEEDFUL_DONT_INCLUDE_STDARG_H
    template<typename From, typename To>
    struct ValistCastBlocker {};  // no-op

    // leave needful_valist_cast() as plain cast
#else
    template<typename From, typename To>
    struct ValistCastBlocker {  // non-valist-casts stop valist casts [1]
        static_assert(
            (  // v-- we can't warn you about va_list* cast() if this is true
                std::is_pointer<va_list>::value
                and std::is_fundamental<remove_pointer_t<va_list>>::value
            )
            or (  // v-- but if it's a struct or something we can warn you
                not std::is_same<From, va_list*>::value
                and not std::is_same<To, va_list*>::value
            ),
            "only legal va_list casts are v_cast() mutable va_list* <-> void*"
        );
    };

    template<typename From, typename To>
    struct ValistPointerCastHelper {
        using FromDecayed = decay_t<From>;
        using ToDecayed = decay_t<To>;

        static_assert(
            (std::is_same<FromDecayed, va_list*>::value
                and std::is_same<ToDecayed, void*>::value)
            or (std::is_same<FromDecayed, void*>::value
                and std::is_same<ToDecayed, va_list*>::value),
            "v_cast() can only convert va_list* <-> void*"
        );

        using type = ToDecayed;
    };

    #undef needful_valist_cast
    #define needful_valist_cast(T,expr) \
        (reinterpret_cast< \
            typename needful::ValistPointerCastHelper<decltype(expr),T>::type \
        >(expr))
#endif


//=//// raw_cast(): UNHOOKABLE CONST-PRESERVING CAST //////////////////////=///
//
// This cast is useful for defining macros that want to mirror the constness
// of the input pointer, when you don't know if the caller is passing a
// const or mutable pointer in.  The C build will always give you a mutable
// pointer back, so you have to rely on the C++ build for const enforcement.
//
// It can also be nice as a shorthand, even if you know the input is const:
//
//     const Float* Const_Number_To_Float(const Number* n) {
//         return cast(Float*, n);  // briefer than `cast(const Float*, n)`
//     }
//

#undef needful_lenient_unhookable_cast
#define needful_lenient_unhookable_cast(T,expr) /* legality check, no runtime validation */ \
    (NEEDFUL_DUMMY_INSTANCE(needful::CastLegalityChecker< \
        needful_constify_t(needful::remove_reference_t<decltype(expr)>), \
        needful_constify_t(T) \
    >), \
    NEEDFUL_DUMMY_INSTANCE(needful::ValistCastBlocker<decltype(expr), T>), \
    needful_c_cast(needful_merge_const_t(decltype(expr), T), (expr)))


//=//// m_cast(): MUTABILITY CAST /////////////////////////////////////////=//
//
// m_cast(T, expr) does any mutability change you ask for.  It adds or removes
// const at any level of a pointer, in any combination, and can upcast at the
// same time:
//
//     const int* const* p = ...;
//     int** a = m_cast(int**, p);              // strip all of it
//     const int** b = m_cast(const int**, p);  // strip just one level
//
//     const Derived* d = ...;
//     Base* base = m_cast(Base*, d);           // unconst and upcast
//
// It only refuses what isn't about mutability (downcasts, unrelated types).
//
// It calls no functions, since even constexpr functions cost something in
// debug builds.  It's three casts, innermost first:
//
//  (a) Cast expr to T with const at every level.  C++ would do that
//      conversion implicitly, for every constness variant of T and anything
//      upcastable to one...and for nothing else.  So the static_assert that
//      the conversion exists is the whole legality check.
//
//  (b) const_cast that to T, removing whichever consts T didn't ask for.
//
//  (c) static_cast, which only matters if T is a wrapper: (a) and (b) are
//      done on the type inside it (see `wrapped_type`, %needful-wrapping.hpp)
//      and this rewraps the result.
//
// 1. It's possible for m_cast() to be arity-1 and auto-detect the type, with
//    the C version just casting to void*.  That would drop all type checking
//    in the C build (bad), and would require pulling some pretty big C++
//    mechanics into the needful.h header for it to compile.  The compromise
//    of making it arity-2 but able to do an arbitrary upcast is a good middle
//    ground that makes it more useful.
//
// 2. This extra const_cast (to T with no const at all) looks redundant with
//    step (b), and in standard C++ it is.  But when every cast in the chain
//    is to the type expr already has, e.g. m_cast(const char*, a_const_char_ptr),
//    MSVC treats the result as the original variable (an lvalue) and not a
//    new value.  Going by way of a different type prevents that.
//
// 3. The cast helpers below use the unchecked form.  They've done their own
//    legality checks, and their source can be a wrapper like Option(const T*)
//    whose conversion to its pointer is `explicit`: the C-style cast in step
//    (a) can perform that, but the static_assert only accepts *implicit*
//    conversions and would reject it.  (Which means m_cast() itself can't
//    take a wrapper as its source, only produce one as its result.)
//

template<typename From, typename To>  // To is already unwrapped
struct MutableCastHelper {
    using type = needful_deep_constify_t(To);

    static_assert(
        needful_is_deep_pointer_convertible_v(From, type),
        "m_cast() can only change constness and upcast"
    );
};

#define needful_mutable_cast_unchecked(T,expr) /* the three casts [3] */ \
    (static_cast<T>(const_cast<needful_unwrapped_type(T)>( \
        const_cast<needful_unconstify_t(needful_unwrapped_type(T))>( /* [2] */ \
            (needful_deep_constify_t(needful_unwrapped_type(T)))(expr)))))

#undef needful_mutable_cast
#define needful_mutable_cast(T,expr) /* not arity-1 on purpose! [1] */ \
    needful_mutable_cast_unchecked(T, \
        (typename needful::MutableCastHelper< \
            needful::remove_reference_t<decltype(expr)>, \
            needful_unwrapped_type(T) \
        >::type)(expr))


//=//// CastHook DEFINITION ///////////////////////////////////////////////=//
//
// To hook a cast, you define `CastHook` for the types you are interested
// in hooking. Example specialization:
//
//    template<>
//    struct CastHook<SourceType, TargetType> {
//        static void Validate_Bits(SourceType value) {
//            assert(some_condition(value));  // your check here
//        }
//    };
//
// A key usage of this is to give smart-pointer-like validation opportunities
// at the moment of casting, even though you are using raw pointers.
//
// For instance, let's imagine you have a variant Number class that can hold
// either integers or floats.  Due to strict aliasing, the C build can only
// define one struct for both--limiting the ability of the type system to
// catch passing the wrong type at compile time.  But C++ can use inheritance
// and still be on the right side of strict aliasing:
//
//    union IntegerOrFloat { int i; float f; }
//    struct Number { bool is_float; union IntegerOrFloat iof; };
//
//    #if CPLUSPLUS_11
//        // Compile-time checks prevent Integer* passed to Float* arguments
//        // (or Float* passed to Integer*).  Still legal to pass either an
//        // Integer* or Float* to where Number* is expected.
//        //
//        struct Integer : public Number;
//        struct Float : public Number;
//    #else
//        // Just typedefs, so no checks when codebase is built as plain C.
//        // Float* can be passed where Integer* is expected (and vice-versa).
//        //
//        typedef Number Integer;
//        typedef Number Float;
//    #endif
//
// This means you can define an allocator for a Float* which gives back
// a pointer that can be used as a Number* without violating strict aliasing
// in either C or C++:
//
//    Float* Allocate_Float(float f) {
//        Float* number = raw_cast(Float*, malloc(sizeof(Float)));
//        number->is_float = true;
//        number->foi.f = f;
//        return number;
//    }
//
// So now, what if you have a Number* you want to cast?
//
//    void Process_Float(Float* f) { ... }
//
//    void Do_Something(Number* num) {
//       if (num->is_float) {
//           Float* f = cast(Float*, num);
//           Process_Float(f);
//       }
//    }
//
// Because Float* is not a smart pointer class, there's not a place in typical
// C++ to add any runtime validation at the moment of casting.  But cast()
// macro is based on a `CastHook` template you can inject any validation for
// that pointer pairing that you want:
//
//    template<>
//    struct CastHook<const Number*,const Float*> {  // const pointers! [1]
//        static void Validate_Bits(const Number* num) {
//            assert(num->is_float);
//        }
//    };
//
// This way, whenever you cast from a Number* to a Float*, debug builds can
// check that the number actually was allocated as a float.  You can also do
// partial specialization of the cast helper, and do checks on the types
// being cast from... here's the same helper done with partial specialization
// just to give you the idea of the mechanism:
//
//    template<typename V>
//    struct CastHook<const Number*,const V*> {  // const pointers! [1]
//        static void Validate_Bits(const V* v) {
//            static_assert(std::is_same<V, Float>::value, "Float expected");
//            assert(num->is_float);
//        }
//    };
//
// 1. For pointer types, the system consolidates the dispatch mechanism based
//    on const pointers.  This is the natural choice for the general mechanic
//    because it is the most constrained (mutable pointers can be made const,
//    and have const methods called on them, not necessarily vice versa).
//    Hence mutable casts from Number* to Float* above runs the same code,
//    while returning the correct mutable output from the cast()...and it
//    correctly prohibits casting from a const Number* to a mutable Float*.
//
// 2. This has to be an object template and not a function template, in order
//    to allow partial specialization.  Without partial specialization you
//    can't provide a default that doesn't create ambiguities with the
//    SFINAE that come afterwards.
//
// 3. The CastHook classes do not use references in their specialization.
//    So don't write:
//
//        struct CastHook<Foo<X>&, Y*>
//          { static void Validate_Bits(Foo<X>& foo) { ... } }
//
//    It won't ever match since the reference was removed by the macro.  But
//    do note you can leave the reference on the Validate_Bits arg if needed:
//
//        struct CastHook<Foo<X>, Y*>  // note no reference on Foo<X>
//          { static void Validate_Bits(Foo<X>& foo) { ... } }
//
// 4. Null pointer casts are dispatched to the hook rather than intercepted in
//    the cast machinery.  This is intentional for two reasons:
//
//    a) Policy belongs in the hook.  Most hooks return early on null (there
//       are no bits to validate), but a hook can just as well crash or
//       assert--making null casts to that type a hard error in debug builds.
//       Centralizing the check in the machinery would silently impose the
//       "allow null" policy on every type.
//
//    b) The cost stays where it is already paid.  Adding a null branch in the
//       cast machinery would affect every cast regardless of type or nullness.
//       In the hook, the check is compiled away entirely for the default
//       (no-op) hook.
//
//    The conventional hook null-guard pattern is:
//
//        if (not p)
//            return;  // null is allowed; nothing to validate
//
//    Omit or replace this guard to make null casts a hard error for the type.
//
// 5. Specialized hooks narrow `legal` by declaring a type list and deriving
//    the value from it:
//
//        template<typename F>
//        struct CastHook<const F*, const Float*> {
//            DECLARE_C_TYPE_LIST(allowed, void, Byte, Number);
//            static const bool legal = allowed::contains<F>::value;
//
//            static void Validate_Bits(const F* p) {
//                if (not p)
//                    return;  // null is allowed
//                assert(raw_cast(const Number*, p)->is_float);
//            }
//        };
//
//    The cast machinery (overloads 2/3/4) then static_asserts `legal` before
//    calling Validate_Bits, so the From-type check fires for cast() and
//    raw_cast() alike.  The STATIC_ASSERT in Validate_Bits is not needed.
//
//    fast_cast() bypasses all of this deliberately.
//

template<typename V, typename T>
struct CastHook {  // object template for partial specialization [2]
    static const bool legal = true;  // unconstrained by default; specialized
                                     // hooks narrow this with a type list [5]
    NEEDFUL_ALWAYS_INLINE static void Validate_Bits(V v) {
        (void)(v);  // can't use NEEDFUL_UNUSED: in C++ that calls Unused_Helper
                    // which *corrupts* the variable--the opposite of what we
                    // want for a no-op default hook.
    }
};


//=//// CastLegalityChecker: COMPILE-TIME LEGALITY ASSERT /////////////////=//
//
// Used by raw_cast() to enforce the same From-type whitelist as cast(),
// without paying any runtime cost.  CastHook<From,To>::legal is a static
// const bool evaluated at instantiation; this struct's static_assert fires
// if the types are not in the allowed set for the hook.
//
// raw_cast uses NEEDFUL_DUMMY_INSTANCE to trigger instantiation: the struct
// constructor is trivial and the optimizer (or NEEDFUL_ALWAYS_INLINE) removes
// all traces from codegen.
//
// IsBasePtrOf is a helper that only applies std::is_base_of when both types
// are pointers.  Using `is_base_of<remove_pointer_t<F>, remove_pointer_t<T>>`
// directly, MSVC would instantiate it even for non-pointer types (e.g. when
// casting NoneStruct -> OptionWrapper<SymId>), which instantiates the wrapper
// template and triggers C4623 (deleted default constructor warning-as-error).
//

// IsBasePtrOf<F*, T*>: true when F is a base class of T.
// I.e., casting F* -> T* is a downcast: you claim to know the object is T.
//
template<typename From, typename To>
struct IsBasePtrOf {
    static const bool value = false;
};

template<typename F, typename T>
struct IsBasePtrOf<F*, T*> {
    static const bool value = std::is_base_of<F, T>::value;
};

// IsVoidPtrCast<From, To>: true when one side is void* and the other is any
// pointer type.  void* is a universal "base" in C: any pointer converts to it
// implicitly, and void* can be cast back to any pointer explicitly.  Since
// void is not a C++ class, is_base_of won't catch it -- so we handle it
// explicitly here.
//
template<typename From, typename To>
struct IsVoidPtrCast {
    static const bool value =
        (std::is_void<typename std::remove_pointer<From>::type>::value
            and std::is_pointer<To>::value)
        or (std::is_pointer<From>::value
            and std::is_void<typename std::remove_pointer<To>::type>::value);
};

template<typename From, typename To>
struct CastLegalityChecker {
    static_assert(
        CastHook<From, To>::legal
        or IsBasePtrOf<From, To>::value   // downcast: F is base of T
        or IsVoidPtrCast<From, To>::value, // void* <-> any pointer
        "raw_cast: source type not accepted for this target type"
    );
};


//=//// cast(): HOOKABLE CAST /////////////////////////////////////////////=//
//
// This is the form of hookable cast you should generally reach for.
//
// USAGE:
//    T result = cast(T, value);
//
// The five overloads of Hookable_Cast_Helper are:
//
//   1. basic -> basic: constexpr static_cast (fast path, no hooks)
//   2. non-basic non-rewrappable -> basic: hooked, pointer<->int rejected
//   3. non-rewrappable -> non-basic: general pointer/class/array casts
//   4. semantic rewrappable -> re-wrapped: preserves Option/Result
//   5. non-semantic rewrappable -> extracted: strips Sink/Need/Exact/etc.
//
// Non-template wrappers (plain structs like Heart/Type that expose
// `wrapped_type` for introspection but aren't template instantiations)
// are NOT rewrappable, so they route through overloads 1-3 like regular
// types--their own conversion operators handle the casting naturally.
//


//=//// OVERLOAD 1: basic -> basic (int, enum, bool) //////////////////////=//
//
// Why it exists: Fundamentals and enums can bind to `const&` which allows
// constexpr, and static_cast between them is always valid.  This is the
// fast path that avoids reinterpret_cast entirely.  Rewrappable wrappers
// (e.g. Need(int)) are routed to overloads 4/5 instead.
//
template<typename To, typename From>
enable_if_t<
    IsBasicType<From>::value and IsBasicType<To>::value
        and not IsRewrappable<From>::value,  // rewrappable -> overload 4/5
    To
>
constexpr Hookable_Cast_Helper(const From& from) {
    return static_cast<To>(from);  // static_cast can be constexpr
}


//=//// OVERLOAD 2: non-basic non-wrapped -> basic ////////////////////////=//
//
// Why it exists: Catches casts where the source is non-basic (pointer, class)
// but the target is basic (int, enum, bool).  Can't use universal references
// (overload 3) because the target is basic, and can't merge with overload 1
// because the source isn't basic.  A key role is rejecting pointer<->integer
// casts with a clear static_assert directing you to i_cast()/p_cast().
//
template<typename To, typename From>
enable_if_t<
    (not std::is_array<remove_reference_t<From>>::value
        and not IsBasicType<From>::value
        and not IsRewrappable<From>::value  // rewrappable -> overload 4/5
    ) and (
        IsBasicType<To>::value
    ),
    To
>
Hookable_Cast_Helper(const From& from) {
    using ConstTo = needful_constify_t(To);

    static_assert(
        not (std::is_pointer<From>::value and not std::is_pointer<To>::value)
        and
        not (not std::is_pointer<From>::value and std::is_pointer<To>::value),
        "use needful_pointer_cast() [p_cast()] for pointer <-> integer casts"
    );

  #if NEEDFUL_CAST_CALLS_HOOKS
    using ConstFrom = needful_constify_t(From);
    static_assert(
        CastHook<ConstFrom, ConstTo>::legal
        or IsBasePtrOf<ConstFrom, ConstTo>::value
        or IsVoidPtrCast<ConstFrom, ConstTo>::value,
        "cast: source type not accepted for this target type");
    CastHook<ConstFrom, ConstTo>::Validate_Bits(from);
  #endif

    return needful_c_cast(ConstTo, from);
}


//=//// OVERLOAD 3: non-wrapped -> non-basic (pointers, classes, arrays) //=//
//
// Why it exists: The general-purpose overload for unwrapped types where the
// target is non-basic (typically pointer-to-pointer casts).  Uses universal
// references (FromRef&&) so arrays like `unsigned char[64]` deduce correctly
// as references.  This is where CastHook validation fires for ordinary
// pointer casts, enabling debug-build checks (e.g. verifying a Number*
// really is a Float* before downcasting).
//
// 1. Arrays (e.g. `unsigned char[64]`) were once handled by a separate
//    overload taking `const FromRef&`.  They are now handled uniformly by
//    the universal reference overload (`FromRef&&`), which deduces arrays
//    as references (e.g. `FromRef = int(&)[10]`).  The only difference in
//    the body is that CastHook dispatch uses `decay_t` for arrays (to get
//    the pointer type) vs. `needful_unwrapped_if_wrapped_type` otherwise.
//
// 2. When a pointer is held in a const member (e.g. inside DowncastHolder's
//    `operator To() const`), accessing it through `this` adds top-level
//    const to the pointer itself: `T*` becomes `T* const`.  CastHook
//    specializations are all written as `CastHook<const F*, const T*>` -- the
//    "pointer-to-const" pattern.  If we passed `T* const` through to
//    needful_constify_t directly, it would produce `const T* const` (via the
//    `ConstifyHelper<T* const>` specialization), which does NOT match `const
//    F*` in any partial specialization, falling through to the default no-op
//    hook.  Stripping the pointer's own const first (remove_const_t) ensures
//    `T* const` normalizes to `T*` before constify produces `const T*`, which
//    matches the specializations as intended.
//
template<
    typename To,
    typename FromRef,
    typename ResultType = needful_merge_const_t(  // lenient cast
        remove_reference_t<FromRef>, To
    )
>
enable_if_t<
    not IsRewrappable<remove_reference_t<FromRef>>::value
        and not std::is_fundamental<To>::value
        and not std::is_enum<To>::value,
    ResultType
>
Hookable_Cast_Helper(FromRef&& from)  // && is why helper is a function! [A]
{
    using From = remove_reference_t<FromRef>;
    using ConstTo = needful_constify_t(To);

    static_assert(
        not is_function_pointer<From>::value
        and not is_function_pointer<To>::value,
        "Use f_cast() for function pointer casts"
    );

  #if NEEDFUL_CAST_CALLS_HOOKS
    using HookFrom = conditional_t<  // arrays must decay [1]
        std::is_array<From>::value,
        decay_t<From>,
        remove_const_t<From>  // strip T* const -> T* so constify -> const T* [2]
    >;
    using ConstFrom = needful_constify_t(HookFrom);
    static_assert(
        CastHook<ConstFrom, ConstTo>::legal
        or IsBasePtrOf<ConstFrom, ConstTo>::value
        or IsVoidPtrCast<ConstFrom, ConstTo>::value,
        "cast: source type not accepted for this target type");
    CastHook<ConstFrom, ConstTo>::Validate_Bits(static_cast<ConstFrom>(from));
  #endif

    return needful_mutable_cast_unchecked(
        ResultType,  // passthru const on const mismatch (lenient)
        needful_c_cast(ConstTo, std::forward<FromRef>(from))
    );
}


//=//// OVERLOAD 4: semantic wrapper -> re-wrapped result /////////////////=//
//
// Why it exists: Semantic wrappers (Option, Result) carry meaning beyond the
// raw type--their wrapping is part of the data's contract.  Cast must not
// silently strip them.  Instead, the inner value is cast and re-wrapped in
// the same template: `cast(Stump*, Result(Stub*))` -> `Result(Stump*)`.
// This is essential for patterns like `panic_if_failed(cast(T, result_expr))`
// where the Result wrapper must survive for `%` extraction, and for Option
// where engaged/disengaged state must be preserved.
//
template<
    typename To,
    typename FromWrapperRef,
    typename From = remove_reference_t<FromWrapperRef>,
    typename InnerFrom = needful_unwrapped_type(From),
    typename CastResult = needful_merge_const_t(  // lenient cast
        InnerFrom, To
    ),
    typename ResultType = needful_rewrap_type(From, CastResult)
>
enable_if_t<
    IsRewrappable<From>::value
        and IsWrapperSemantic<From>::value,
    ResultType
>
Hookable_Cast_Helper(const FromWrapperRef& from_wrapper)
{
    using ConstTo = needful_constify_t(To);

    static_assert(
        not is_function_pointer<InnerFrom>::value
        and not is_function_pointer<To>::value,
        "Use f_cast() for function pointer casts"
    );

    const InnerFrom& inner = NEEDFUL_EXTRACT_INNER(InnerFrom, from_wrapper);

  #if NEEDFUL_CAST_CALLS_HOOKS
    using ConstFrom = needful_constify_t(InnerFrom);  // hooks see raw type
    static_assert(
        CastHook<ConstFrom, ConstTo>::legal
        or IsBasePtrOf<ConstFrom, ConstTo>::value
        or IsVoidPtrCast<ConstFrom, ConstTo>::value,
        "cast: source type not accepted for this target type");
    CastHook<ConstFrom, ConstTo>::Validate_Bits(inner);
  #endif

    CastResult cast_inner = needful_mutable_cast_unchecked(  // rewrap
        CastResult,
        needful_c_cast(ConstTo, inner)
    );
    return ResultType{cast_inner};
}


//=//// OVERLOAD 5: non-semantic wrapper -> extracted result ///////////////=//
//
// Why it exists: Non-semantic wrappers (Sink, Need, Exact, Contra, etc.)
// describe parameter-passing conventions, not data state.  Once you cast,
// you're done with the convention, so cast strips the wrapper and returns
// the raw inner value.  The inner value is accessed via reinterpret_cast on
// the standard-layout first member, bypassing conversion operators that may
// have side effects (e.g. Sink's corruption semantics).
//
template<
    typename To,
    typename FromWrapperRef,
    typename From = remove_reference_t<FromWrapperRef>,
    typename InnerFrom = needful_unwrapped_type(From),
    typename ResultType = needful_merge_const_t(  // lenient cast
        InnerFrom, To
    )
>
enable_if_t<
    IsRewrappable<From>::value
        and not IsWrapperSemantic<From>::value,
    ResultType
>
Hookable_Cast_Helper(const FromWrapperRef& from_wrapper)
{
    using ConstTo = needful_constify_t(To);

    static_assert(
        not is_function_pointer<InnerFrom>::value
        and not is_function_pointer<To>::value,
        "Use f_cast() for function pointer casts"
    );

    const InnerFrom& inner = NEEDFUL_EXTRACT_INNER(InnerFrom, from_wrapper);

  #if NEEDFUL_CAST_CALLS_HOOKS
    using ConstFrom = needful_constify_t(InnerFrom);  // hooks see raw type
    static_assert(
        CastHook<ConstFrom, ConstTo>::legal
        or IsBasePtrOf<ConstFrom, ConstTo>::value
        or IsVoidPtrCast<ConstFrom, ConstTo>::value,
        "cast: source type not accepted for this target type");
    CastHook<ConstFrom, ConstTo>::Validate_Bits(inner);
  #endif

    return needful_mutable_cast_unchecked(
        ResultType,  // passthru const on const mismatch (lenient)
        needful_c_cast(ConstTo, inner)
    );
}

//=//// ImplicitCastBlocker: REJECT cast() WHERE NO CAST IS NEEDED ////////=//
//
// When NEEDFUL_CAST_REJECTS_IMPLICIT is on, cast() between raw pointers
// refuses conversions that need no cast at all (or are no-ops), since
// writing one usually signals a misunderstanding of what type you had.
// generic_cast() does not go through this, so generic macros use that.
//
// 1. Casts to void* are exempt: printf("%p") and other variadic arguments
//    get no implicit conversion, so cast(void*, p) is legitimately needed.
//
// 2. A static_assert in a class template fires once per instantiation, so
//    with only <From, To> as parameters, every cast after the first one of
//    the same types would go unreported.  Adding __LINE__ makes each call
//    site its own instantiation.  (__LINE__ and not __COUNTER__, because
//    __COUNTER__ inside an inline function in a header could differ between
//    translation units, which violates the one-definition rule.)  Two bad
//    casts of the same types on the same line number report once.
//
// 3. It's instantiated through sizeof() (NEEDFUL_DUMMY_INSTANCE), so no
//    function or object is emitted, even in unoptimized builds.
//
template<typename FromRaw, typename To>
struct ImplicitCastCheck {  // computed once per <From, To>
    using From = remove_cv_t<remove_reference_t<FromRaw>>;  // T* const => T*
    using ToBare = remove_cv_t<To>;

    static const bool both_pointers =
        std::is_pointer<From>::value and std::is_pointer<ToBare>::value;

    static const bool to_void = both_pointers  // exempt [1]
        and std::is_void<remove_cv_t<remove_pointer_t<ToBare>>>::value;

    static const bool same = both_pointers and not to_void
        and std::is_same<From, ToBare>::value;

    static const bool same_modulo_const = both_pointers and not to_void
        and not same
        and std::is_same<
            needful_constify_t(From), needful_constify_t(ToBare)
        >::value;

    static const bool implicit = both_pointers and not to_void
        and not same and not same_modulo_const
        and std::is_convertible<From, ToBare>::value;
};

template<typename FromRaw, typename To, int line>  // line per call site [2]
struct ImplicitCastBlocker {
  #if NEEDFUL_CAST_REJECTS_IMPLICIT
    using Check = ImplicitCastCheck<FromRaw, To>;

    static_assert(not Check::same,
        "cast() not needed: same type (generic_cast() in generic code)");
    static_assert(not Check::same_modulo_const,
        "cast() not needed: types differ only in const (m_cast() to remove)");
    static_assert(not Check::implicit,
        "cast() not needed: implicit upcast (generic_cast() in generic code)");
  #endif
};

#undef needful_lenient_hookable_cast
#define needful_lenient_hookable_cast(T,expr) \
    (NEEDFUL_DUMMY_INSTANCE(needful::ValistCastBlocker<decltype(expr), T>), \
        NEEDFUL_DUMMY_INSTANCE(  /* sizeof(), no codegen [3] */ \
            needful::ImplicitCastBlocker<decltype(expr), T, __LINE__> \
        ), \
        needful::Hookable_Cast_Helper<T>(expr))  // func: universal refs [A]


//=//// generic_cast(): cast() THAT ALSO ALLOWS UPCASTS ///////////////////=//
//
// When a CastHook restricts which types may be cast to a target (by defining
// `legal`), cast() refuses an upcast (Derived* => Base*) unless the hook
// lists it.  That's on purpose: the conversion is implicit, so writing a
// cast for it usually means a misunderstanding, and "you didn't need a cast
// here" is worth being told.
//
// But a generic macro doesn't know what it was handed:
//
//     #define Assert_Is_Float(n)  assert(Is_Float(generic_cast(Number*, (n))))
//
// If `n` is a void* that's a cast worth checking, and if it's a Float* it's
// an upcast.  The macro needs one spelling that takes both.  That used to
// mean c_cast(), which gives up the hooks entirely.  generic_cast() doesn't:
//
// * An upcast (or same-type cast) is accepted without consulting the hook's
//   `legal` list.  The hook's Validate_Bits() still runs.
//
// * Anything else is exactly cast(): same legality check, same validation.
//
// Don't use it outside generic code.  If you know the types, cast() tells
// you more.
//
// 1. Only raw pointers get the upcast allowance.  Wrapped types (Option(T*)
//    and such) go straight to cast().
//
// 2. The trailing return type is spelled out rather than deduced.  Deducing
//    it would make compilers instantiate the body where the cast is written,
//    and so use CastHook before a client's specializations are seen.
//

template<typename From, typename To, typename Enable = void>
struct IsUpcastPtr : std::false_type {};  // [1]

template<typename F, typename T>
struct IsUpcastPtr<F*, T*, enable_if_t<
    std::is_class<F>::value and std::is_class<T>::value
>> : std::is_base_of<remove_const_t<T>, remove_const_t<F>> {};

template<
    typename To,
    typename FromRef,
    typename ResultType = needful_merge_const_t(  // lenient cast
        remove_reference_t<FromRef>, To
    )
>
enable_if_t<
    IsUpcastPtr<decay_t<FromRef>, To>::value,
    ResultType
>
Generic_Cast_Helper(FromRef&& from)
{
    using ConstTo = needful_constify_t(To);

  #if NEEDFUL_CAST_CALLS_HOOKS
    using ConstFrom = needful_constify_t(decay_t<FromRef>);
    CastHook<ConstFrom, ConstTo>::Validate_Bits(static_cast<ConstFrom>(from));
  #endif

    return needful_mutable_cast_unchecked(
        ResultType,  // passthru const on const mismatch (lenient)
        needful_c_cast(ConstTo, std::forward<FromRef>(from))
    );
}

template<typename To, typename FromRef>
auto Generic_Cast_Helper(FromRef&& from)
    -> enable_if_t<  // spelled out, not deduced [2]
        not IsUpcastPtr<decay_t<FromRef>, To>::value,
        decltype(Hookable_Cast_Helper<To>(std::forward<FromRef>(from)))
    >
{
    return Hookable_Cast_Helper<To>(std::forward<FromRef>(from));
}

#undef needful_generic_cast
#define needful_generic_cast(T,expr) \
    (NEEDFUL_DUMMY_INSTANCE(needful::ValistCastBlocker<decltype(expr), T>), \
        needful::Generic_Cast_Helper<T>(expr))


//=//// RIGID CAST FORMS /////////////////////////////////////////////////=//
//
// By default, cast() and raw_cast() are lenient, meaning if you try to cast
// a const expression to a mutable type, rather than giving a compile-time
// error, the expression will be cast but with constness applied to the
// output type.  This is useful for many cases (such as making a polymorphic
// macro that can make either a const or mutable pointer based on the
// input expression.)  But if you really want to ensure that when you target
// a mutable type you get a mutable expression, the "Rigid" forms of the
// cast macros add a static assert to the non-rigid forms that stops them
// from doing their passthru behavior.
//

template<typename From, typename To>
struct RigidCastAsserter {
    static_assert(
        not (
            not needful_is_constlike_v(To)
            and needful_is_constlike_v(From)
        ),
        "rigid_hookable_cast() won't pass thru constness on mutable casts"
    );
};

#undef needful_rigid_hookable_cast
#define needful_rigid_hookable_cast(T,expr) \
    (NEEDFUL_DUMMY_INSTANCE(needful::RigidCastAsserter< \
        needful::remove_reference_t<decltype(expr)>, \
        T \
    >), \
    needful_lenient_hookable_cast(T, (expr)))

#undef needful_rigid_unhookable_cast
#define needful_rigid_unhookable_cast(T,expr) \
    (NEEDFUL_DUMMY_INSTANCE(needful::RigidCastAsserter< \
        needful::remove_reference_t<decltype(expr)>, \
        T \
    >), \
    needful_lenient_unhookable_cast(T, (expr)))


//=//// upcast(): CAST THAT WOULD BE SAFE FOR PLAIN ASSIGNMENT ///////////=//
//
// Upcast behaves like assignment/copy-init conversion: anything that would
// be safe through a normal assignment.  The name emphasizes conversion
// direction (up the hierarchy / along an implicit path), not a generic
// "cast anything" escape hatch.
//
// No checking is needed (none would have been done for an assignment).
//
// It preserves the constness of the input type.
//

template<typename From, typename To>
struct UpcastHelper {
    using type = needful_mirror_const_t(From, To);

    static_assert(
        needful_is_deep_pointer_convertible_v(From, type),
        "upcast() cannot implicitly convert expression to type T"
    );
};

#undef needful_upcast
#define needful_upcast(T,expr) \
    ((typename needful::UpcastHelper< \
        needful::remove_reference_t<decltype(expr)>, \
        T \
    >::type)(expr))


//=//// downcast: SINGLE-ARITY CAST THAT ONLY ALLOWS DOWNCASTING //////////=//
//
//   https://en.wikipedia.org/wiki/Downcasting
//
// A technique that Needful codebases can use is to use inheritance of types
// when built as C++, but not when built as C.  The C build can define the
// "base class" just by void*, and the C++ build can define base classes
// using the empty base class optimization.
//
// We can introduce some safety in these casting hierarchies while still
// getting brevity.
//
// 1. Sadly, every method for trying to parameterize the DowncastHolder with
//    either hookable casting or unhookable casting leads to either uglier
//    incomprehensible code, or added runtime cost in debug builds (or both!)
//    Using a macro to do the work seems the best way.
//
// 2. Although it's called "downcast" it can actually be used with things
//    that aren't classes, e.g. you can downcast a void* to an int*.  If
//    the reverse conversion is legal, that's what's allowed.
//
// 3. By making DowncastHolder [[nodiscard]], it's safe to use with things
//    like return_if_failed() and catch_if_failed():
//
//       return_if_failed (Derived* derived = downcast Get_Base_Ptr());
//
// 4. See remarks in Option(T) about why * is used here to combine better
//    with the ->* used by Result(T) extraction, and why << is avoided due to
//    some compilers issuing warnings.  The same issues apply to downcast.
//
// 5. Holder can't declare `Holder() = delete`: since C++20, a class with
//    any user-declared constructor is not an aggregate, so `Holder<T>{value}`
//    stops compiling.  But when From has no default constructor (as with
//    ResultWrapper), MSVC's C4623 then flags the implicitly deleted one.
//    It's harmless, so it's silenced.  See /setup#c4623
//

#define NEEDFUL_DEFINE_DOWNCAST_HELPERS(BaseName, hookability) /* ugh [1] */ \
    template<typename From> \
    struct NEEDFUL_NODISCARD BaseName##Holder { /* NODISCARD needed [3] */ \
        From f; /* trivially constructible only (fastest for debug) */\
        \
        template< /* "downcast" means "reverse is_convertible" [2] */ \
            typename To, \
            typename = enable_if_t< \
                needful_is_deep_pointer_convertible_v( \
                    needful_constify_t(To), \
                    needful_constify_t(From) \
                ) \
            > \
        > \
        operator To() const \
            { return needful_lenient_##hookability##_cast(To, f); } \
    }; \
    \
    struct BaseName##Maker { \
        template<typename T> \
        BaseName##Holder<remove_reference_t<T>> \
        operator*(const T& value) const { /* * lower than ->* [4] */ \
            return BaseName##Holder<remove_reference_t<T>>{value}; \
        } \
    }; \
    \
    constexpr BaseName##Maker g_##BaseName##_maker{}

#if defined(_MSC_VER)  // Holder must stay an aggregate [5]
  #pragma warning(push)
  #pragma warning(disable: 4623)  // "default constructor implicitly deleted"
#endif

NEEDFUL_DEFINE_DOWNCAST_HELPERS(HookableDowncast, hookable);
NEEDFUL_DEFINE_DOWNCAST_HELPERS(UnhookableDowncast, unhookable);

#if defined(_MSC_VER)
  #pragma warning(pop)
#endif

#undef NEEDFUL_DEFINE_DOWNCAST_HELPERS  // macro need not leak

#undef needful_hookable_downcast
#define needful_hookable_downcast \
    needful::g_HookableDowncast_maker *  // * lower than ->* [4]

#undef needful_unhookable_downcast
#define needful_unhookable_downcast \
    needful::g_UnhookableDowncast_maker *  // * lower than ->* [4]


//=//// INTEGER-LIKE CAST /////////////////////////////////////////////////=//
//
// NOTE: Usually i_cast() acts like just a C-style cast, and ii_cast() is
// mapped to this cast behavior.  It's because using this cast for all simple
// integer casts in every build slows it down *dramatically*.  See %needful.h
// for more information, and only use ii_cast() when you know you are
// dealing with a wrapper...most useful on hot paths.
//
//=////////////////////////////////////////////////////////////////////////=//
//
// i_cast(T, expr) signals "both sides of this conversion are conceptually
// integer-like data".  Its goal is zero runtime cost in debug builds, and
// because it sidesteps Needful wrappers it can actually be faster than a
// C-style cast (though Needful wrappers are debug-only, so this is only a
// concern in debug builds... C casts won't run conversions when the wrapper
// is not there)
//
//     int n = i_cast(int, some_enum);    // enum -> int
//     Byte b = i_cast(Byte, big_int);    // narrowing int -> int
//     int n = i_cast(int, opt_enum);     // Option(Enum) -> int (unwraps)
//     Heart h = i_cast(Heart, byte);     // int -> wrapper class
//
// WHY NOT JUST USE cast()?
//
// cast() is a function (Hookable_Cast_Helper), not a macro expression.
// Even in simple cases like `cast(int, some_enum)`, the compiler emits a
// function call in unoptimized debug builds.  This matters in hot paths
// where integer constants are converted thousands of times per second.
//
// cast() *must* be a function because it relies on universal references
// (&&) for array deduction, needs multiple overloads for wrapper semantics
// (rewrap-vs-extract), and calls CastHook::Validate_Bits for runtime
// validation.  None of that machinery can collapse to a bare cast
// expression.  i_cast can, because integer-like conversions don't need
// any of it--the C-style cast does the right thing directly.
//
// WHAT GUARANTEES DOES i_cast ACTUALLY MAKE?
//
// For raw int/enum sources, the guarantee is real: the static_asserts reject
// pointers (use p_cast), function pointers (use f_cast), and non-convertible
// class types.  For Needful wrappers, it additionally verifies the deeply
// unwrapped leaf is integral/enum (needful wrappers are not supposed to have
// any more "runtime truth" than their raw types).
//
// For non-Needful class types, i_cast relaxes to "convertible": if either
// side is a class constructible/convertible from the other, the cast is
// allowed.  This means class-to-class casts slip through on convertibility
// alone.  That's a deliberate trade-off: i_cast won't break when a plain
// integer gets wrapped in a non-Needful class later.  At that point i_cast
// becomes commentary--"this is integer-like"--rather than a hard enforcement.
// That's acceptable; the alternative (refusing class targets and forcing
// everything to c_cast) gives i_cast() poor invariants.
//
// IMPLEMENTATION NOTES:
//
// - IntegerCastHelper<T> is a single-type struct (not paired <To,From>), so
//   the compiler instantiates O(N+M) of them instead of O(N*M).  This avoids
//   the combinatoric explosion that a paired IntegerCastHelper<To,From> would
//   cause across pervasive use sites.
//
// - NEEDFUL_MATERIALIZE_PRVALUE(expr) binds expr to a same-type const
//   ref and takes its address.  This forces temporary materialization
//   so even prvalues get a stack location we can pointer-reinterpret.
//   The outer *c_cast(const ExtractType*, ...) dereferences through
//   the reinterpreted pointer--zero cost, no conversion operator call.
//

template<typename T>
struct IntegerCastHelper {
    using type = needful_deeply_unwrapped_type(T);

    static_assert(
        std::is_integral<type>::value or std::is_enum<type>::value
            or std::is_class<type>::value,  // class fair game, if they convert
        "invalid i_cast() - source must be integer, enum, or class type"
    );
};

#define Needful_Integer_Cast_Validate(T) \
    NEEDFUL_DUMMY_INSTANCE(needful::IntegerCastHelper<T>::type)

#undef needful_integer_cast
#define needful_integer_cast(T,expr) \
    (Needful_Integer_Cast_Validate(T), \
    needful_c_cast(T, \
        *needful_c_cast( \
            const typename needful::IntegerCastHelper< \
                needful::remove_reference_t<decltype(expr)> \
            >::type *, \
            NEEDFUL_MATERIALIZE_PRVALUE(expr))))


//=//// POINTER CAST //////////////////////////////////////////////////////=//
//
// p_cast(TP, expr) is for conversions where exactly one side is a pointer
// and the other is not (int -> pointer or pointer -> int).  Zero runtime
// cost: struct validates at compile time, macro body is a bare C-style cast.
//
//     int i = p_cast(int, some_ptr);       // pointer -> int
//     Foo* p = p_cast(Foo*, some_intptr);   // int -> pointer
//

template<typename To, typename From>
struct PointerCastHelper {
    static constexpr bool to_is_pointer =
        std::is_pointer<To>::value or std::is_array<To>::value
            or std::is_same<std::nullptr_t, To>::value;
    static constexpr bool from_is_pointer =
        std::is_pointer<From>::value or std::is_array<From>::value
            or std::is_same<std::nullptr_t, From>::value;

    static_assert(
        to_is_pointer != from_is_pointer,
        "invalid p_cast() - exactly one side must be a pointer (or array)"
    );
};

#undef needful_pointer_cast
#define needful_pointer_cast(T,expr) \
    (NEEDFUL_DUMMY_INSTANCE(needful::PointerCastHelper< \
        T, needful::remove_reference_t<decltype(expr)>>), \
    needful_c_cast(T, (expr)))


//=//// FUNCTION POINTER CAST /////////////////////////////////////////////=//
//
// Function pointer casting is a nightmare, and there's nothing all that
// productive you could really do with it if cast() allowed you to hook it
// in terms of validating the "bits".  You can really only make it legal to
// cast from certain function pointer types to others.  Rather than making
// cast() bend itself into a pretzel to accommodate all the quirks of
// function pointers, this defines a separate `f_cast()`.
//
// Stylized so that it costs nothing at runtime, even in debug builds.
//

template<typename To, typename From>
struct FunctionPointerCastHelper {
    using ToDecayed = decay_t<To>;
    using FromDecayed = decay_t<From>;

    static_assert(
        is_function_pointer<FromDecayed>::value
            and is_function_pointer<ToDecayed>::value,
        "f_cast() requires both source and target to be function pointers"
    );

    using type = ToDecayed;
};

#undef needful_function_cast
#define needful_function_cast(T,expr) \
    (reinterpret_cast< \
        typename needful::FunctionPointerCastHelper<T,decltype(expr)>::type \
    >(expr))
