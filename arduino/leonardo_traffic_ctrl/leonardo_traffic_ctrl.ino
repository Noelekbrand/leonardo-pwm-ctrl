
const uint8_t PWM_PIN_RED1  = 9;
const uint8_t PWM_PIN_RED2  = 10;
const uint8_t PWM_PIN_GREEN = 11;

const uint16_t RAMP_INTERVAL_MS = 10;
const uint8_t  RAMP_STEP        = 3;

static const uint8_t CMD_BUF_LEN = 64;
static char    g_cmd_buf[CMD_BUF_LEN];
static uint8_t g_cmd_head = 0;


uint8_t  g_seq_step  = 0;
uint32_t g_seq_timer = 0;

void sequence_run();

typedef enum {
  STATE_IDLE    = 0,
  STATE_RAMPING = 1,
  STATE_STEADY  = 2,
  STATE_ERROR   = 3
} AppState;

typedef enum {
  MODE_MANUAL    = 0,
  MODE_SEQUENCE  = 1
} AppMode;

AppMode g_mode = MODE_MANUAL;

const char* state_name(AppState s) {
  switch(s) {
    case STATE_IDLE:    return "IDLE";
    case STATE_RAMPING: return "RAMPING";
    case STATE_STEADY:  return "STEADY";
    case STATE_ERROR:   return "ERROR";
    default:            return "UNKNOWN";
  }
}

const char* mode_name(AppMode m) {
  switch(m) {
    case MODE_MANUAL:   return "MANUAL";
    case MODE_SEQUENCE: return "SEQUENCE";
    default:            return "UNKNOWN";
  }
}


const char* LED_name(uint8_t index) {
  switch (index) {
    case 0: return "RED1";
    case 1: return "RED2";
    case 2: return "GREEN";
    default: return "UNKNOWN";
  }
}

uint8_t pct_to_duty(uint8_t pct) {
  return (uint8_t)(((uint16_t)pct * 255U + 50U) / 100U);
}

uint8_t duty_to_pct(uint8_t duty) {
  return (uint8_t)(((uint16_t)duty * 100U + 127U) / 255U);
}
struct LED {
  uint8_t pin;
  uint8_t duty_current;
  uint8_t duty_target;
  uint8_t brightness_pct;
  uint32_t last_ramp_ms;
  AppState state;
};

LED g_leds[3]; //index 0=red1, 1=red2, 2=green



void setup() {

  //Initiate all three LEDs to pin 9,10,11
  g_leds[0].pin = 9;
  g_leds[1].pin = 10;
  g_leds[2].pin = 11;

  pinMode(g_leds[0].pin, OUTPUT);
  analogWrite(g_leds[0].pin, 0);
  
  pinMode(g_leds[1].pin, OUTPUT);
  analogWrite(g_leds[1].pin, 0);

  pinMode(g_leds[2].pin, OUTPUT);
  analogWrite(g_leds[2].pin, 0);

  for (int i = 0; i < 3; i++) {
  g_leds[i].duty_current   = 0;
  g_leds[i].duty_target    = 0;
  g_leds[i].brightness_pct = 0;
  g_leds[i].last_ramp_ms   = 0;
  g_leds[i].state          = STATE_IDLE;
  }
  

  Serial.begin(115200);

  Serial.print("BOOT OK\r\n");

}

void set_led_target(uint8_t led_index, uint8_t pct) {

  uint8_t new_duty = pct_to_duty(pct);

  g_leds[led_index].brightness_pct = pct;
  g_leds[led_index].duty_target = new_duty;

  if (new_duty == g_leds[led_index].duty_current) {
    if (new_duty == 0) {
      g_leds[led_index].state = STATE_IDLE;          
    } else {
      g_leds[led_index].state = STATE_STEADY;         
    }
  } else {
    g_leds[led_index].state = STATE_RAMPING;            
  }
}

void fsm_run(uint8_t led_index) {

  if (g_leds[led_index].state != STATE_RAMPING) return;


  //Time check, if difference between now and last_ramp is less than interval -> not ready yet...
  //When ready -> update last_ramp to now
  uint32_t now = millis();
  if(now - g_leds[led_index].last_ramp_ms < RAMP_INTERVAL_MS) return;
  g_leds[led_index].last_ramp_ms = now;
  
  uint8_t cur = g_leds[led_index].duty_current;
  uint8_t tgt = g_leds[led_index].duty_target;

  //If tgt > cur add delta or ramp_step, if cur close to target add delta instead for protection
  if (cur < tgt) {
    uint8_t delta = tgt - cur;
    cur += (delta < RAMP_STEP) ? delta : RAMP_STEP;
  } else if ( cur > tgt) {
    uint8_t delta = cur - tgt;
    cur -= (delta < RAMP_STEP) ? delta : RAMP_STEP;
  }

  g_leds[led_index].duty_current = cur;
  analogWrite(g_leds[led_index].pin, cur);

  if(cur == tgt) {
    g_leds[led_index].state = (tgt == 0) ? STATE_IDLE : STATE_STEADY;
  }
}

void fsm_all() {
  for(int i = 0; i < 3; i++) {
    fsm_run(i);
  }
}

void parse_command(char* cmd) {
  //SET_RED1 XX 
  if(strncmp(cmd, "SET_RED1 ", 9) == 0) {
    char* arg = cmd + 9;
    long val = atol(arg);

    if (val < 0 || val > 100 ) {
      Serial.print("NACK\r\n");
      return;
    }

    set_led_target(0, (uint8_t)val);
    Serial.print("ACK\r\n");
  }

  //SET_RED2 XX 
  else if(strncmp(cmd, "SET_RED2 ", 9) == 0) {
    char* arg = cmd + 9;
    long val = atol(arg);

    if (val < 0 || val > 100 ) {
      Serial.print("NACK\r\n");
      return;
    }

    set_led_target(1, (uint8_t)val);
    Serial.print("ACK\r\n");
  }

  //SET_GREEN XX 
  else if(strncmp(cmd, "SET_GREEN ", 10) == 0) {
    char* arg = cmd + 10;
    long val = atol(arg);

    if (val < 0 || val > 100 ) {
      Serial.print("NACK\r\n");
      return;
    }

    set_led_target(2, (uint8_t)val);
    Serial.print("ACK\r\n");
  }

  //SET_BRIGHTNESS
  else if(strncmp(cmd, "SET_BRIGHTNESS ", 15) == 0) {
    char* arg = cmd + 15;
    long val = atol(arg);

    if (val < 0 || val > 100 ) {
      Serial.print("NACK\r\n");
      return;
    }
    set_led_target(0, (uint8_t)val);
    set_led_target(1, (uint8_t)val);
    set_led_target(2, (uint8_t)val);
    Serial.print("ACK\r\n");
  }
  //SEQUENCE START
  else if(strcmp(cmd, "SEQUENCE START") == 0) {
    g_mode = MODE_SEQUENCE;
    g_seq_step = 0;
    g_seq_timer = millis();
    set_led_target(0, 100);
    set_led_target(1, 0);
    set_led_target(2, 0);
    Serial.print("ACK\r\n");
  }

  //SEQUENCE STOP
  else if(strcmp(cmd, "SEQUENCE STOP") == 0) {
    g_mode = MODE_MANUAL;
    set_led_target(0, 0);
    set_led_target(1, 0);
    set_led_target(2, 0);
    Serial.print("ACK\r\n");
  }


  //STATUS
  else if(strcmp(cmd, "STATUS") == 0) {
    Serial.print("STATUS");
    for(int i = 0; i < 3; i++) {
      Serial.print(" ");
      Serial.print(LED_name(i));
      Serial.print(" ");
      Serial.print(state_name(g_leds[i].state));
      Serial.print(" ");
      Serial.print(duty_to_pct(g_leds[i].duty_current));
      Serial.print(" ");
      Serial.print(g_leds[i].brightness_pct);
    }
    Serial.print(" MODE ");
    Serial.print(mode_name(g_mode));
    Serial.print("\r\n");
  }
  else {
    Serial.print("NACK\r\n");
  }
}

void sequence_run() {
  if (g_mode != MODE_SEQUENCE) return;

  uint32_t now = millis();

  uint32_t step_duration;
  if (g_seq_step == 0 || g_seq_step == 2) {
    step_duration = 3000;
  } else {
    step_duration = 1000;
  }

  if (now - g_seq_timer < step_duration) return;

  g_seq_timer = now;
  g_seq_step = (g_seq_step + 1) % 4; // 0->1->2->3->0->...

  switch (g_seq_step) {
    case 0:
      set_led_target(0, 100);
      set_led_target(1, 0);
      set_led_target(2, 0);
      break;
    case 1:
      set_led_target(0, 50);
      set_led_target(1, 50);
      set_led_target(2, 0);
      break;
    case 2:
      set_led_target(0, 0);
      set_led_target(1, 0);
      set_led_target(2, 100);
      break;
    case 3:
      set_led_target(0, 0);
      set_led_target(1, 0);
      set_led_target(2, 0);
      break;
  }
}


void loop() {
  //Reads serial for each char
  while (Serial.available() > 0) {
    char c = (char)Serial.read();

    if(c == '\n' || c == '\r') {
      if (g_cmd_head > 0) {
        g_cmd_buf[g_cmd_head] = '\0';
        g_cmd_head = 0;
        parse_command(g_cmd_buf);
      }
    } else {
      if (g_cmd_head < CMD_BUF_LEN - 1) {
        g_cmd_buf[g_cmd_head++] = c;
        }
      }
    }
  
  //Always runs
  fsm_all();
  sequence_run();

}
