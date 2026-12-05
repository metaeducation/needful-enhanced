/*
** catch-fixture.c -- input for tools/check-catch-break.py, never compiled.
**
** Lines marked FLAG must be reported and no others.  tests/CMakeLists.txt
** checks the total, so keep the count there in step with this file.
*/

void fixture(int flag) {
    Step() catch_if_failed (Error* e) {  /* ok: plain statement */
        Log(e);
    }

    if (flag) {
        Step() catch_if_failed (Error* e) {  /* ok: braced branch */
            Log(e);
        }
    }

    if (flag)
        Step() catch_if_failed (Error* e) {  /* FLAG 1: unbraced if */
            Log(e);
        }

    if (flag) {
        Other();
    } else
        Step() catch_if_failed (Error* e) {  /* FLAG 2: unbraced else */
            Log(e);
        }

    while (More())
        Step() catch_if_failed (Error* e) {  /* FLAG 3: unbraced while */
            Log(e);
        }

    for (i = 0; i < 3; ++i)
        Step() catch_if_failed (Error* e) {  /* FLAG 4: unbraced for */
            Log(e);
        }

    for (i = 0; i < 3; ++i) {
        Before();
        Step() catch_if_failed (Error* e) {  /* ok: braced loop */
            break;  /* FLAG 5: break binds to the handler */
        }
    }

    if (flag)
        Other();
    Step() catch_if_failed (Error* e) {  /* ok: the `if` ended at `;` */
        switch (e->code) {
          case 1:
            break;  /* ok: owned by the switch */
        }
    }

    format_all(x) catch_if_failed (Error* e) {  /* ok: not a `for` */
        Log(e);
    }

    if (flag)
        Step() except (Error* e) {  /* FLAG 6: unbraced if, via --alias */
            Log(e);
        }
}
