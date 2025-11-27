//V1.0.2 updates --> Cloud

#include <Project_inferencing.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>
#include "DHT11.h"
#include "demoOled.h"
#include "credentials.h"

//----------------------------
//For Cloud connection
// Default band is EU868
// Comment the first line below and uncomment the second line to use AS923 band
#define EU868
// #define AS923
#define mintxinterval 15000

char recv_buf[512];
bool is_exist = false;
bool is_join = false;
char AT_Appkey[100];
long timer = 0;
long loopTimer = 0;
//----------------------------
//Error tracker
int fault = 0;
//----------------------------
Adafruit_MPU6050 mpu;

#define CONVERT_G_TO_MS2 9.80665f
#define MAX_ACCEPTED_RANGE 2.0f
#define CONFIDENCE_THRESHOLD 0.6f

//----------------------------
//PB-LED board
#define LEDG 18  // Green LED on small PB-LED board
#define LEDY 19  // Yellow LED on small PB-LED board
#define LEDR 23  // Red LED on small PB-LED board
#define PB1 27   // Push Button 1 on small PB-LED board
#define PB2 25   // Push Button 2 on small PB-LED board
#define LED_ON_VAL LOW
#define LED_OFF_VAL HIGH
//----------------------------
//KitSet
#define Buzzer 14
#define kitsetPB 26   //Pressed HIGH
#define kitsetLED 12  //High to ON
//----------------------------
static bool debug_nn = false;
//----------------------------
//Thresholds
uint8_t vibrationThreshold = 5;
uint8_t humidityThreshold = 90;
uint8_t temperatureThreshold = 30;
//----------------------------
void setup() {
  //Initialize all indicators and inputs
  pinMode(LEDG, OUTPUT);
  pinMode(LEDY, OUTPUT);
  pinMode(LEDR, OUTPUT);
  pinMode(kitsetLED, OUTPUT);
  pinMode(Buzzer, OUTPUT);
  pinMode(PB1, INPUT);
  pinMode(PB2, INPUT);
  pinMode(kitsetPB, INPUT);
  digitalWrite(LEDG, LED_OFF_VAL);
  digitalWrite(LEDY, LED_OFF_VAL);
  digitalWrite(LEDR, LED_OFF_VAL);

  Serial.begin(115200);
  while (!Serial)
    ;
  Serial.println("EV Battery Pack and Suspension Condition Monitor");

  if (!mpu.begin()) {
    Serial.println("Failed to find MPU6050 chip");
    while (1) {
      delay(10);
    }
  }

  mpu.setAccelerometerRange(MPU6050_RANGE_2_G);
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_44_HZ);

  if (EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME != 3) {
    ei_printf("ERR: EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME should be equal to 3 (the 3 sensor axes)\n");
    return;
  }

  tts_init();
  setup_DHT11();
  oledInit();
  printTemplate(true);
  buzz(1000, 500);
}
//----------------------------
void loop() {
  sendData();
}
//----------------------------

void sendData() {
  if (millis() > loopTimer || digitalRead(kitsetPB) == HIGH) {

    String result = run_AI();
    float temp = readTemp();
    float humi = readHumid();
    float vol = analogReadA0();



    Serial.printf("\nTemperature: %.2f *C\t", temp);
    Serial.printf("Humidity: %.2f %%\n", humi);

    Serial.print("Result: ");
    Serial.println(result);

    oledSetTextCursor(0, 4);              // print result
    oled.print("                     ");  // Print AI result
    oledSetTextCursor(0, 4);
    oled.print(result);        // Print AI result
    oledSetTextCursor(14, 5);  // print temperature
    oled.print(temp);          // DUMMY - 4 columns with 1 decimal place
    oledSetTextCursor(14, 6);  // print humidity
    oled.print(humi);          // DUMMY - 3 columns with no decimal place
    oledSetTextCursor(6, 7);   // print ultrasonic value
    oled.print(fault);         // DUMMY - 5 columns integer
    oledSetTextCursor(16, 2);
    oled.print(vol);
    oled.display();

    // Check classifier output for severe vibration
    if (result == "slow_speed_severe_vibration" || result == "moderate_speed_severe_vibration" || result == "high_speed_severe_vibration") {
      fault++;
      Serial.print("SevereVibrationCount: ");
      Serial.println(fault);
    } else {
      fault = 0;
    }

    if (millis() > timer || digitalRead(kitsetPB) == HIGH) {
      if (is_exist) {   // if LoRa device is found
        if (is_join) {  // true for once only after setup() to join network
          if (at_send_check_response("+JOIN: Network joined", 12000, "AT+JOIN\r\n")) {
            is_join = false;  // do not join network again in the next loop
            digitalWrite(LEDY, LED_OFF_VAL);
            oledSetTextCursor(11, 1);
            oled.print(" Connected");
            oled.display();
          } else {
            at_send_check_response("+ID: AppEui", 1000, "AT+ID\r\n");
            Serial.print("JOIN failed!\r\n\r\n");
            digitalWrite(LEDY, LED_ON_VAL);
            oledSetTextCursor(11, 1);
            oled.print(" Error    ");
            oled.display();
          }
        } else {  // combine sensor data with AT command to transmit(uplink) and receive (downlink) if any
          float xVol = vol * 100;
          int codedResult = parseResult(result);
          char cmd[256];
          sprintf(cmd, "AT+CMSGHEX=\"%04X%04X%04X%04X%04X\"\r\n", (int)temp, (int)humi, (int)xVol, (int)fault, (int)codedResult);
          Serial.println(cmd);
          if (at_send_check_response("Done", 10000, cmd)) {
            if (recv_parse(recv_buf) == 0) {
              Serial.println("No RX data received.");
            }
          } else {
            Serial.print("Send failed!\r\n\r\n");
          }
          timer = millis() + max(mintxinterval, 20000);  // LoRa is not meant to transmit data too often (Fair Use Policy)
          fault = 0;                                     // Reset counter after sending
          Serial.print("SevereVibrationCount after reset: ");
          Serial.println(fault);
        }
        digitalWrite(LEDR, LED_OFF_VAL);
      } else {
        oledSetTextCursor(11, 1);
        oled.print(" Error    ");
        oled.display();
        digitalWrite(LEDR, LED_ON_VAL);
        timer = millis() + 1000;  // if no LoRa device is found, read sensor data every 1 second
      }
    }
    //Timer for main loop
    loopTimer = millis() + 3000;
  }
}

/*** Functions  ***/

void tts_init() {
  delay(5000);          // let LoRa E5 start up before initializing it
  Serial2.begin(9600);  // Setup communication with Lora-E5 module that is connected to UART2
  Serial.print("E5 LORAWAN INIT\r\n");

  if (at_send_check_response("+AT: OK", 100, "AT\r\n")) {
    is_exist = true;
    at_send_check_response("+ID: AppEui", 1000, "AT+ID\r\n");
    at_send_check_response("+MODE: LWOTAA", 1000, "AT+MODE=LWOTAA\r\n");

#ifdef EU868
    at_send_check_response("+DR: EU868", 1000, "AT+DR=EU868\r\n");
    at_send_check_response("+CH: NUM", 1000, "AT+CH=NUM,0-2\r\n");
#endif

#ifdef AS923
    at_send_check_response("+DR: AS923", 1000, "AT+DR=AS923\r\n");
    at_send_check_response("+CH: NUM", 1000, "AT+CH=NUM,0-1\r\n");
#endif

    sprintf(AT_Appkey, "\"AT+KEY=APPKEY,\"%s\"\r\n\"", Appkey);

    //at_send_check_response("+CH: NUM", 1000, "AT+CH=NUM,0-1\r\n");
    at_send_check_response("+KEY: APPKEY", 1000, AT_Appkey);
    at_send_check_response("+CLASS: C", 1000, "AT+CLASS=A\r\n");
    at_send_check_response("+PORT: 8", 1000, "AT+PORT=8\r\n");

    delay(200);
    Serial.println("LoRaWAN");
    is_join = true;
  } else {
    is_exist = false;
    Serial.print("No E5 module found.\r\n");
  }
}

// This function sends command (p_cmd) to LoRa E5 module,
// stores its response (recv_buf), and checks whether it is correct or not:
// returns 1 if the response is correct (according to p_ack)
// returns 0 if the response is wrong
int at_send_check_response(const char *p_ack, int timeout_ms, const char *p_cmd) {
  int ch;
  int index = 0;
  int startMillis = 0;
  memset(recv_buf, 0, sizeof(recv_buf));  // set recv_buf to zeros
  Serial2.printf(p_cmd);                  // send command to LoRa E5
  Serial.printf(p_cmd);
  delay(200);

  startMillis = millis();

  if (p_ack == NULL) {
    return 0;
  }

  do {
    while (Serial2.available() > 0) {  // as long as LoRa module receives data
      ch = Serial2.read();             // read the data
      recv_buf[index++] = ch;          // store in recv_buf
      Serial.print((char)ch);          // display in Serial Monitor
      delay(2);
    }

    if (strstr(recv_buf, p_ack) != NULL) {  // if p_ack is found in recv_buf, return 1
      return 1;
    }

  } while (millis() - startMillis < timeout_ms);  // Read the response from LoRa E5 within the timeout_ms
  return 0;
}

// This function takes the received message (recv_buf)
// and looks for the downlink data:
// returns 0 if there is no downlink data, otherwise
// returns 1
char recv_parse(char *p_msg) {
  if (p_msg == NULL) {
    return NULL;
  }
  char *p_start = NULL;

  // insert code from the last point in the worksheet here
  char data;
  p_start = strstr(p_msg, "RX");
  if (p_start && (1 == sscanf(p_start, "RX: \"%2x\"", &data))) {
    Serial.printf("rx: %d\n", data);  //print out data in Serial monitor
    toggleWarningLED(data);
    return 1;
  }

  return 0;
}
//----------------------------
String run_AI() {
  // ei_printf("\nStarting inferencing in 2 seconds...\n");
  // delay(1000);
  // ei_printf("Starting inferencing in 1 seconds...\n");
  // delay(1000);
  ei_printf("Sampling...\n");

  float buffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE] = { 0 };

  for (size_t ix = 0; ix < EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE; ix += 3) {
    uint64_t next_tick = micros() + (EI_CLASSIFIER_INTERVAL_MS * 1000);

    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);

    buffer[ix + 0] = a.acceleration.x;
    buffer[ix + 1] = a.acceleration.y;
    buffer[ix + 2] = a.acceleration.z;

    delayMicroseconds(next_tick - micros());
  }

  signal_t signal;
  int err = numpy::signal_from_buffer(buffer, EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal);
  if (err != 0) {
    ei_printf("Failed to create signal from buffer (%d)\n", err);
    return "";
  }

  ei_impulse_result_t result = { 0 };

  err = run_classifier(&signal, &result, debug_nn);
  if (err != EI_IMPULSE_OK) {
    ei_printf("ERR: Failed to run classifier (%d)\n", err);
    return "";
  }

  ei_printf("Predictions ");
  ei_printf("(DSP: %d ms., Classification: %d ms., Anomaly: %d ms.)",
            result.timing.dsp, result.timing.classification, result.timing.anomaly);
  ei_printf(": \n");

  float maxp = 0.0, temp;
  int imax = 0;
  for (size_t ix = 0; ix < EI_CLASSIFIER_LABEL_COUNT; ix++) {
    temp = result.classification[ix].value;
    ei_printf("    %s: %.5f\n", result.classification[ix].label, result.classification[ix].value);
    if (result.classification[ix].value > maxp) {
      maxp = temp;
      imax = ix;
    }
  }

  if (maxp > CONFIDENCE_THRESHOLD) {
    ei_printf("RESULT = %s\n", result.classification[imax].label);
    return result.classification[imax].label;
  } else {
    ei_printf("RESULT is uncertain.\n");
    return "RESULT is uncertain.";
  }
}
//----------------------------
//Read and return the Voltage at A0
float analogReadA0() {
  uint16_t adcVal = analogRead(A0);
  float voltage = (adcVal / 4095.0) * 3.3;
  return voltage;
}
//----------------------------
void toggleWarningLED(char val) {
  if (val == 1) {                   // if RX data = 0x01
    digitalWrite(kitsetLED, HIGH);  // ON LED
    digitalWrite(LEDG, LED_OFF_VAL);
    buzz(1000, 1500);
    oledSetTextCursor(12, 7);
    oled.print("Critical");
  } else if (val == 0) {
    digitalWrite(kitsetLED, LOW);  // OFF LED
    digitalWrite(LEDG, LED_ON_VAL);
    oledSetTextCursor(12, 7);
    oled.print("None");
  }
  oled.display();
}
//----------------------------
void buzz(uint16_t freq, unsigned long duration) {
  tone(Buzzer, freq, duration);
}
//----------------------------
int parseResult(String result) {
  if (result == "crawl_speed") return 0;
  if (result == "high_speed") return 1;
  if (result == "high_speed_severe_vibration") return 2;
  if (result == "moderate_speed") return 3;
  if (result == "moderate_speed_severe_vibration") return 4;
  if (result == "slow_speed") return 5;
  if (result == "slow_speed_severe_vibration") return 6;
  if (result == "stationary") return 7;
  return 8;  // default case for unknown result
}