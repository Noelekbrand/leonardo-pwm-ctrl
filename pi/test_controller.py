import sys
import time
from controller import open_port, send_command, poll_until_steady, poll_until_idle

PORT = "/dev/ttyACM0"
BAUD = 115200
TIMEOUT = 2

passed = 0
failed = 0

def test(name, condition):
    global passed, failed
    if condition:
        print(f" PASS {name}")
        passed += 1
    else:
        print(f" FAIL {name}")
        failed += 1

def test_uppstart(ser):
    response = send_command(ser, "STATUS")
    parts = response.split()
    test("STATUS gives answer", parts[0] == "STATUS")
    test("IDLE is second word", parts[1] == "IDLE")

def test_brightness_0_from_idle(ser):
    response = send_command(ser, "SET_BRIGHTNESS 0")
    test("ACK received", response == "ACK")
    status = send_command(ser, "STATUS")
    parts = status.split()
    test("IDLE state", len(parts) >= 2 and parts[1] == "IDLE")
    test("LED OFF", len(parts) >= 4 and parts[2] == "0" and parts[3] == "0")

def test_brightness_50(ser):
    response = send_command(ser, "SET_BRIGHTNESS 50")
    test("ACK received", response == "ACK")
    status = send_command(ser, "STATUS")
    parts = status.split()
    test("RAMPING state", len(parts) >= 2 and parts[1] == "RAMPING")
    test("STEADY at 50%", poll_until_steady(ser))

def test_brightness_100(ser):
    response = send_command(ser, "SET_BRIGHTNESS 100")
    test("ACK received", response == "ACK")
    status = send_command(ser, "STATUS")
    parts = status.split()
    test("RAMPING state", len(parts) >= 2 and parts[1] == "RAMPING")
    test("STEADY at 100%", poll_until_steady(ser))

def test_brightness_0_from_steady(ser):
    response = send_command(ser, "SET_BRIGHTNESS 50")
    test("ACK received", response == "ACK")
    poll_until_steady(ser)
    send_command(ser, "SET_BRIGHTNESS 0")
    status = send_command(ser, "STATUS")
    parts = status.split()
    test("RAMPING state", len(parts) >= 2 and parts[1] == "RAMPING")
    poll_until_idle(ser)
    status_new = send_command(ser, "STATUS")
    parts_new = status_new.split()
    test("IDLE state", len(parts_new) >= 2 and parts_new[1] == "IDLE")

def test_invalid_command(ser):
    response = send_command(ser, "INVALID COMMAND")
    test("Invalid command", response == "NACK")

def test_out_of_range(ser):
    response = send_command(ser, "SET_BRIGHTNESS 101")
    test("Out of range command", response == "NACK")

def test_status_format(ser):
    send_command(ser, "SET_BRIGHTNESS 0")
    poll_until_idle(ser)
    response = send_command(ser, "STATUS")
    parts = response.split()
    test("Status correct format", parts[0] == "STATUS" and parts[1] == "IDLE")


if __name__ == "__main__":
    print("=== HIL Test Suite === \n")
    with open_port(PORT,BAUD, TIMEOUT) as ser:
        test_uppstart(ser)
        test_brightness_0_from_idle(ser)
        test_brightness_50(ser)
        test_brightness_100(ser)
        test_brightness_0_from_steady(ser)
        test_invalid_command(ser)
        test_out_of_range(ser)
        test_status_format(ser)
        pass
    print(f"\n=== Results: {passed} passed, {failed} failed ===")
    sys.exit(0 if failed == 0 else 1)
