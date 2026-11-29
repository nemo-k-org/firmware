#include <Arduino.h>
#include <WiFiUdp.h>
#include <TinyGPSPlus.h>

TinyGPSPlus gps;

#define NEO6MV2_UDP_PORT 3000

WiFiUDP Udp;

char _neo6mv2udp_inputBuffer[512];
unsigned int _neo6mv2udp_inputBufferIndex;

enum {
    NEO6MV2_WEB_LATITUDE,
    NEO6MV2_WEB_LONGITUDE,
    NEO6MV2_WEB_SPEED,
    NEO6MV2_WEB_HEADING,
    NEO6MV2_WEB_ALTITUDE,
    NEO6MV2_WEB_SATELLITES,
    NEO6MV2_WEB_HDOP,
    NEO6MV2_WEB_FIX_AGE,
    NEO6MV2_WEB_VALUE_COUNT
};

const char* const sensorLegends[NEO6MV2_WEB_VALUE_COUNT] = {
    "Latitude (deg)",
    "Longitude (deg)",
    "Speed over ground (m/s)",
    "Heading true (rad)",
    "Antenna altitude (m)",
    "Satellites",
    "Horizontal dilution",
    "Position age (s)",
};

// float has ~7 significant digits, so 5 decimals (~1 m) is the useful limit for coordinates
const uint8_t sensorDecimals[NEO6MV2_WEB_VALUE_COUNT] = { 5, 5, 2, 3, 0, 0, 1, 0 };

void _neo6mv2_updateWebServerValues()
{
    float values[NEO6MV2_WEB_VALUE_COUNT];

    values[NEO6MV2_WEB_LATITUDE] = gps.location.isValid() ? gps.location.lat() : NAN;
    values[NEO6MV2_WEB_LONGITUDE] = gps.location.isValid() ? gps.location.lng() : NAN;
    values[NEO6MV2_WEB_SPEED] = gps.speed.isValid() ? gps.speed.mps() : NAN;
    values[NEO6MV2_WEB_HEADING] = gps.course.isValid() ? gps.course.deg() * DEG_TO_RAD : NAN;
    values[NEO6MV2_WEB_ALTITUDE] = gps.altitude.isValid() ? gps.altitude.meters() : NAN;
    values[NEO6MV2_WEB_SATELLITES] = gps.satellites.isValid() ? gps.satellites.value() : NAN;
    values[NEO6MV2_WEB_HDOP] = gps.hdop.isValid() ? gps.hdop.hdop() : NAN;
    values[NEO6MV2_WEB_FIX_AGE] = gps.location.isValid() ? gps.location.age() / 1000 : NAN;

    webServerSetSensorValues(values);
}

void sensorSetup()
{
    Serial.begin(9600);

    if (! wifi_initialise()) {
        Serial.println("Could not initialise WiFi, restarting...");
        ESP.restart();
    }

    Udp.begin(NEO6MV2_UDP_PORT);

    webServerSetupSensorValues(sensorLegends, NEO6MV2_WEB_VALUE_COUNT, sensorDecimals);
}

void sensorLoop()
{
    while (Serial.available() > 0) {
        char c = Serial.read();

        if (c == '\n') {
            _neo6mv2udp_inputBuffer[_neo6mv2udp_inputBufferIndex] = '\n';
            _neo6mv2udp_inputBuffer[_neo6mv2udp_inputBufferIndex + 1] = '\0';
            Udp.beginPacket(nemokPrefs.get(NemokPreferences::SRVHOST).c_str(), nemokPrefs.get(NemokPreferences::SRVPORT));
            Udp.write(_neo6mv2udp_inputBuffer);
            Udp.endPacket();
            _neo6mv2udp_inputBufferIndex = 0;
        } else {
            if (_neo6mv2udp_inputBufferIndex < sizeof(_neo6mv2udp_inputBuffer) - 2) {
                _neo6mv2udp_inputBuffer[_neo6mv2udp_inputBufferIndex++] = c;
            }
        }

        if (gps.encode(c)) {
            _neo6mv2_updateWebServerValues();
        }
    }
}
