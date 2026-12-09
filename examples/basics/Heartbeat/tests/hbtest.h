/*
 * hbtest.h - a minimal check macro for the host unit tests: counts and
 * prints failures, and the test's main() returns the failure count.
 */
#ifndef HBTEST_H
#define HBTEST_H

#include <stdio.h>

static unsigned hbtest_failures;
static unsigned hbtest_checks;

#define CHECK(cond)                                                       \
    do {                                                                  \
        hbtest_checks++;                                                  \
        if (!(cond)) {                                                    \
            hbtest_failures++;                                            \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
        }                                                                 \
    } while (0)

#define CHECK_EQ(got, want)                                               \
    do {                                                                  \
        unsigned long hb_g_ = (unsigned long)(got);                       \
        unsigned long hb_w_ = (unsigned long)(want);                      \
        hbtest_checks++;                                                  \
        if (hb_g_ != hb_w_) {                                             \
            hbtest_failures++;                                            \
            printf("FAIL %s:%d: %s = %lu, expected %lu\n",                \
                   __FILE__, __LINE__, #got, hb_g_, hb_w_);               \
        }                                                                 \
    } while (0)

static int hbtest_report(const char *name)
{
    printf("%s: %u checks, %u failures\n", name, hbtest_checks, hbtest_failures);
    return hbtest_failures == 0U ? 0 : 1;
}

#endif /* HBTEST_H */
