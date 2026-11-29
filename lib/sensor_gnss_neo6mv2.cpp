#include <TinyGPSPlus.h>

TinyGPSPlus gps;

String _neo6mv2_satellites;
String _neo6mv2_altitude;
String _neo6mv2_differentialAge;
String _neo6mv2_position;
String _neo6mv2_speedOverGround;
String _neo6mv2_horizontalDilution;
String _neo6mv2_headingTrue;

const int _neo6mv2_locationJsonBufferSize = 1024;
char _neo6mv2_locationJsonBuffer[_neo6mv2_locationJsonBufferSize];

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

    String vesselPrefix = "";
    if (nemokPrefs.get(NemokPreferences::KEY).length() > 0) {
        vesselPrefix = "vessels." + nemokPrefs.get(NemokPreferences::KEY) + ".";
    }

    _neo6mv2_satellites = vesselPrefix + "navigation.gnss.satellites";
    _neo6mv2_altitude = vesselPrefix + "navigation.gnss.antennaAltitude";
    _neo6mv2_differentialAge = vesselPrefix + "navigation.gnss.differentialAge";
    _neo6mv2_position = vesselPrefix + "navigation.position";
    _neo6mv2_speedOverGround = vesselPrefix + "navigation.speedOverGround";
    _neo6mv2_horizontalDilution = vesselPrefix + "navigation.gnss.horizontalDilution";
    _neo6mv2_headingTrue = vesselPrefix + "navigation.headingTrue";

    webServerSetupSensorValues(sensorLegends, NEO6MV2_WEB_VALUE_COUNT, sensorDecimals);
}

void sensorLoop()
{
    while (Serial.available() > 0) {
        if (gps.encode(Serial.read())) {
            if (gps.satellites.isValid()) {
                sigK.addDeltaValue(_neo6mv2_satellites, static_cast<int>(gps.satellites.value()));
            }

            if (gps.location.isValid()) {
                uint32_t ageInSeconds = gps.location.age() / 1000;
                sigK.addDeltaValue(_neo6mv2_differentialAge, static_cast<int>(ageInSeconds));

                if (gps.altitude.isValid()) {
                    sigK.addDeltaValue(_neo6mv2_altitude, gps.altitude.meters());

                    snprintf(_neo6mv2_locationJsonBuffer, _neo6mv2_locationJsonBufferSize,
                        "{\"longitude\":%.12f,\"latitude\":%.12f,\"altitude\":%.1f}",
                        gps.location.lng(), gps.location.lat(), gps.altitude.meters()
                    );
                } else {
                    snprintf(_neo6mv2_locationJsonBuffer, _neo6mv2_locationJsonBufferSize,
                        "{\"latitude\":%.12f,\"longitude\":%.12f}",
                        gps.location.lat(), gps.location.lng()
                    );
                }
                sigK.addDeltaValue(_neo6mv2_position, static_cast<const char *>(_neo6mv2_locationJsonBuffer), true);
            }

            if (gps.speed.isValid()) {
                sigK.addDeltaValue(_neo6mv2_speedOverGround, gps.speed.mps());
            }

            if (gps.hdop.isValid()) {
                sigK.addDeltaValue(_neo6mv2_horizontalDilution, gps.hdop.hdop());
            }

            if (gps.course.isValid()) {
                double courseInRadians = gps.course.deg() * DEG_TO_RAD;
                sigK.addDeltaValue(_neo6mv2_headingTrue, courseInRadians);
            }

            sigK.sendDelta();

            _neo6mv2_updateWebServerValues();
        }
    }
}
