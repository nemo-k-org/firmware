#include <OneWire.h>
#include <DallasTemperature.h>

#define ONEWIRE_PIN 2

OneWire oneWire(ONEWIRE_PIN);
DallasTemperature sensors(&oneWire);

const char* const sensorLegends[] = { "Temperature (K)" };
const uint8_t sensorDecimals[] = { 1 };

void sensorSetup() {
    sensors.begin();
    webServerSetupSensorValues(sensorLegends, 1, sensorDecimals);
}

void sensorLoop() {
    sensors.requestTemperatures();

    float tempCelsius = sensors.getTempCByIndex(0);

    if (tempCelsius != DEVICE_DISCONNECTED_C) {
        float tempKelvin = tempCelsius + 273.15;
        webServerSetSensorValue(0, tempKelvin);
        if (nemokPrefs.get(NemokPreferences::KEY).length() > 0) {
            sigK.sendDelta(nemokPrefs.get(NemokPreferences::KEY), tempKelvin);
        }
    } else {
        webServerSetSensorValue(0, NAN);
    }
}
