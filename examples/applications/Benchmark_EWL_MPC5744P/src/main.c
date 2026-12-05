/*
 * main.c - Benchmark of the EWL math library (e200_ewl2) on the
 * DEVKIT-MPC5744P: the fp library against the soft library. See
 * description.txt.
 *
 * The results go to the OpenSDA virtual serial port (19200 baud, 8N1), one
 * line as each benchmark finishes. The whole table repeats for ever.
 */
#include "bench.h"
#include "board.h"

int main(void)
{
    uint32_t run_number = 1U;

    cpu_enable_spe();
    clock_init();
    uart_init();
    timer_init();

    for (;;)
    {
        bench_run_all(run_number);
        run_number++;
    }
}
