/*
 * Host checks for the timing series.
 * Verifies: HBC-T005.
 */
#include <stdio.h>

#include "diagnostics.h"

static int g_failures;

static void check(int condition, const char *name)
{
    if (condition == 0) {
        printf("fail %s\n", name);
        g_failures++;
    }
}

static void test_series(void)
{
    diag_series_t series;

    diag_series_init(&series);
    diag_series_note(&series, 0U);
    diag_series_note(&series, 10U);
    diag_series_note(&series, 22U);
    diag_series_note(&series, 36U);
    check(series.intervals == 3U, "three gaps");
    check(series.min == 10U, "min gap");
    check(series.max == 14U, "max gap");
    check(diag_series_mean(&series) == 12U, "mean gap");
    check(diag_series_m2(&series) == 8U, "second moment");
    check(diag_series_p99(&series) == 14U, "p99 of three");
}

int main(void)
{
    test_series();
    if (g_failures == 0) {
        printf("diag ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
