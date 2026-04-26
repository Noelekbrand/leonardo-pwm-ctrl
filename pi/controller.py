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

def poll_until_steady(ser):
    while True:
        response = send_command(ser, "STATUS")
        parts = response.split()
        print(f"State: {response}")
        if len(parts) >= 2 and parts[1] == "STEADY":
            return True
        time.sleep(1)

def poll_until_idle(ser):
    while True:
        response = send_command(ser, "STATUS")
        parts = response.split()
        print(f"State: {response}")
        if len(parts) >= 2 and parts[1] == "IDLE":
            return True
        time.sleep(1)

def main():
    if len(sys.argv) < 2:
        print("Usage: python3 controller.py <0-100>")
        sys.exit(1)

    brightness = int(sys.argv[1])
    if not 0 <= brightness <= 100:
        print("Wrong: value must be between 0 and 100")
        sys.exit(1)

    with open_port(PORT, BAUD, TIMEOUT) as ser:
        response = send_command(ser, f"SET_BRIGHTNESS {brightness}")  
        print(f"Response: {response}")
        if response == "ACK":
            poll_until_steady(ser)        
            print("Done!")
        else:
            print("NACK: Leonardo refused command")

if __name__ == "__main__":
    main()