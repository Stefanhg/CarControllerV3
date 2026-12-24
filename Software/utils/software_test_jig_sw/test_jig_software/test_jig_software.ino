#define POWER_RELAY 12
#define SPEEDOMETER_OUT 3
#define IGNITION_OUT 5
#define CHARGE_STOP_SIG_OUT 4
#define REV_SIG_OUT 6
#define REV_SIG_IN_RELAY 7

/*
REV_SIG_IN_RELAY connects to K1 NO pin and Common is connected to 5V
Setting REV_SIG_OUT HIGH while ignition is HIGH should latch the relay.
*/

const unsigned long PULSES_PER_KM = 10000UL; // Bench-test calibration
const int MAX_SPEED_KMH = 1000;

int current_speed = 0;
unsigned long half_period_us = 0;
unsigned long last_toggle_us = 0;

void set_speed(int speed) {
  noTone(SPEEDOMETER_OUT);
  digitalWrite(SPEEDOMETER_OUT, LOW);
  current_speed = speed;
  half_period_us = 0;

  if (speed == 0) return;

  unsigned int frequency = (speed * PULSES_PER_KM + 1800UL) / 3600UL;
  if (frequency >= 31) {
    tone(SPEEDOMETER_OUT, frequency);
  } else {
    // The Uno's tone() cannot generate frequencies below 31 Hz.
    half_period_us = 1800000000UL / (speed * PULSES_PER_KM);
    last_toggle_us = micros();
  }
}

void set_power(bool state) {
  if (!state) {
    digitalWrite(IGNITION_OUT, LOW);
    digitalWrite(REV_SIG_OUT, LOW);
    digitalWrite(CHARGE_STOP_SIG_OUT, LOW);
    set_speed(0);
  }
  digitalWrite(POWER_RELAY, !state);
}

void print_speed() {
  Serial.print(F("speed="));
  Serial.print(current_speed);
  Serial.print(F(" km/h target="));
  Serial.print(current_speed * (PULSES_PER_KM / 3600.0), 2);
  Serial.println(F(" Hz (10000 pulses/km, bench test)"));
}

void setup() {
  digitalWrite(POWER_RELAY, HIGH);
  pinMode(POWER_RELAY, OUTPUT);
  pinMode(SPEEDOMETER_OUT, OUTPUT);
  pinMode(CHARGE_STOP_SIG_OUT, OUTPUT);
  pinMode(IGNITION_OUT, OUTPUT);
  pinMode(REV_SIG_OUT, OUTPUT);
  pinMode(REV_SIG_IN_RELAY, INPUT); // External pull-down on NO contact
  set_power(false);

  Serial.begin(115200);
  Serial.setTimeout(20);
  Serial.println(F("Commands: speed [0-1000], power on|off, ignition on|off, reverse on|off, charger on|off, relay, help"));
  Serial.println(F("Calibration: 10000 pulses/km (bench test only)"));
}

void loop() {
  if (half_period_us != 0 && micros() - last_toggle_us >= half_period_us) {
    last_toggle_us = micros();
    digitalWrite(SPEEDOMETER_OUT, !digitalRead(SPEEDOMETER_OUT));
  }

  if (Serial.available()) {
    String command = Serial.readStringUntil('\n');
    command.trim();

    if (command == "speed") {
      print_speed();
    } else if (command == "help") {
      Serial.println(F("Commands: speed [0-1000], power on|off, ignition on|off, reverse on|off, charger on|off, relay, help"));
    } else if (command == "ignition on" || command == "ignition off") {
      bool enabled = command == "ignition on";
      digitalWrite(IGNITION_OUT, enabled);
      Serial.println(enabled ? F("ignition=on") : F("ignition=off"));
    } else if (command == "reverse on" || command == "reverse off") {
      bool enabled = command == "reverse on";
      digitalWrite(REV_SIG_OUT, enabled);
      Serial.println(enabled ? F("reverse=on") : F("reverse=off"));
    } else if (command == "charger on" || command == "charger off") {
      bool plugged = command == "charger on";
      // The connector supplies drive permission only when unplugged.
      digitalWrite(CHARGE_STOP_SIG_OUT, plugged ? LOW : HIGH);
      Serial.println(plugged ? F("charger=on") : F("charger=off"));
    } else if (command == "relay") {
      Serial.println(digitalRead(REV_SIG_IN_RELAY) ? F("relay=on") : F("relay=off"));
    } else if (command == "power on") {
      set_power(true);
      Serial.println(F("power=on"));
    } else if (command == "power off") {
      set_power(false);
      Serial.println(F("power=off"));
    } else if (command.startsWith("speed ")) {
      String value = command.substring(6);
      value.trim();
      bool valid = value.length() > 0 && value.length() <= 4;
      for (unsigned int i = 0; i < value.length(); ++i) {
        if (!isDigit(value[i])) valid = false;
      }

      int speed = value.toInt();
      if (!valid || speed > MAX_SPEED_KMH) {
        Serial.println(F("ERR speed must be an integer from 0 to 1000"));
      } else {
        set_speed(speed);
        print_speed();
      }
    } else if (command.length() > 0) {
      Serial.println(F("ERR invalid command, see help"));
    }
  }
}
