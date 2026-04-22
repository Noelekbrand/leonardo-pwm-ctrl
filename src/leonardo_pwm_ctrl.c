/**
 * @file    leonardo_pwm_ctrl.c
 * @brief   PWM brightness controller with UART command interface
 *
 * Implements a state machine (IDLE -> RAMPING -> STEADY -> ERROR) that
 * controls PWM output on pin 9 (OC1A / Timer1 Channel A) of the
 * Arduino Leonardo (ATmega32U4).
 *
 * UART command set (115200 8N1, newline-terminated):
 *   SET_BRIGHTNESS <0-100>   Set target brightness, percent
 *   STATUS                   Query current state and brightness
 *
 * Responses:
 *   ACK                      Command accepted and applied
 *   NACK                     Malformed command or out-of-range argument
 *   STATUS <state> <current_pct> <target_pct>   Reply to STATUS query
 *
 * Hardware:
 *   Pin 9  = OC1A  (PWM output, active-high)
 *   UART   = USB CDC via ATmega32U4 hardware USB (Leonardo-specific)
 *            Mapped to Serial in the AVR-libc/Arduino runtime; here we
 *            access USART1 registers directly for clarity.
 *
 * Build:
 *   avr-gcc -mmcu=atmega32u4 -DF_CPU=16000000UL -Os -std=c11 \
 *           -Wall -Wextra -o leonardo_pwm_ctrl.elf leonardo_pwm_ctrl.c
 *
 * @author  <your-name>
 * @version 1.0.0
 * @date    2026-04-22
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

/* =========================================================================
 * Build-time configuration
 * ========================================================================= */

/** CPU frequency — must match fuse bits. */
#define F_CPU               16000000UL

/** UART baud rate for USART1 (hardware serial on the Leonardo header). */
#define BAUD_RATE           115200UL

/** PWM frequency target ~490 Hz (Timer1 in 8-bit fast-PWM mode, prescaler 64)
 *  F_PWM = F_CPU / (prescaler * 256) = 16e6 / (64 * 256) ≈ 976 Hz.
 *  Using prescaler 64 is the closest standard value that stays above 200 Hz
 *  and avoids visible flicker. */
#define PWM_PRESCALER_BITS  (1 << CS11) | (1 << CS10)   /* clk/64 */

/** Number of ISR ticks (Timer0 overflow @ ~1 ms) between ramp steps. */
#define RAMP_STEP_INTERVAL_MS   10U

/** PWM duty-cycle increment / decrement per ramp step (0-255 scale). */
#define RAMP_STEP_SIZE          3U

/** Maximum length of an incoming UART command line (including '\0'). */
#define CMD_BUF_LEN             64U

/** Maximum length of a formatted response string. */
#define RESP_BUF_LEN            64U

/* =========================================================================
 * UBRR calculation
 * ========================================================================= */

#define UBRR_VALUE  ((F_CPU / (16UL * BAUD_RATE)) - 1)

/* =========================================================================
 * Type definitions
 * ========================================================================= */

/**
 * @brief Application state machine states.
 *
 * Transitions:
 *   IDLE    -> RAMPING  on SET_BRIGHTNESS with a new target
 *   RAMPING -> STEADY   when current duty reaches target
 *   RAMPING -> ERROR    on hardware fault (future: OC, thermal)
 *   STEADY  -> RAMPING  on new SET_BRIGHTNESS command
 *   ERROR   -> IDLE     on SET_BRIGHTNESS 0 (safe reset)
 */
typedef enum {
    STATE_IDLE    = 0,
    STATE_RAMPING = 1,
    STATE_STEADY  = 2,
    STATE_ERROR   = 3
} app_state_t;

/**
 * @brief Central application context — all mutable state lives here.
 */
typedef struct {
    app_state_t state;          /**< Current FSM state.                    */
    uint8_t     duty_current;   /**< Current PWM duty cycle  (0-255).      */
    uint8_t     duty_target;    /**< Target  PWM duty cycle  (0-255).      */
    uint8_t     brightness_pct; /**< Last accepted brightness, percent.    */
    uint16_t    ramp_tick;      /**< Millisecond counter for ramp pacing.  */
    bool        ramp_tick_flag; /**< Set by ISR; cleared in main loop.     */
} app_ctx_t;

/* =========================================================================
 * Global state
 * ========================================================================= */

/** Single application context — kept in BSS (zero-initialised at boot). */
static volatile app_ctx_t g_ctx;

/** Receive buffer filled character-by-character in the USART RX ISR. */
static volatile char     g_rx_buf[CMD_BUF_LEN];
static volatile uint8_t  g_rx_head = 0;

/** Set by ISR when a complete newline-terminated command is ready. */
static volatile bool     g_cmd_ready = false;

/* =========================================================================
 * Forward declarations
 * ========================================================================= */

static void     hw_init(void);
static void     timer0_init(void);
static void     timer1_pwm_init(void);
static void     usart1_init(void);
static void     pwm_set_duty(uint8_t duty);
static uint8_t  pct_to_duty(uint8_t pct);
static void     uart_send_string(const char *s);
static void     process_command(const char *cmd);
static void     fsm_run(void);
static const char *state_name(app_state_t s);

/* =========================================================================
 * Interrupt service routines
 * ========================================================================= */

/**
 * @brief Timer0 overflow ISR — fires approximately every 1 ms.
 *
 * Increments the ramp tick counter and sets the flag consumed by the
 * main-loop FSM.  Timer0 is already configured by the Arduino runtime;
 * if building bare-metal, see timer0_init().
 */
ISR(TIMER0_OVF_vect)
{
    g_ctx.ramp_tick++;
    if (g_ctx.ramp_tick >= RAMP_STEP_INTERVAL_MS) {
        g_ctx.ramp_tick      = 0;
        g_ctx.ramp_tick_flag = true;
    }
}

/**
 * @brief USART1 RX complete ISR — buffers one character at a time.
 *
 * A complete command is signalled via g_cmd_ready when '\n' or '\r' is
 * received.  The buffer is NUL-terminated at that point.  Characters
 * received while g_cmd_ready is set are silently discarded to prevent
 * the main loop from being overwhelmed.
 */
ISR(USART1_RX_vect)
{
    char c = UDR1;  /* Reading UDR1 clears the interrupt flag. */

    if (g_cmd_ready) {
        /* Previous command not yet consumed — drop incoming bytes. */
        return;
    }

    if (c == '\n' || c == '\r') {
        if (g_rx_head > 0) {
            g_rx_buf[g_rx_head] = '\0';
            g_rx_head           = 0;
            g_cmd_ready         = true;
        }
        /* Ignore bare CR/LF with no preceding payload. */
    } else {
        if (g_rx_head < (CMD_BUF_LEN - 1U)) {
            g_rx_buf[g_rx_head++] = c;
        }
        /* Buffer overflow: discard character; partial command will NACK. */
    }
}

/* =========================================================================
 * Hardware initialisation
 * ========================================================================= */

/**
 * @brief Top-level hardware initialisation — call once before sei().
 */
static void hw_init(void)
{
    timer0_init();
    timer1_pwm_init();
    usart1_init();

    /* Drive pin 9 (PB5 / OC1A) as output before enabling PWM. */
    DDRB |= (1 << PB5);

    /* Start with output off. */
    pwm_set_duty(0);
}

/**
 * @brief Initialise Timer0 for ~1 ms overflow interrupts.
 *
 * Normal mode, prescaler 64.
 * Overflow rate = F_CPU / (64 * 256) = 976.6 Hz ≈ 1.024 ms per tick.
 * The small error (~2.4 %) is acceptable for ramp pacing.
 *
 * NOTE: The Arduino runtime configures Timer0 identically.  When
 * compiling against the Arduino core, skip this function and ensure
 * TIMER0_OVF_vect is not already claimed elsewhere.
 */
static void timer0_init(void)
{
    TCCR0A = 0x00;                     /* Normal mode.                    */
    TCCR0B = (1 << CS01) | (1 << CS00); /* Prescaler clk/64.             */
    TIMSK0 |= (1 << TOIE0);            /* Enable overflow interrupt.      */
}

/**
 * @brief Initialise Timer1 for 8-bit fast-PWM on OC1A (pin 9).
 *
 * WGM = 0101 (Fast PWM, TOP = 0xFF).
 * COM1A = 10  (non-inverting: set OC1A at BOTTOM, clear on compare match).
 * Prescaler 64 -> ~976 Hz PWM frequency.
 */
static void timer1_pwm_init(void)
{
    /* WGM11:10 in TCCR1A, WGM13:12 in TCCR1B.  Mode 5 = fast PWM 8-bit. */
    TCCR1A = (1 << COM1A1) | (1 << WGM10);
    TCCR1B = (1 << WGM12)  | PWM_PRESCALER_BITS;

    OCR1A  = 0;   /* Initial duty = 0 (off). */
}

/**
 * @brief Initialise USART1 at BAUD_RATE, 8N1, RX interrupt enabled.
 */
static void usart1_init(void)
{
    /* Set baud rate. */
    UBRR1H = (uint8_t)(UBRR_VALUE >> 8);
    UBRR1L = (uint8_t)(UBRR_VALUE);

    /* Enable receiver, transmitter and RX-complete interrupt. */
    UCSR1B = (1 << RXEN1) | (1 << TXEN1) | (1 << RXCIE1);

    /* Frame format: 8 data bits, no parity, 1 stop bit. */
    UCSR1C = (1 << UCSZ11) | (1 << UCSZ10);
}

/* =========================================================================
 * PWM helpers
 * ========================================================================= */

/**
 * @brief Write a raw duty-cycle value (0-255) to OC1A.
 * @param duty  0 = fully off, 255 = fully on.
 */
static void pwm_set_duty(uint8_t duty)
{
    OCR1A = duty;
}

/**
 * @brief Convert a percentage (0-100) to a PWM duty-cycle (0-255).
 * @param pct  Brightness percentage.
 * @return     Corresponding duty-cycle value.
 */
static uint8_t pct_to_duty(uint8_t pct)
{
    /* Integer multiply avoids floating point; round to nearest. */
    return (uint8_t)(((uint16_t)pct * 255U + 50U) / 100U);
}

/* =========================================================================
 * UART output
 * ========================================================================= */

/**
 * @brief Transmit a NUL-terminated string over USART1 (blocking).
 * @param s  String to transmit.
 */
static void uart_send_string(const char *s)
{
    while (*s) {
        /* Wait for empty transmit buffer. */
        while (!(UCSR1A & (1 << UDRE1)));
        UDR1 = (uint8_t)(*s++);
    }
}

/* =========================================================================
 * Command parser
 * ========================================================================= */

/**
 * @brief Parse and execute a single command string.
 *
 * Recognised commands:
 *   "SET_BRIGHTNESS <n>"  where n is 0..100
 *   "STATUS"
 *
 * Sends "ACK\r\n", "NACK\r\n", or a status line in response.
 *
 * @param cmd  NUL-terminated, whitespace-stripped command string.
 */
static void process_command(const char *cmd)
{
    char resp[RESP_BUF_LEN];

    /* ------------------------------------------------------------------ */
    /* SET_BRIGHTNESS <0-100>                                              */
    /* ------------------------------------------------------------------ */
    if (strncmp(cmd, "SET_BRIGHTNESS ", 15) == 0) {
        const char *arg = cmd + 15;

        /* Validate: must be a pure decimal string. */
        if (arg[0] == '\0') {
            uart_send_string("NACK\r\n");
            return;
        }
        for (const char *p = arg; *p != '\0'; p++) {
            if (*p < '0' || *p > '9') {
                uart_send_string("NACK\r\n");
                return;
            }
        }

        long val = strtol(arg, NULL, 10);
        if (val < 0 || val > 100) {
            uart_send_string("NACK\r\n");
            return;
        }

        uint8_t new_pct  = (uint8_t)val;
        uint8_t new_duty = pct_to_duty(new_pct);

        /* ----------------------------------------------------------------
         * State-machine transitions on SET_BRIGHTNESS
         * ------------------------------------------------------------- */
        cli();  /* Atomic update of shared context. */

        if (g_ctx.state == STATE_ERROR && new_pct == 0) {
            /* Safe reset from ERROR: go back to IDLE with output off. */
            g_ctx.duty_current   = 0;
            g_ctx.duty_target    = 0;
            g_ctx.brightness_pct = 0;
            g_ctx.state          = STATE_IDLE;
        } else if (g_ctx.state != STATE_ERROR) {
            g_ctx.brightness_pct = new_pct;
            g_ctx.duty_target    = new_duty;

            if (new_duty == g_ctx.duty_current) {
                /* Already at target; no ramp needed. */
                g_ctx.state = (new_duty == 0) ? STATE_IDLE : STATE_STEADY;
            } else {
                g_ctx.state      = STATE_RAMPING;
                g_ctx.ramp_tick  = 0;
            }
        } else {
            /* In ERROR state and non-zero target: reject. */
            sei();
            uart_send_string("NACK\r\n");
            return;
        }

        sei();
        uart_send_string("ACK\r\n");
        return;
    }

    /* ------------------------------------------------------------------ */
    /* STATUS                                                               */
    /* ------------------------------------------------------------------ */
    if (strcmp(cmd, "STATUS") == 0) {
        cli();
        app_state_t s   = g_ctx.state;
        uint8_t cur_pct = (uint8_t)(((uint16_t)g_ctx.duty_current * 100U + 127U) / 255U);
        uint8_t tgt_pct = g_ctx.brightness_pct;
        sei();

        snprintf(resp, sizeof(resp),
                 "STATUS %s %u %u\r\n",
                 state_name(s), cur_pct, tgt_pct);
        uart_send_string(resp);
        return;
    }

    /* ------------------------------------------------------------------ */
    /* Unknown command                                                      */
    /* ------------------------------------------------------------------ */
    uart_send_string("NACK\r\n");
}

/* =========================================================================
 * State machine
 * ========================================================================= */

/**
 * @brief Run one iteration of the FSM — call repeatedly from the main loop.
 *
 * The RAMPING state performs soft PWM slewing: every RAMP_STEP_INTERVAL_MS
 * milliseconds the duty cycle moves RAMP_STEP_SIZE counts toward the target,
 * transitioning to STEADY (or IDLE if target == 0) when it arrives.
 */
static void fsm_run(void)
{
    /* Only act when the timer ISR has raised the ramp flag. */
    if (!g_ctx.ramp_tick_flag) {
        return;
    }

    /* Clear flag atomically. */
    cli();
    g_ctx.ramp_tick_flag = false;
    sei();

    switch (g_ctx.state) {

    case STATE_IDLE:
        /* Nothing to do — output is already off. */
        break;

    case STATE_RAMPING: {
        uint8_t cur = g_ctx.duty_current;
        uint8_t tgt = g_ctx.duty_target;

        if (cur < tgt) {
            /* Ramp up. */
            uint8_t delta = tgt - cur;
            cur += (delta < RAMP_STEP_SIZE) ? delta : RAMP_STEP_SIZE;
        } else if (cur > tgt) {
            /* Ramp down. */
            uint8_t delta = cur - tgt;
            cur -= (delta < RAMP_STEP_SIZE) ? delta : RAMP_STEP_SIZE;
        }

        g_ctx.duty_current = cur;
        pwm_set_duty(cur);

        if (cur == tgt) {
            g_ctx.state = (tgt == 0) ? STATE_IDLE : STATE_STEADY;
        }
        break;
    }

    case STATE_STEADY:
        /* Maintain target; re-apply in case of transient glitch. */
        pwm_set_duty(g_ctx.duty_current);
        break;

    case STATE_ERROR:
        /* Force output off and hold until cleared by SET_BRIGHTNESS 0. */
        pwm_set_duty(0);
        break;

    default:
        /* Unreachable in correct firmware; guard against memory corruption. */
        g_ctx.state = STATE_ERROR;
        pwm_set_duty(0);
        break;
    }
}

/**
 * @brief Return a human-readable name for a state (for STATUS responses).
 * @param s  State to name.
 * @return   Pointer to a string literal.
 */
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

/**
 * @brief Application entry point.
 *
 * Initialises hardware, enables interrupts, then spins in the superloop
 * processing UART commands and running the FSM.
 */
int main(void)
{
    hw_init();

    /* All peripherals configured — enable global interrupts. */
    sei();

    uart_send_string("BOOT OK\r\n");

    /* ------------------------------------------------------------------ */
    /* Superloop                                                            */
    /* ------------------------------------------------------------------ */
    for (;;) {

        /* Check for a complete UART command. */
        if (g_cmd_ready) {
            /* Take a local copy and release the ISR buffer immediately. */
            char local_cmd[CMD_BUF_LEN];

            cli();
            strncpy(local_cmd, (const char *)g_rx_buf, CMD_BUF_LEN - 1U);
            local_cmd[CMD_BUF_LEN - 1U] = '\0';
            g_cmd_ready = false;
            sei();

            process_command(local_cmd);
        }

        /* Advance the state machine. */
        fsm_run();

        /* Low-power idle between iterations (optional; remove if latency
         * matters more than power consumption). */
        /* sleep_mode(); */
    }

    /* Unreachable. */
    return 0;
}
