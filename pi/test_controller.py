import sys
import time
from controller import open_port, send_command, poll_until_steady, poll_until_all_idle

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
    test("All LEDs IDLE state", parts[2] == "IDLE" and parts[6] == "IDLE" and parts[10] == "IDLE")
    test("Manual Mode on start", parts[14] == "MANUAL")


def test_led(ser, led_index):
    commands = ["SET_RED1", "SET_RED2", "SET_GREEN"]
    cmd = commands[led_index]
    state_index = 2 + led_index * 4

    #0 from IDLE
    ack = send_command(ser, f"{cmd} 0")
    test(f"{cmd} ACK received", ack == "ACK")
    response = send_command(ser,  "STATUS")
    parts = response.split()
    test("IDLE state", parts[state_index] == "IDLE")
    test("LEDs OFF", parts[state_index+1] == "0" and parts[state_index+2] == "0")
    
    #50 from IDLE
    ack = send_command(ser, f"{cmd} 50")
    test(f"{cmd} ACK received", ack == "ACK")
    response = send_command(ser,  "STATUS")
    parts = response.split()
    test("RAMPING state", parts[state_index] == "RAMPING")
    test("STEADY at 50%", poll_until_steady(ser, led_index))
    #RESET to 0
    send_command(ser, f"{cmd} 0")
    poll_until_all_idle(ser)

    #100 from IDLE
    ack = send_command(ser, f"{cmd} 100")
    test(f"{cmd} ACK received", ack == "ACK")
    response = send_command(ser,  "STATUS")
    parts = response.split()
    test("RAMPING state", parts[state_index] == "RAMPING")
    test("STEADY at 100%", poll_until_steady(ser, led_index))

    #0 from STEADY
    ack = send_command(ser, f"{cmd} 0")
    test(f"{cmd} ACK received", ack == "ACK")
    poll_until_all_idle(ser)
    response = send_command(ser,  "STATUS")
    parts = response.split()
    test("IDLE state from STEADY", parts[state_index] == "IDLE")



def test_brightness_all(ser):
    response = send_command(ser, "SET_BRIGHTNESS 50")
    test("ACK received", response == "ACK")
    status = send_command(ser, "STATUS")
    parts = status.split()
    test("ALL RAMPING", parts[2] == "RAMPING" and parts[6] == "RAMPING" and parts[10] == "RAMPING")
    test("ALL STEADY", poll_until_steady(ser, 0) and poll_until_steady(ser, 1) and poll_until_steady(ser, 2))



def test_sequence(ser):
    ack = send_command(ser, "SEQUENCE START")
    test("ACK received", ack == "ACK")
    response = send_command(ser, "STATUS")
    parts = response.split()
    test("SEQUENCE MODE", parts[14] == "SEQUENCE")

    print("Waiting for sequence to run...")
    time.sleep(8)

    ack = send_command(ser, "SEQUENCE STOP")
    test("ACK received", ack == "ACK")
    poll_until_all_idle(ser)
    response = send_command(ser, "STATUS")
    parts = response.split()
    test("All LEDs IDLE state", parts[2] == "IDLE" and parts[6] == "IDLE" and parts[10] == "IDLE")
    

def test_invalid_command(ser):
    response = send_command(ser, "INVALID COMMAND")
    test("Invalid command", response == "NACK")

def test_out_of_range(ser):
    response = send_command(ser, "SET_BRIGHTNESS 101")
    test("Out of range command", response == "NACK")

def test_status_format(ser):
    send_command(ser, "SET_BRIGHTNESS 0")
    poll_until_all_idle(ser)
    response = send_command(ser, "STATUS")
    parts = response.split()
    status_format = ["STATUS", "RED1", "IDLE", "0", "0", "RED2", "IDLE", "0", "0", "GREEN", "IDLE", "0", "0", "MODE", "MANUAL"]
    test("Status correct length", len(parts) == len(status_format))
    if len(parts) == len(status_format):
        for i in range(len(parts)):
            test(f"Status correct format {i}", parts[i] == status_format[i])
    


if __name__ == "__main__":
    print("=== HIL Test Suite === \n")
    with open_port(PORT,BAUD, TIMEOUT) as ser:
        test_uppstart(ser)
        test_led(ser,0)
        test_led(ser,1)
        test_led(ser,2)
        test_brightness_all(ser)
        test_sequence(ser)
        test_invalid_command(ser)
        test_out_of_range(ser)
        test_status_format(ser)
        pass
    print(f"\n=== Results: {passed} passed, {failed} failed ===")
    sys.exit(0 if failed == 0 else 1)
