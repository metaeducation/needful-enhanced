/*
** test-static-assert-pre-c11.c
**
** STATIC_ASSERT in pre-C11 C, where there is no _Static_assert.  Compiled
** once with no NEEDFUL_SA_CASE (must build, warning-free), then once per
** case below (each must FAIL to compile).  See tests/CMakeLists.txt.
**
** The cases that matter are 3 to 5.  An array-typedef shim reads those as a
** variable-length array inside a function, and so passes without checking
** anything.  See https://needful.metaeducation.com/faq#static-assert-pre-c11
*/

#define NEEDFUL_DEFINE_ALL_SHORTHANDS 1
#include "needful.h"

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
    #error "Compile this file as pre-C11 C (e.g. -std=c99)"
#endif

#if !defined(NEEDFUL_SA_CASE)
    #define NEEDFUL_SA_CASE 0
#endif

enum { NEEDFUL_SA_THREE = 3 };

STATIC_ASSERT(sizeof(char) == 1);  /* file scope */
STATIC_ASSERT(NEEDFUL_SA_THREE == 3); STATIC_ASSERT(1 + 1 == 2);  /* 1 line */

#if NEEDFUL_SA_CASE == 1
    STATIC_ASSERT(sizeof(char) == 2);  /* constant false, file scope */
#endif

extern int needful_sa_call(void);

static int needful_sa_block(int n) {
    STATIC_ASSERT(sizeof(int) >= 2);
    STATIC_ASSERT(sizeof(n) == sizeof(int));  /* sizeof non-VLA is constant */
    NEEDFUL_STATIC_ASSERT_NOT(sizeof(char) == 2);

  #if NEEDFUL_SA_CASE == 2
    STATIC_ASSERT(sizeof(char) == 2);  /* constant false, block scope */
  #elif NEEDFUL_SA_CASE == 3
    STATIC_ASSERT(n == 3);  /* not constant: a parameter */
  #elif NEEDFUL_SA_CASE == 4
    STATIC_ASSERT(needful_sa_call() == 3);  /* not constant: a call */
  #elif NEEDFUL_SA_CASE == 5
    const int k = 3;
    STATIC_ASSERT(k == 4);  /* false, and `const int` is not constant in C */
  #endif

    return n;
}

int main(void) {
    return needful_sa_block(0);
}
