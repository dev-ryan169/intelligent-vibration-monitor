#include "DHT11.h"

//DHT11----------------------------------------
#define DHTPIN 13     // Pin where the DHT11 is connected
#define DHTTYPE DHT11 // DHT 11

DHT dht(DHTPIN, DHTTYPE);

void setup_DHT11() {
  dht.begin();
}

//DHT11----------------------------------------
float readTemp() {
  float t = dht.readTemperature();
  // Check if any reads failed and exit early (to try again).
  if (isnan(t)) { // Check if the temperature read is NaN
    Serial.println("Failed to read from DHT sensor!");
    return NAN;
  }
  return t;
}

float readHumid() {
  float h = dht.readHumidity();
  // Check if any reads failed and exit early (to try again).
  if (isnan(h)) { // Check if the humidity read is NaN
    Serial.println("Failed to read from DHT sensor!");
    return NAN;
  }
  return h;
}
