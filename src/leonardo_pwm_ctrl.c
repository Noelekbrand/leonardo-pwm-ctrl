/**
 * @file    leonardo_pwm_ctrl.c
 * @brief   PWM brightness controller with USB-CDC command interface
 *
 * Identical state machine and command set as v1, but communication is
 * now via USB CDC-ACM (virtual COM port) instead of hardware USART1.
 * This makes Leonardo appear as a serial port on both Windows and Linux
 * without any additional hardware.
 *
 * UART command set (115200 8N1, newline-terminated):
 *   SET_BRIGHTNESS <0-100>
 *   STATUS
 *
 * Responses:
 *   ACK
 *   NACK
 *   STATUS <state> <current_pct> <target_pct>
 *   BOOT OK
 *
 * @version 2.0.0  USB-CDC via LUFA
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include "usb_serial.h"

/* =========================================================================
 * Build-time configuration
 * ========================================================================= */

#define F_CPU               16000000UL
#define PWM_PRESCALER_BITS  ((1 << CS11) | (1 << CS10))
#define RAMP_STEP_INTERVAL_MS   10U
#define RAMP_STEP_SIZE          3U
#define RESP_BUF_LEN            64U

/* =========================================================================
 * Type definitions
 * ========================================================================= */

typedef enum {
    STATE_IDLE    = 0,
    STATE_RAMPING = 1,
    STATE_STEADY  = 2,
    STATE_ERROR   = 3
} app_state_t;

typedef struct {
    app_state_t state;
    uint8_t     duty_current;
    uint8_t     duty_target;
    uint8_t     brightness_pct;
    uint16_t    ramp_tick;
    bool        ramp_tick_flag;
} app_ctx_t;

/* =========================================================================
 * Global state
 * ========================================================================= */

static volatile app_ctx_t g_ctx;

/* =========================================================================
 * Forward declarations
 * ========================================================================= */

static void        hw_init(void);
static void        timer0_init(void);
static void        timer1_pwm_init(void);
static void        pwm_set_duty(uint8_t duty);
static uint8_t     pct_to_duty(uint8_t pct);
static void        process_command(const char *cmd);
static void        fsm_run(void);
static const char *state_name(app_state_t s);

/* =========================================================================
 * ISR
 * ========================================================================= */

ISR(TIMER0_OVF_vect)
{
    g_ctx.ramp_tick++;
    if (g_ctx.ramp_tick >= RAMP_STEP_INTERVAL_MS) {
        g_ctx.ramp_tick      = 0;
        g_ctx.ramp_tick_flag = true;
    }
}

/* =========================================================================
 * Hardware initialisation
 * ========================================================================= */

static void hw_init(void)
{
    timer0_init();
    timer1_pwm_init();
    usb_serial_init();

    DDRB |= (1 << PB5);
    pwm_set_duty(0);
}

static void timer0_init(void)
{
    TCCR0A = 0x00;
    TCCR0B = (1 << CS01) | (1 << CS00);
    TIMSK0 |= (1 << TOIE0);
}

static void timer1_pwm_init(void)
{
    TCCR1A = (1 << COM1A1) | (1 << WGM10);
    TCCR1B = (1 << WGM12)  | PWM_PRESCALER_BITS;
    OCR1A  = 0;
}

/* =========================================================================
 * PWM helpers
 * ========================================================================= */

static void pwm_set_duty(uint8_t duty)
{
    OCR1A = duty;
}

static uint8_t pct_to_duty(uint8_t pct)
{
    return (uint8_t)(((uint16_t)pct * 255U + 50U) / 100U);
}

/* =========================================================================
 * Command parser
 * ========================================================================= */

static void process_command(const char *cmd)
{
    char resp[RESP_BUF_LEN];

    if (strncmp(cmd, "SET_BRIGHTNESS ", 15) == 0) {
        const char *arg = cmd + 15;

        if (arg[0] == '\0') { usb_serial_send("NACK\r\n"); return; }
        for (const char *p = arg; *p != '\0'; p++) {
            if (*p < '0' || *p > '9') { usb_serial_send("NACK\r\n"); return; }
        }

        long val = strtol(arg, NULL, 10);
        if (val < 0 || val > 100) { usb_serial_send("NACK\r\n"); return; }

        uint8_t new_pct  = (uint8_t)val;
        uint8_t new_duty = pct_to_duty(new_pct);

        cli();
        if (g_ctx.state == STATE_ERROR && new_pct == 0) {
            g_ctx.duty_current   = 0;
            g_ctx.duty_target    = 0;
            g_ctx.brightness_pct = 0;
            g_ctx.state          = STATE_IDLE;
        } else if (g_ctx.state != STATE_ERROR) {
            g_ctx.brightness_pct = new_pct;
            g_ctx.duty_target    = new_duty;
            if (new_duty == g_ctx.duty_current) {
                g_ctx.state = (new_duty == 0) ? STATE_IDLE : STATE_STEADY;
            } else {
                g_ctx.state     = STATE_RAMPING;
                g_ctx.ramp_tick = 0;
            }
        } else {
            sei();
            usb_serial_send("NACK\r\n");
            return;
        }
        sei();
        usb_serial_send("ACK\r\n");
        return;
    }

    if (strcmp(cmd, "STATUS") == 0) {
        cli();
        app_state_t s   = g_ctx.state;
        uint8_t cur_pct = (uint8_t)(((uint16_t)g_ctx.duty_current * 100U + 127U) / 255U);
        uint8_t tgt_pct = g_ctx.brightness_pct;
        sei();
        snprintf(resp, sizeof(resp),
                 "STATUS %s %u %u\r\n", state_name(s), cur_pct, tgt_pct);
        usb_serial_send(resp);
        return;
    }

    usb_serial_send("NACK\r\n");
}

/* =========================================================================
 * State machine
 * ========================================================================= */

static void fsm_run(void)
{
    if (!g_ctx.ramp_tick_flag) return;

    cli();
    g_ctx.ramp_tick_flag = false;
    sei();

    switch (g_ctx.state) {
    case STATE_IDLE:
        break;

    case STATE_RAMPING: {
        uint8_t cur = g_ctx.duty_current;
        uint8_t tgt = g_ctx.duty_target;
        if (cur < tgt) {
            uint8_t d = tgt - cur;
            cur += (d < RAMP_STEP_SIZE) ? d : RAMP_STEP_SIZE;
        } else if (cur > tgt) {
            uint8_t d = cur - tgt;
            cur -= (d < RAMP_STEP_SIZE) ? d : RAMP_STEP_SIZE;
        }
        g_ctx.duty_current = cur;
        pwm_set_duty(cur);
        if (cur == tgt) {
            g_ctx.state = (tgt == 0) ? STATE_IDLE : STATE_STEADY;
        }
        break;
    }

    case STATE_STEADY:
        pwm_set_duty(g_ctx.duty_current);
        break;

    case STATE_ERROR:
        pwm_set_duty(0);
        break;

    default:
        g_ctx.state = STATE_ERROR;
        pwm_set_duty(0);
        break;
    }
}

static const char *state_name(app_state_t s)
{
    switch (s) {
    case STATE_IDLE:    return "IDLE";
    case STATE_RAMPING: return "RAMPING";
    case STATE_STEADY:  return "STEADY";
    case STATE_ERROR:   return "ERROR";
    default:            return "UNKNOWN";
    }
}

/* =========================================================================
 * Entry point
 * ========================================================================= */

int main(void)
{
    hw_init();
    sei();

    /* Run USB tasks while waiting for host enumeration. */
    for (volatile uint32_t i = 0; i < 2000000UL; i++) {
        usb_serial_task();
    }

    usb_serial_send("BOOT OK\r\n");

    for (;;) {
        usb_serial_task();

        const char *line = usb_serial_readline();
        if (line != NULL) {
            process_command(line);
        }

        fsm_run();
    }

    return 0;
}
