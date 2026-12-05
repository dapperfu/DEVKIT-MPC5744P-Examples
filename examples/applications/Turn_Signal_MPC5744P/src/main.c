/*
 * main.c - turn signal and hazard stalk for the DEVKIT-MPC5744P, with
 * FreeRTOS, CAN, UART and XCP
 *
 * SW1 is the stalk pushed to the left, SW2 to the right. The RGB LED is
 * the lamps: red the left one, blue the right one, green "ready" while no
 * signal is on. The potentiometer sets the flash rate. See description.txt.
 *
 * FreeRTOS tasks:
 *  - io:   every 1 ms, reads and debounces the buttons, reads the
 *          potentiometer; XCP event "1ms"
 *  - app:  every 10 ms, the turn signal state machine and the LEDs;
 *          XCP event "10ms"
 *  - can:  every 100 ms, CAN messages TURN_IO (0x140) and TURN_STATUS (0x141)
 *  - uart: every 100 ms, one line of text with the same values
 *  - xcp:  XCP server on CAN (commands 0x7E0, responses and DAQ 0x7E1)
 *
 * Test HW:   DEVKIT-MPC5744P
 * Terminal:  19200, 8N1, no flow control (OpenSDA virtual serial port)
 * CAN:       500 kbit/s on the board's CAN connector (FlexCAN_0, PB0/PB1)
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"
#include "mode_entry.h"
#include "board.h"
#include "io.h"
#include "text.h"
#include "uart.h"
#include "can.h"
#include "xcp_port.h"

#define IO_PERIOD_MS        1U
#define APP_PERIOD_MS       10U
#define BUS_PERIOD_MS       100U    /* CAN messages and UART line: 10 Hz */
#define TASK_STACK_WORDS    512U

#define PERIOD_MIN_MS       100U    /* shortest flash period accepted */

/* turn_mode */
#define MODE_OFF            0U
#define MODE_LEFT           1U
#define MODE_RIGHT          2U
#define MODE_HAZARD         3U

/* MPC57xx__Interrupt_Init.c */
extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

/*
 * Measurements: the values the XCP master can read. XCP_MEAS also records
 * each one in the xcp_symbols section with the name of its DAQ event.
 */

/* Inputs, written by the io task every millisecond */
volatile uint8_t  XCP_MEAS(button1, XCP_EVENT_1MS);         /* SW1, debounced: 1 pressed */
volatile uint8_t  XCP_MEAS(button2, XCP_EVENT_1MS);         /* SW2, debounced: 1 pressed */
volatile uint16_t XCP_MEAS(potentiometer, XCP_EVENT_1MS);   /* ADC1_AN6, 0..4095 */

/* Turn signal, written by the app task every 10 ms */
volatile uint8_t  XCP_MEAS(led_red, XCP_EVENT_10MS);        /* 1 on: left lamp */
volatile uint8_t  XCP_MEAS(led_green, XCP_EVENT_10MS);      /* 1 on: ready, no signal */
volatile uint8_t  XCP_MEAS(led_blue, XCP_EVENT_10MS);       /* 1 on: right lamp */
volatile uint8_t  XCP_MEAS(turn_mode, XCP_EVENT_10MS);      /* MODE_... */
volatile uint8_t  XCP_MEAS(lane_change, XCP_EVENT_10MS);    /* 1: stops by itself */
volatile uint8_t  XCP_MEAS(flashes_left, XCP_EVENT_10MS);   /* of a lane change */
volatile uint8_t  XCP_MEAS(flash_count, XCP_EVENT_10MS);    /* flashes done, wraps at 255 */
volatile uint16_t XCP_MEAS(flash_period_ms, XCP_EVENT_10MS);
volatile uint16_t XCP_MEAS(flash_timer_ms, XCP_EVENT_10MS); /* time into this flash */

/*
 * Calibration values: the XCP master can change them while the program
 * runs (in RAM: they are these values again after a reset). Each is
 * defined with its value and then named to XCP_CAL.
 */
volatile uint16_t cal_period_slow_ms = 1000U;   /* potentiometer at 0: 60 flashes per minute */
volatile uint16_t cal_period_fast_ms = 500U;    /* potentiometer at 4095: 120 per minute */
volatile uint8_t  cal_on_percent = 50U;         /* share of the period the lamp is on */
volatile uint8_t  cal_lane_change_flashes = 3U; /* flashes after a tap */
volatile uint16_t cal_tap_ms = 300U;            /* a shorter press is a tap */
volatile uint8_t  sim_enable = 0U;              /* 1: sim_buttons replaces the button pins */
volatile uint8_t  sim_buttons = 0U;             /* bit 0 SW1, bit 1 SW2 */

volatile uint16_t XCP_CAL(cal_period_slow_ms);
volatile uint16_t XCP_CAL(cal_period_fast_ms);
volatile uint8_t  XCP_CAL(cal_on_percent);
volatile uint8_t  XCP_CAL(cal_lane_change_flashes);
volatile uint16_t XCP_CAL(cal_tap_ms);
volatile uint8_t  XCP_CAL(sim_enable);
volatile uint8_t  XCP_CAL(sim_buttons);

static uint16_t event_1ms;
static uint16_t event_10ms;

/* State of the app task that is not measured */
static uint8_t  held_side;      /* MODE_LEFT or MODE_RIGHT while its button is down */
static uint16_t held_ms;
static uint8_t  flashes_done;   /* since the signal was switched on */

static void io_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    uint8_t buttons;
    uint16_t pot;

    (void)arg;
    for (;;) {
        buttons = io_debounce(sim_enable ? sim_buttons : io_buttons_raw());
        pot = io_pot();

        /* The values change together for the other tasks and for XCP */
        taskENTER_CRITICAL();
        button1 = (uint8_t)((buttons & IO_SW1) != 0U);
        button2 = (uint8_t)((buttons & IO_SW2) != 0U);
        potentiometer = pot;
        taskEXIT_CRITICAL();

        xcp_event(event_1ms);
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(IO_PERIOD_MS));
    }
}

/* Flash period for a potentiometer value: from the slow period at 0 to the
 * fast period at ADC_MAX */
static uint16_t period_from_pot(uint16_t pot)
{
    uint32_t slow = cal_period_slow_ms;
    uint32_t fast = cal_period_fast_ms;
    uint32_t period;

    if (fast > slow) {
        fast = slow;
    }
    period = slow - (((slow - fast) * pot) / ADC_MAX);
    if (period < PERIOD_MIN_MS) {
        period = PERIOD_MIN_MS;
    }
    return (uint16_t)period;
}

/* Switch a signal on (or off, with MODE_OFF). The lamp starts lit. */
static void turn_start(uint8_t mode)
{
    turn_mode = mode;
    lane_change = 0;
    flashes_done = 0;
    flash_timer_ms = 0;
}

/* One button went down */
static void side_pressed(uint8_t side)
{
    if (turn_mode == MODE_HAZARD) {
        return;                     /* the hazard lights have priority */
    }
    if (turn_mode == side) {
        turn_start(MODE_OFF);       /* a second press cancels */
        held_side = MODE_OFF;
    } else {
        turn_start(side);
        held_side = side;           /* tap or hold: decided at the release */
        held_ms = 0;
    }
}

/* The buttons: called every APP_PERIOD_MS */
static void stalk(uint8_t sw1, uint8_t sw2)
{
    static uint8_t last1, last2;
    uint8_t down;

    if (sw1 && sw2) {
        if (!(last1 && last2)) {    /* both down: hazard lights on or off */
            turn_start((turn_mode == MODE_HAZARD) ? MODE_OFF : MODE_HAZARD);
            held_side = MODE_OFF;
        }
    } else if (sw1 && !last1) {
        side_pressed(MODE_LEFT);
    } else if (sw2 && !last2) {
        side_pressed(MODE_RIGHT);
    }

    if (held_side != MODE_OFF) {
        down = (held_side == MODE_LEFT) ? sw1 : sw2;
        if (down) {
            if (held_ms < 0xFFFFU - APP_PERIOD_MS) {
                held_ms = (uint16_t)(held_ms + APP_PERIOD_MS);
            }
        } else {
            if ((turn_mode == held_side) && (held_ms < cal_tap_ms)) {
                lane_change = 1;    /* a tap: a few flashes, then off */
            }
            held_side = MODE_OFF;
        }
    }

    last1 = sw1;
    last2 = sw2;
}

/* The flasher: called every APP_PERIOD_MS. Returns 1 while the lamp is lit. */
static uint8_t flasher(uint16_t pot)
{
    uint16_t period = period_from_pot(pot);
    uint32_t percent = cal_on_percent;
    uint16_t timer = flash_timer_ms;
    uint8_t wanted = cal_lane_change_flashes;
    uint8_t lit;

    flash_period_ms = period;
    if (turn_mode == MODE_OFF) {
        flash_timer_ms = 0;
        flashes_left = 0;
        return 0;
    }

    if (percent > 100U) {
        percent = 100U;
    }
    lit = (uint8_t)(timer < ((period * percent) / 100U));

    timer = (uint16_t)(timer + APP_PERIOD_MS);
    if (timer >= period) {          /* one flash is done */
        timer = 0;
        flash_count = (uint8_t)(flash_count + 1U);
        if (flashes_done < 0xFFU) {
            flashes_done++;
        }
    }
    flash_timer_ms = timer;

    if (lane_change) {
        if (flashes_done >= wanted) {
            turn_start(MODE_OFF);
            flashes_left = 0;
            return 0;
        } else {
            flashes_left = (uint8_t)(wanted - flashes_done);
        }
    } else {
        flashes_left = 0;
    }
    return lit;
}

static void app_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    uint8_t sw1;
    uint8_t sw2;
    uint16_t pot;
    uint8_t mode;
    uint8_t lit;
    uint8_t color;

    (void)arg;
    for (;;) {
        taskENTER_CRITICAL();
        sw1 = button1;
        sw2 = button2;
        pot = potentiometer;
        taskEXIT_CRITICAL();

        /* Only this task writes the turn signal values; the critical
         * section keeps them together for the tasks that send them. */
        taskENTER_CRITICAL();
        stalk(sw1, sw2);
        lit = flasher(pot);
        mode = turn_mode;

        color = 0;
        if (mode == MODE_OFF) {
            color = LED_GREEN;
        } else if (lit) {
            if (mode != MODE_RIGHT) {
                color |= LED_RED;
            }
            if (mode != MODE_LEFT) {
                color |= LED_BLUE;
            }
        }
        led_red = (uint8_t)((color & LED_RED) != 0U);
        led_green = (uint8_t)((color & LED_GREEN) != 0U);
        led_blue = (uint8_t)((color & LED_BLUE) != 0U);
        taskEXIT_CRITICAL();

        io_leds(color);

        xcp_event(event_10ms);
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(APP_PERIOD_MS));
    }
}

/* What the CAN messages and the UART line carry */
typedef struct {
    uint8_t  button1, button2;
    uint8_t  led_red, led_green, led_blue;
    uint16_t potentiometer;
    uint8_t  turn_mode;
    uint8_t  lane_change;
    uint8_t  flashes_left;
    uint8_t  flash_count;
    uint16_t flash_period_ms;
} snapshot_t;

static void snapshot(snapshot_t *s)
{
    taskENTER_CRITICAL();
    s->button1 = button1;
    s->button2 = button2;
    s->led_red = led_red;
    s->led_green = led_green;
    s->led_blue = led_blue;
    s->potentiometer = potentiometer;
    s->turn_mode = turn_mode;
    s->lane_change = lane_change;
    s->flashes_left = flashes_left;
    s->flash_count = flash_count;
    s->flash_period_ms = flash_period_ms;
    taskEXIT_CRITICAL();
}

/* The layout of both messages is in Turn_Signal_MPC5744P.dbc */
static void can_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    snapshot_t s;
    uint8_t msg[5];

    (void)arg;
    for (;;) {
        snapshot(&s);

        msg[0] = (uint8_t)(s.button1 | (s.button2 << 1) | (s.led_red << 2) |
                           (s.led_green << 3) | (s.led_blue << 4));
        msg[1] = (uint8_t)(s.potentiometer >> 8);
        msg[2] = (uint8_t)(s.potentiometer & 0xFFU);
        (void)can_send(CAN_MB_IO, CAN_ID_IO, msg, 3);

        msg[0] = (uint8_t)(s.turn_mode | (s.lane_change << 2));
        msg[1] = s.flashes_left;
        msg[2] = (uint8_t)(s.flash_period_ms >> 8);
        msg[3] = (uint8_t)(s.flash_period_ms & 0xFFU);
        msg[4] = s.flash_count;
        (void)can_send(CAN_MB_STATUS, CAN_ID_STATUS, msg, 5);

        vTaskDelayUntil(&wake, pdMS_TO_TICKS(BUS_PERIOD_MS));
    }
}

static void uart_task(void *arg)
{
    static const char *const mode_name[] = { "off", "left", "right", "hazard" };
    TickType_t wake = xTaskGetTickCount();
    snapshot_t s;
    char line[128];
    char *p;

    (void)arg;
    for (;;) {
        snapshot(&s);

        p = line;
        p = text_uint(text_str(p, "sw1="), s.button1);
        p = text_uint(text_str(p, " sw2="), s.button2);
        p = text_uint(text_str(p, " pot="), s.potentiometer);
        p = text_uint(text_str(p, " red="), s.led_red);
        p = text_uint(text_str(p, " green="), s.led_green);
        p = text_uint(text_str(p, " blue="), s.led_blue);
        p = text_str(text_str(p, " mode="), mode_name[s.turn_mode & 3U]);
        p = text_uint(text_str(p, " lane="), s.lane_change);
        p = text_uint(text_str(p, " left="), s.flashes_left);
        p = text_uint(text_str(p, " period="), s.flash_period_ms);
        p = text_uint(text_str(p, " count="), s.flash_count);
        p = text_str(p, "\r\n");
        uart_write(line, (uint32_t)(p - line));

        vTaskDelayUntil(&wake, pdMS_TO_TICKS(BUS_PERIOD_MS));
    }
}

/* Clocks of the peripherals in use: on in every run mode */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000;    /* gate off clock for all RUN modes */
    MC_ME.RUN_PC[1].R = 0x000000FE;    /* enable peri clock for all RUN modes */

    MC_ME.PCTL30.B.RUN_CFG = 0x1;      /* PIT_0: FreeRTOS tick */
    MC_ME.PCTL79.B.RUN_CFG = 0x1;      /* FlexCAN_0 */
    MC_ME.PCTL91.B.RUN_CFG = 0x1;      /* LINFlexD_1 */
    MC_ME.PCTL126.B.RUN_CFG = 0x1;     /* ADC_1 */
}

/* Red LED, interrupts off, stop */
static void fatal(void)
{
    taskDISABLE_INTERRUPTS();
    io_leds(LED_RED);
    for (;;) {
    }
}

void vApplicationMallocFailedHook(void)
{
    fatal();
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    fatal();
}

static void start_task(TaskFunction_t code, const char *name, UBaseType_t priority)
{
    if (xTaskCreate(code, name, TASK_STACK_WORDS, NULL, priority, NULL) != pdPASS) {
        fatal();
    }
}

__attribute__ ((section(".text")))
int main(void)
{
    /* Exception vectors and INTC in software vector mode. Interrupts stay
     * disabled until the scheduler starts the first task. */
    SetIVPR((unsigned int)&VTABLE);
    InitINTC();

    peri_clock_gating();    /* takes effect at the mode transition below */
    system160mhz();         /* sysclk = 160 MHz */

    io_init();
    uart_init();

    uart_puts("\r\nTurn_Signal_MPC5744P: CAN 0x140 and 0x141, "
              "XCP on CAN 0x7E0/0x7E1\r\n");

    if (can_init(CAN_ID_XCP_CMD) != 0) {
        fatal();
    }
    if (xcp_port_start(tskIDLE_PRIORITY + 4U) != 0) {
        fatal();
    }
    event_1ms = xcp_event_by_name(XCP_EVENT_1MS);
    event_10ms = xcp_event_by_name(XCP_EVENT_10MS);

    start_task(io_task, "io", tskIDLE_PRIORITY + 3U);
    start_task(app_task, "app", tskIDLE_PRIORITY + 2U);
    start_task(can_task, "can", tskIDLE_PRIORITY + 2U);
    start_task(uart_task, "uart", tskIDLE_PRIORITY + 1U);

    vTaskStartScheduler();  /* does not return */

    fatal();
    return 0;
}
