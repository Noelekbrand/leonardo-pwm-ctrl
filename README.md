# PWM controller with Raspberry Pi HIL testing

Firmware on an Arduino Leonardo that drives three LEDs, tested automatically by a Raspberry Pi with 61 checks.

![Arduino Leonardo, breadboard with LEDs and a Raspberry Pi on a desk](docs/img/hardware-lit.jpg)

Full case with more pictures: [noelekbrand.github.io/portfolio](https://noelekbrand.github.io/portfolio/projects/pwm-controller.html)

## Overview

I wanted a small but realistic HIL setup on cheap hardware: firmware on one board, and a separate test master that checks it without anyone touching it.

![System diagram: Raspberry Pi test master talks to the Leonardo over USB serial, the Leonardo drives three LEDs with PWM](docs/img/system-diagram.png)

## Features

- Three PWM channels, each with its own state machine: idle, ramping and steady
- Smooth brightness ramps with a non blocking timer
- A traffic light mode that runs a sequence on its own
- A plain text protocol over USB serial at 115200 baud. Every command gets an `ACK` or `NACK`.
- A Python library on the Raspberry Pi that sends commands and waits for state changes
- A test suite that covers startup, each channel, brightness, the sequence, invalid commands, out of range values and the status format

## Commands

| Command | What it does |
|---|---|
| `SET_RED1 <0-100>` | Ramps the first red LED to the given brightness |
| `SET_RED2 <0-100>` | Ramps the second red LED |
| `SET_GREEN <0-100>` | Ramps the green LED |
| `SET_BRIGHTNESS <0-100>` | Ramps all three |
| `SEQUENCE START` / `SEQUENCE STOP` | Starts or stops the traffic light sequence |
| `STATUS` | Reports mode and the state and brightness of each LED |

## Hardware

- Arduino Leonardo (ATmega32U4)
- Three LEDs with resistors on a breadboard, on pins 9, 10 and 11
- Raspberry Pi 3 as test master, connected over USB

## Repository layout

| Folder | Content |
|---|---|
| `arduino/` | The firmware used on the bench |
| `src/` | An earlier single channel version in plain C with LUFA |
| `pi/` | `controller.py` (serial library) and `test_controller.py` (test suite) |

## How to run

1. Flash `arduino/leonardo_traffic_ctrl/leonardo_traffic_ctrl.ino` to the Leonardo.
2. Connect it to the Raspberry Pi with USB. The default port is `/dev/ttyACM0`.
3. On the Pi:

```
pip install -r requirements.txt
cd pi
python3 test_controller.py
```

## Result

The suite runs 61 checks in 8 test functions, and all pass. Unknown commands and out of range values are rejected with a `NACK`, and the tests check that they are.

![Test run on the Raspberry Pi: 61 passed, 0 failed](docs/img/test-run.png)

## What I learned

How to design a protocol that is easy to test, and why every command should answer, even when it fails.
