/*
 * main.c - sensor fault and limp-home manager for the DEVKIT-MPC5744P,
 * with FreeRTOS, CAN, UART and XCP
 *
 * The potentiometer is a sensor with a valid range. A value outside the
 * range for longer than the confirmation time is a confirmed fault: a
 * substitute value replaces the sensor (limp home) until the sensor has
 * been good for the healing time. SW1 clears the fault memory, SW2
 * switches a simulated open circuit on and off. The RGB LED shows the
 * state. See description.txt.
 *
 * FreeRTOS tasks:
 *  - io:   every 1 ms, reads and debounces the buttons, reads the
 *          potentiometer; XCP event "1ms"
 *  - app:  every 10 ms, the fault manager and the LEDs; XCP event "10ms"
 *  - can:  every 100 ms, CAN messages FAULT_IO (0x150) and FAULT_STATUS
 *          (0x151)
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

/* fault_state */
#define STATE_OK            0U      /* sensor in range, its value is used */
#define STATE_PENDING       1U      /* a fault is being confirmed or forgotten */
#define STATE_LIMP_HOME     2U      /* confirmed and present: substitute value */
#define STATE_HEALING       3U      /* sensor good again, still the substitute */

/* Bits of dtc_low_status and dtc_high_status */
#define DTC_TEST_FAILED     0x01U   /* out of range now */
#define DTC_PENDING         0x02U   /* its timer is running */
#define DTC_CONFIRMED       0x04U   /* in the fault memory until SW1 clears it */
#define DTC_ACTIVE          0x08U   /* a cause of the present limp home */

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

/* Fault manager, written by the app task every 10 ms */
volatile uint8_t  XCP_MEAS(led_red, XCP_EVENT_10MS);        /* 1 on */
volatile uint8_t  XCP_MEAS(led_green, XCP_EVENT_10MS);      /* 1 on */
volatile uint8_t  XCP_MEAS(led_blue, XCP_EVENT_10MS);       /* 1 on */
volatile uint8_t  XCP_MEAS(inject_open, XCP_EVENT_10MS);    /* 1: simulated open circuit */
volatile uint16_t XCP_MEAS(sensor_raw, XCP_EVENT_10MS);     /* the sensor as it is read */
volatile uint16_t XCP_MEAS(sensor_value, XCP_EVENT_10MS);   /* the value to work with */
volatile uint8_t  XCP_MEAS(fault_state, XCP_EVENT_10MS);    /* STATE_... */
volatile uint8_t  XCP_MEAS(dtc_low_status, XCP_EVENT_10MS); /* DTC_... bits: below the range */
volatile uint8_t  XCP_MEAS(dtc_high_status, XCP_EVENT_10MS);/* DTC_... bits: above the range */
volatile uint16_t XCP_MEAS(dtc_low_timer_ms, XCP_EVENT_10MS);  /* confirmed at cal_confirm_ms */
volatile uint16_t XCP_MEAS(dtc_high_timer_ms, XCP_EVENT_10MS);
volatile uint16_t XCP_MEAS(heal_timer_ms, XCP_EVENT_10MS);  /* healed at cal_heal_ms */
volatile uint8_t  XCP_MEAS(fault_count, XCP_EVENT_10MS);    /* limp homes since the last clear */

/*
 * Calibration values: the XCP master can change them while the program
 * runs (in RAM: they are these values again after a reset). Each is
 * defined with its value and then named to XCP_CAL.
 */
volatile uint16_t cal_limit_low = 200U;     /* a lower sensor value is a fault */
volatile uint16_t cal_limit_high = 3900U;   /* a higher sensor value is a fault */
volatile uint16_t cal_confirm_ms = 500U;    /* out of range this long: confirmed */
volatile uint16_t cal_heal_ms = 2000U;      /* in range this long: healed */
volatile uint16_t cal_substitute = 1000U;   /* sensor_value in limp home */
volatile uint8_t  sim_enable = 0U;          /* 1: sim_buttons replaces the button pins */
volatile uint8_t  sim_buttons = 0U;         /* bit 0 SW1, bit 1 SW2 */

volatile uint16_t XCP_CAL(cal_limit_low);
volatile uint16_t XCP_CAL(cal_limit_high);
volatile uint16_t XCP_CAL(cal_confirm_ms);
volatile uint16_t XCP_CAL(cal_heal_ms);
volatile uint16_t XCP_CAL(cal_substitute);
volatile uint8_t  XCP_CAL(sim_enable);
volatile uint8_t  XCP_CAL(sim_buttons);

static uint16_t event_1ms;
static uint16_t event_10ms;

/* State of the app task that is not measured */
static uint8_t  limp_home;      /* 1 from a confirmation until healed */
static uint16_t last_good;      /* the latest sensor value in range */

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

/* One monitor: called every APP_PERIOD_MS with the result of its test.
 * The timer runs up while the test fails and down while it passes. */
static void dtc_update(volatile uint8_t *status_var, volatile uint16_t *timer_var, uint8_t failed)
{
    uint8_t status = *status_var;
    uint16_t timer = *timer_var;
    uint16_t confirm = cal_confirm_ms;

    if (failed) {
        status |= DTC_TEST_FAILED;
        if (timer < confirm) {
            timer = (uint16_t)(timer + APP_PERIOD_MS);
        }
        if (timer >= confirm) {
            timer = confirm;
            if (!(status & DTC_ACTIVE)) {
                status |= DTC_CONFIRMED | DTC_ACTIVE;
                if (!limp_home && (fault_count < 0xFFU)) {
                    fault_count = (uint8_t)(fault_count + 1U);
                }
                limp_home = 1;
            }
        }
    } else {
        status &= (uint8_t)~DTC_TEST_FAILED;
        timer = (timer > APP_PERIOD_MS) ? (uint16_t)(timer - APP_PERIOD_MS) : 0U;
    }

    if ((timer != 0U) && !(status & DTC_ACTIVE)) {
        status |= DTC_PENDING;
    } else {
        status &= (uint8_t)~DTC_PENDING;
    }

    *status_var = status;
    *timer_var = timer;
}

/* SW1: forget everything. A fault that is still there is confirmed again. */
static void fault_memory_clear(void)
{
    dtc_low_status = 0;
    dtc_high_status = 0;
    dtc_low_timer_ms = 0;
    dtc_high_timer_ms = 0;
    heal_timer_ms = 0;
    fault_count = 0;
    limp_home = 0;
}

/* The fault manager: called every APP_PERIOD_MS. Returns the LED colour. */
static uint8_t fault_manager(uint8_t sw1, uint8_t sw2, uint16_t pot)
{
    static uint8_t last1, last2;
    uint16_t raw;
    uint8_t failed;
    uint8_t state;
    uint8_t color;

    if (sw1 && !last1) {
        fault_memory_clear();
    }
    if (sw2 && !last2) {
        inject_open = (uint8_t)!inject_open;
    }
    last1 = sw1;
    last2 = sw2;

    /* An open sensor line is pulled to the top of the range */
    raw = inject_open ? ADC_MAX : pot;
    sensor_raw = raw;

    dtc_update(&dtc_low_status, &dtc_low_timer_ms, (uint8_t)(raw < cal_limit_low));
    dtc_update(&dtc_high_status, &dtc_high_timer_ms, (uint8_t)(raw > cal_limit_high));
    failed = (uint8_t)((dtc_low_status | dtc_high_status) & DTC_TEST_FAILED);

    /* Healing: the limp home ends when the sensor has been good long enough */
    if (limp_home && !failed) {
        heal_timer_ms = (uint16_t)(heal_timer_ms + APP_PERIOD_MS);
        if (heal_timer_ms >= cal_heal_ms) {
            limp_home = 0;
            dtc_low_status &= (uint8_t)~DTC_ACTIVE;
            dtc_high_status &= (uint8_t)~DTC_ACTIVE;
        }
    }
    if (!limp_home || failed) {
        heal_timer_ms = 0;
    }

    if (limp_home) {
        state = failed ? STATE_LIMP_HOME : STATE_HEALING;
    } else if ((dtc_low_timer_ms != 0U) || (dtc_high_timer_ms != 0U)) {
        state = STATE_PENDING;
    } else {
        state = STATE_OK;
    }
    fault_state = state;

    /* The value to work with: the substitute in limp home, the latest good
     * value while the sensor is out of range and not yet confirmed */
    if (limp_home) {
        sensor_value = cal_substitute;
    } else if (failed) {
        sensor_value = last_good;
    } else {
        last_good = raw;
        sensor_value = raw;
    }

    switch (state) {
    case STATE_PENDING:
        color = LED_BLUE;
        break;
    case STATE_LIMP_HOME:
        color = LED_RED;
        break;
    case STATE_HEALING:
        color = LED_RED | LED_BLUE;
        break;
    default:
        color = LED_GREEN;
        if ((dtc_low_status | dtc_high_status) & DTC_CONFIRMED) {
            color |= LED_RED;       /* yellow: good, with a fault in the memory */
        }
        break;
    }
    led_red = (uint8_t)((color & LED_RED) != 0U);
    led_green = (uint8_t)((color & LED_GREEN) != 0U);
    led_blue = (uint8_t)((color & LED_BLUE) != 0U);
    return color;
}

static void app_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    uint8_t sw1;
    uint8_t sw2;
    uint16_t pot;
    uint8_t color;

    (void)arg;
    for (;;) {
        taskENTER_CRITICAL();
        sw1 = button1;
        sw2 = button2;
        pot = potentiometer;
        taskEXIT_CRITICAL();

        /* Only this task writes the fault manager values; the critical
         * section keeps them together for the tasks that send them. */
        taskENTER_CRITICAL();
        color = fault_manager(sw1, sw2, pot);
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
    uint8_t  fault_state;
    uint8_t  inject_open;
    uint8_t  dtc_low_status, dtc_high_status;
    uint16_t sensor_raw;
    uint16_t sensor_value;
    uint8_t  fault_count;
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
    s->fault_state = fault_state;
    s->inject_open = inject_open;
    s->dtc_low_status = dtc_low_status;
    s->dtc_high_status = dtc_high_status;
    s->sensor_raw = sensor_raw;
    s->sensor_value = sensor_value;
    s->fault_count = fault_count;
    taskEXIT_CRITICAL();
}

/* The layout of both messages is in Fault_Manager_MPC5744P.dbc */
static void can_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    snapshot_t s;
    uint8_t msg[7];

    (void)arg;
    for (;;) {
        snapshot(&s);

        msg[0] = (uint8_t)(s.button1 | (s.button2 << 1) | (s.led_red << 2) |
                           (s.led_green << 3) | (s.led_blue << 4));
        msg[1] = (uint8_t)(s.potentiometer >> 8);
        msg[2] = (uint8_t)(s.potentiometer & 0xFFU);
        (void)can_send(CAN_MB_IO, CAN_ID_IO, msg, 3);

        msg[0] = (uint8_t)(s.fault_state | (s.inject_open << 2));
        msg[1] = (uint8_t)(s.dtc_low_status | (s.dtc_high_status << 4));
        msg[2] = (uint8_t)(s.sensor_raw >> 8);
        msg[3] = (uint8_t)(s.sensor_raw & 0xFFU);
        msg[4] = (uint8_t)(s.sensor_value >> 8);
        msg[5] = (uint8_t)(s.sensor_value & 0xFFU);
        msg[6] = s.fault_count;
        (void)can_send(CAN_MB_STATUS, CAN_ID_STATUS, msg, 7);

        vTaskDelayUntil(&wake, pdMS_TO_TICKS(BUS_PERIOD_MS));
    }
}

static void uart_task(void *arg)
{
    static const char *const state_name[] = { "ok", "pending", "limp", "healing" };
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
        p = text_str(text_str(p, " state="), state_name[s.fault_state & 3U]);
        p = text_uint(text_str(p, " inject="), s.inject_open);
        p = text_uint(text_str(p, " raw="), s.sensor_raw);
        p = text_uint(text_str(p, " value="), s.sensor_value);
        p = text_uint(text_str(p, " low="), s.dtc_low_status);
        p = text_uint(text_str(p, " high="), s.dtc_high_status);
        p = text_uint(text_str(p, " count="), s.fault_count);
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

    uart_puts("\r\nFault_Manager_MPC5744P: CAN 0x150 and 0x151, "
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
