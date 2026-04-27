import serial
import sys
import time

PORT = "/dev/ttyACM0"
BAUD = 115200
TIMEOUT = 2

def open_port(PORT, BAUD, TIMEOUT):
    ser = serial.Serial(port=PORT, baudrate=BAUD, timeout=TIMEOUT)
    time.sleep(3)
    return ser

def send_command(ser, cmd):
    bytecmd  = (cmd + "\n").encode()
    ser.write(bytecmd)
    response = ser.readline()
    return response.decode().strip()

def poll_until_steady(ser, led_index):
    state_index = 2 + led_index * 4
    while True:
        response = send_command(ser, "STATUS")
        parts = response.split()
        print(f"State: {response}")
        if len(parts) >= 14:
            state = parts[state_index]
            if state == "STEADY" or state == "IDLE":
                return True
        time.sleep(0.5)

def poll_until_all_idle(ser):
    while True:
        response = send_command(ser, "STATUS")
        parts = response.split()
        print(f"State: {response}")
        if len(parts) >= 14 and parts[2] == "IDLE" and parts[6] == "IDLE" and parts[10] == "IDLE":
            return True
        time.sleep(0.5)

def set_red1(ser, pct):
    return send_command(ser, f"SET_RED1 {pct}")

def set_red2(ser, pct):
    return send_command(ser, f"SET_RED2 {pct}")

def set_green(ser, pct):
    return send_command(ser, f"SET_GREEN {pct}")

def sequence_start(ser):
    return send_command(ser, "SEQUENCE START")

def sequence_stop(ser):
    return send_command(ser, "SEQUENCE STOP")



def main():
    if len(sys.argv) < 2:
        print("Usage: python3 controller.py <command> [value]")
        sys.exit(1)
    
    command = sys.argv[1]

    with open_port(PORT,BAUD,TIMEOUT) as ser:
        match command:
            case "SET_RED1":
                response = set_red1(ser, sys.argv[2])
                print(f"Response: {response}")
                if response == "ACK":
                    poll_until_steady(ser, 0)
                    print("Done!")
            
            case "SET_RED2":
                response = set_red2(ser, sys.argv[2])
                print(f"Response: {response}")
                if response == "ACK":
                    poll_until_steady(ser, 1)
                    print("Done!")

            case "SET_GREEN":
                response = set_green(ser, sys.argv[2])
                print(f"Response: {response}")
                if response == "ACK":
                    poll_until_steady(ser, 2)
                    print("Done!")


            case "SEQUENCE":
                if len(sys.argv) < 3:
                    print("Usage: python3 controller.py SEQUENCE START|STOP")
                    sys.exit(1)
                if sys.argv[2] == "START":
                    response = sequence_start(ser)
                    print(f"Response: {response}")
                else:
                    response = sequence_stop(ser)
                    print(f"Response: {response}")
                    poll_until_all_idle(ser)
                    print("Done!")

            case "STATUS":
                response = send_command(ser, "STATUS")
                print(response)

            case _:
                print(f"Unknown command: {command}")
                sys.exit(1)

if __name__ == "__main__":
    main()