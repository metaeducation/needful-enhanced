//
//  file: %cplusplus-needfuls.hpp
//  summary: "Performs #includes of macro overrides of %needful.h with C++"
//  homepage: https://needful.metaeducation.com/setup
//
//=////////////////////////////////////////////////////////////////////////=//
//
// Copyright 2015-2026 metaeducation.com
//
// Licensed under the MIT License
//
// https://en.wikipedia.org/wiki/MIT_License
//
//=////////////////////////////////////////////////////////////////////////=//
//
// While %needful.h is specifically stylized to be a single-file header, the
// C++ implementation of the wrapper classes in Needful is complicated enough
// that it is split into multiple files--as many as it seems necessary.
//
// But remember: if you're shipping your source code to someone to build,
// all they need is %needful.h - so you could go ahead and commit it to your
// source tree.  Then the only people who have to worry about getting a copy
// of the C++ implementation are those who want to do active development on
// it and get the benefits of the advanced compile-time checks.
//
// WARNING: Once you have the checks, you won't want to develop without them!
//
//=//// NOTES /////////////////////////////////////////////////////////////=//
//
// A. All the required #include statements for the advanced features are kept
//    here in %cplusplus-needfuls.h for transparency, so you can see what all
//    gets included.
//


#if !defined(NEEDFUL_H_INCLUDED)
    #error "You must include needful.h before cplusplus-needfuls.hpp"
#endif

#if !defined(__cplusplus)
    #error "You must include cplusplus-needfuls.hpp only in C++ builds"
#endif

#define NEEDFUL_ENHANCED_EXPECTED_VERSION_MAJOR  0
#define NEEDFUL_ENHANCED_EXPECTED_VERSION_MINOR  0
#define NEEDFUL_ENHANCED_EXPECTED_VERSION_PATCH  0

#define NEEDFUL_ENHANCED_EXPECTED_VERSION \
  NEEDFUL_VERSION_ENCODE( \
    NEEDFUL_ENHANCED_EXPECTED_VERSION_MAJOR, \
    NEEDFUL_ENHANCED_EXPECTED_VERSION_MINOR, \
    NEEDFUL_ENHANCED_EXPECTED_VERSION_PATCH \
  )

#if NEEDFUL_VERSION != NEEDFUL_ENHANCED_EXPECTED_VERSION
  #error "needful.h and needful-enhanced have mismatched compatibility versions"
#endif


//=//// <utility> FOR std::forward() //////////////////////////////////////=//
//
// <type_traits> is already included by needful.h to implement the nocast
// facility, required for C++ builds (even with NEEDFUL_NO_ENHANCEMENTS).
// For the uninitiated: type traits enables most of the magic that Needful
// does...it's a library of queries you can perform at compile-time, and guide
// the behavior of things from the answers:
//
//      https://en.cppreference.com/w/cpp/header/type_traits.html
//
// It's a powerful static-analysis tool that comes built into the compiler
// you already have!
//
// However we also need <utility> here for std::forward().
//

#include <utility>


//=//// <atomic> FOR DEFAULT CORRUPTION COUNTDOWNS ////////////////////////=//
//
// Include <atomic> only when the corruption code path needs it:
//
// * corruption enabled,
// * pseudo-random countdown enabled,
// * not using custom synchronization hooks,
// * not explicitly single-threaded,
// * and not explicitly disabling atomics.
//

#if NEEDFUL_DOES_CORRUPTIONS
  #define NEEDFUL_CORRUPTION_USES_ATOMICS  0

  #if !defined(NEEDFUL_PSEUDO_RANDOM_CORRUPTIONS)
    #define NEEDFUL_CORRUPTION_PSEUDO_RANDOM_ON  1
  #elif NEEDFUL_PSEUDO_RANDOM_CORRUPTIONS
    #define NEEDFUL_CORRUPTION_PSEUDO_RANDOM_ON  1
  #else
    #define NEEDFUL_CORRUPTION_PSEUDO_RANDOM_ON  0
  #endif

  #if !defined(NEEDFUL_CORRUPTION_ASSUME_SINGLE_THREADED)
    #define NEEDFUL_CORRUPTION_IS_SINGLE_THREADED  0
  #elif NEEDFUL_CORRUPTION_ASSUME_SINGLE_THREADED
    #define NEEDFUL_CORRUPTION_IS_SINGLE_THREADED  1
  #else
    #define NEEDFUL_CORRUPTION_IS_SINGLE_THREADED  0
  #endif

  #if !defined(NEEDFUL_CORRUPTION_USE_ATOMICS)
    #define NEEDFUL_CORRUPTION_ATOMICS_REQUESTED  1
  #elif NEEDFUL_CORRUPTION_USE_ATOMICS
    #define NEEDFUL_CORRUPTION_ATOMICS_REQUESTED  1
  #else
    #define NEEDFUL_CORRUPTION_ATOMICS_REQUESTED  0
  #endif

  #if NEEDFUL_CORRUPTION_PSEUDO_RANDOM_ON
    #if !defined(NEEDFUL_DECLARE_ATOMIC_VAR)
      #if !defined(NEEDFUL_LOCK_VARIABLE)
        #if !defined(NEEDFUL_UNLOCK_VARIABLE)
          #if !NEEDFUL_CORRUPTION_IS_SINGLE_THREADED
            #if NEEDFUL_CORRUPTION_ATOMICS_REQUESTED
              #undef NEEDFUL_CORRUPTION_USES_ATOMICS
              #define NEEDFUL_CORRUPTION_USES_ATOMICS  1
            #endif
          #endif
        #endif
      #endif
    #endif
  #endif

  #if NEEDFUL_CORRUPTION_USES_ATOMICS
    #include <atomic>
  #endif

  #undef NEEDFUL_CORRUPTION_PSEUDO_RANDOM_ON
  #undef NEEDFUL_CORRUPTION_IS_SINGLE_THREADED
  #undef NEEDFUL_CORRUPTION_ATOMICS_REQUESTED
#endif


//=//// <stdint.h> FOR MAKING POINTERS FROM INTEGERS //////////////////////=//
//
// There's no portable way to cast an integer to a pointer in C++ without
// using uintptr_t or intptr_t.  %needful-corruption.h uses pointer assigns
// from integers to do fast corruption.
//

#include <stdint.h>


//=//// <iso646.h> for `and`, `not` etc. //////////////////////////////////=//
//
// In an attempt to make Needful as agnostic as possible in terms of its
// C interface, %needful.h uses ! and && and || instead of trying to make
// use of the C++ keywords `and`, `not`, etc.  But writing and maintaining
// the Needful overrides is a lot nicer using the keywords, so we use them.
//
// But MSVC doesn't enable them by default.  This is pretty crazy, because
// C++ compilers *should* define them, they're even in the C++98 standard!
//
// Note that while these "alternative tokens" are part of C++, they are not
// required to be recognized by the preprocessor.
//
//     #if not 0  // <-- This is NOT portable or standard!
//        ...
//
// So preprocessor directives have to use the symbols.
//

#if defined(_MSC_VER)
  #include <iso646.h>  // MSVC doesn't have `and`, `not`, etc. w/o this
#endif


//=//// NEEDFUL_DONT_INCLUDE_STDARG_H /////////////////////////////////////=//
//
// Not all clients necessarily want to #include <stdarg.h> ... it may not
// be available on the platform or could cause problems if included in some
// codebases.  Default to including it since it offers va_list protections
// people may not be aware are necessary, but allow it to be turned off.
//
// 1. MinGW defines va_list with `__attribute__((...))` and that leads to
//    warnings when mixed with template code.  You would have to use the
//    disablement `-Wignored-attributes`.  AI suggested trying to decay the
//    types but that just caused problems with other compilers, so the
//    easiest thing to do is just leave v_cast() as plain cast on MinGW.
//
//    *BUT* notice: this is actually a validation of why v_cast() exists in
//    the first place, and why it's good for you to be narrowed into your
//    casting of it by error messages given by other compilers!
//

#if !defined(NEEDFUL_DONT_INCLUDE_STDARG_H)
  #if defined(__MINGW32__) || defined(__MINGW64__)
    #define NEEDFUL_DONT_INCLUDE_STDARG_H  1  // avoid warnings [1]
  #else
    #define NEEDFUL_DONT_INCLUDE_STDARG_H  0  // safety by default!
  #endif
#endif

#if (! NEEDFUL_DONT_INCLUDE_STDARG_H)  // may not want to include it...
    #include <stdarg.h>  // ...but helps cast() catch bad va_list usages
#endif


//=//// FORWARD DEFINITIONS ///////////////////////////////////////////////=//
//
// This makes forward declarations of the wrappers.
//
// Sink() and Init() have an extra ability to convert things that are
// specifically convertible to outputs...some special types might be willing
// to write data only when fresh (e.g. there might be some additional meaning
// when non-fresh, like the location could hold a "setter" function that
// would need to run vs. accepting raw bits.)
//

namespace needful {
    struct NoneStruct {};  // forward declare so Need() can refuse it

    template<typename T> struct NeedWrapper;
    template<typename T> struct OptionWrapper;

    template<typename T> struct SinkWrapper;
    template<typename T> struct InitWrapper;
    template<typename T> struct ContraWrapper;
    template<typename T> struct ExactWrapper;
}


//=//// INCLUDE THE NEEDFUL OVERRIDES /////////////////////////////////////=//
//
// 1. It's technically most correct to scope things with `::needful::`, which
//    would allow you to have local variables called needful that would not
//    conflict with the namespace.  This is a little bit uglier for not
//    a lot of benefit, so until someone can think of a good reason to do it
//    we just scope with `needful::`

namespace needful {  //=//// BEGIN `needful::` NAMESPACE //////////////////=//

    #include "needful-utilities.hpp"

    #include "needful-asserts.hpp"

    #include "needful-wrapping.hpp"

    #include "needful-const.hpp"

    #include "needful-casts.hpp"

  #if NEEDFUL_DOES_CORRUPTIONS
    #include "needful-corruption.hpp"
  #endif

  #if NEEDFUL_CONTRAS_USE_WRAPPER
    #include "needful-contra.hpp"
  #endif

    #include "needful-known.hpp"

  #if NEEDFUL_NEED_USES_WRAPPER
    #include "needful-need.hpp"
  #endif

  #if NEEDFUL_OPTION_USES_WRAPPER
    #include "needful-option.hpp"
  #endif

  #if NEEDFUL_STATUS_USES_WRAPPER
    #include "needful-status.hpp"
  #endif

  #if NEEDFUL_RESULT_USES_WRAPPER
    #include "needful-result.hpp"
  #endif


} //=//// END `needful::` NAMESPACE ///////////////////////////////////////=//


//=//// CHECKED RUNTIME ASSERTIONS //////////////////////////////////////////=//
//
// Install these after the generic wrappers, whose internal non-null checks
// can legitimately test char pointers.  At call sites, assert a string
// pointer with NEEDFUL_ASSERT(ptr != nullptr).  Use NEEDFUL_ASSERT_MSG()
// for a failure with a message.

#undef NEEDFUL_ASSERT
#define NEEDFUL_ASSERT(expr) \
    NEEDFUL_ASSERT_HOOK(needful_rigid_known_not(const char*, (expr)), #expr)

#undef NEEDFUL_ASSERT_MSG
#define NEEDFUL_ASSERT_MSG(msg) \
    NEEDFUL_ASSERT_HOOK(! needful_rigid_known(const char*, (msg)), #msg)
