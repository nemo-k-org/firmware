#include <max6675.h>

int spiDO = 3;  // ESP01 GPIO 3 (pin 7)
int spiCS = 2;  // ESP01 GPIO 2 (pin 3)
int spiCLK = 0; // ESP01 GPIO 0 (pin 5)

MAX6675 max6675(spiCLK, spiCS, spiDO);

const char* const sensorLegends[] = { "Temperature (K)" };
const uint8_t sensorDecimals[] = { 2 };

void sensorSetup() {
    webServerSetupSensorValues(sensorLegends, 1, sensorDecimals);
}

void sensorLoop() {
    // readCelsius() returns NAN if the thermocouple is disconnected; shown as "-"
    float tempCelsius = max6675.readCelsius();

    if (tempCelsius != NAN) {
        float tempKelvin = tempCelsius + 273.15;
        webServerSetSensorValue(0, tempKelvin);
        if (nemokPrefs.get(NemokPreferences::KEY).length() > 0) {
            sigK.sendDelta(nemokPrefs.get(NemokPreferences::KEY), tempKelvin);
        }
    } else {
        webServerSetSensorValue(0, NAN);
    }
}
