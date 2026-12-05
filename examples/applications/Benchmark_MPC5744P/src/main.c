/*
 * main.c - Benchmark of integer and floating-point operations on the
 * DEVKIT-MPC5744P. See description.txt.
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
