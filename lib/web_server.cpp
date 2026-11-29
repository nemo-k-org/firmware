// Configuration web server (port 80) with mDNS advertisement.
// Included from src/nemo-k.cpp.
//
// Coexistence with EspSigK:
// * EspSigK runs its own web server on port 8080 with a global named `server`,
//   so do not reuse that name here.
// * There is only one mDNS responder (the global `MDNS` from ESP8266mDNS).
//   EspSigK calls MDNS.begin(hostname) and adds an http/tcp service for port
//   8080. We reuse that responder instead of starting a second one, and give
//   our service a distinct instance name, because the responder refuses a
//   second service with the same name, service and protocol.
// * EspSigK never calls MDNS.update(), which the responder needs in order to
//   finish probing and start answering. webServerHandle() calls it for both.

#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>

#define NEMOK_WEB_SERVER_PORT 80
#define NEMOK_WEB_SERVER_ADMIN_USER "admin"
#define NEMOK_WEB_SERVER_REALM "Nemo-K"
#define NEMOK_WEB_SERVER_MAX_VALUE_LENGTH 64
#define NEMOK_WEB_SERVER_MAX_SENSOR_VALUES 8
#define NEMOK_WEB_SERVER_DEFAULT_DECIMALS 2
#define NEMOK_WEB_SERVER_RESTART_DELAY_MS 1000

ESP8266WebServer nemokWebServer(NEMOK_WEB_SERVER_PORT);

// ---------------------------------------------------------------------------
// Sensor values shown on the index page
//
// Usage in a sensor:
//
//   const char* const sensorLegends[] = { "Temperature (C)", "Resistance (ohm)" };
//   const uint8_t sensorDecimals[] = { 1, 0 };              // optional
//
//   void sensorSetup() {
//       webServerSetupSensorValues(sensorLegends, 2, sensorDecimals);
//   }
//
//   void sensorLoop() {
//       float values[] = { tempCelsius, resistance };
//       webServerSetSensorValues(values);
//   }
//
// The legend and decimals arrays are not copied, only pointed to, so they must
// stay valid (use global const arrays). Values are copied into a fixed array.
// Values that have not been set yet are NAN and shown as "-".
// ---------------------------------------------------------------------------

const char* const* webServerSensorLegends = nullptr;
const uint8_t* webServerSensorDecimals = nullptr;
uint8_t webServerSensorValueCount = 0;
float webServerSensorValues[NEMOK_WEB_SERVER_MAX_SENSOR_VALUES];
unsigned long webServerSensorValuesUpdated = 0;  // millis() of last update, 0 = never

void webServerSetupSensorValues(const char* const* legends, uint8_t count, const uint8_t* decimals = nullptr) {
    if (count > NEMOK_WEB_SERVER_MAX_SENSOR_VALUES) {
        nemokPrint("webServerSetupSensorValues: too many values, extra values ignored");
        count = NEMOK_WEB_SERVER_MAX_SENSOR_VALUES;
    }

    webServerSensorLegends = legends;
    webServerSensorDecimals = decimals;
    webServerSensorValueCount = count;

    for (uint8_t n = 0; n < NEMOK_WEB_SERVER_MAX_SENSOR_VALUES; n++) {
        webServerSensorValues[n] = NAN;
    }
}

void webServerSetSensorValues(const float* values) {
    for (uint8_t n = 0; n < webServerSensorValueCount; n++) {
        webServerSensorValues[n] = values[n];
    }
    webServerSensorValuesUpdated = millis();
}

void webServerSetSensorValue(uint8_t index, float value) {
    if (index >= webServerSensorValueCount) return;

    webServerSensorValues[index] = value;
    webServerSensorValuesUpdated = millis();
}

// Restart is done from webServerHandle() after the response has been sent
unsigned long webServerRestartAt = 0;  // millis(), 0 = no restart requested

bool webServerAuthenticate() {
    if (nemokPrefs.get(NemokPreferences::ADMPASS).length() == 0) {
        return true;
    }

    if (nemokWebServer.authenticate(NEMOK_WEB_SERVER_ADMIN_USER, nemokPrefs.get(NemokPreferences::ADMPASS).c_str())) {
        return true;
    }

    nemokWebServer.requestAuthentication(BASIC_AUTH, NEMOK_WEB_SERVER_REALM);
    return false;
}

String webServerHtmlEscape(const String& value) {
    String escaped;
    escaped.reserve(value.length());
    for (unsigned int n = 0; n < value.length(); n++) {
        char c = value[n];
        switch (c) {
            case '&': escaped += F("&amp;"); break;
            case '<': escaped += F("&lt;"); break;
            case '>': escaped += F("&gt;"); break;
            case '"': escaped += F("&quot;"); break;
            case '\'': escaped += F("&#39;"); break;
            default: escaped += c;
        }
    }
    return escaped;
}

bool webServerIsInteger(const String& value) {
    unsigned int start = (value.length() > 0 && value[0] == '-') ? 1 : 0;
    unsigned int digits = value.length() - start;
    if (digits < 1 || digits > 9) return false;
    for (unsigned int n = start; n < value.length(); n++) {
        if (!isDigit(value[n])) return false;
    }
    return true;
}

void webServerAppendField(String& page, const char* name, const String& value, const char* inputType) {
    page += F("<p><label>");
    page += name;
    page += F("<br><input type=\"");
    page += inputType;
    page += F("\" name=\"");
    page += name;
    page += F("\" value=\"");
    page += webServerHtmlEscape(value);
    page += F("\"></label></p>");
}

void webServerAppendPageHeader(String& page) {
    page += F("<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
              "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
              "<title>Nemo-K: ");
    page += webServerHtmlEscape(nemokPrefs.get(NemokPreferences::HOSTNAME));
    page += ("</title></head><body><h1>");
    page += webServerHtmlEscape(nemokPrefs.get(NemokPreferences::HOSTNAME));
    page += F("</h1>");
}

void webServerHandleIndex() {
    String page;
    page.reserve(1024);

    webServerAppendPageHeader(page);

    if (webServerSensorValueCount > 0) {
        page += F("<table>");
        for (uint8_t n = 0; n < webServerSensorValueCount; n++) {
            page += F("<tr><td>");
            page += webServerHtmlEscape(webServerSensorLegends[n]);
            page += F("</td><td>");
            if (isnan(webServerSensorValues[n])) {
                page += '-';
            }
            else {
                uint8_t decimals = webServerSensorDecimals ? webServerSensorDecimals[n] : NEMOK_WEB_SERVER_DEFAULT_DECIMALS;
                page += String(webServerSensorValues[n], decimals);
            }
            page += F("</td></tr>");
        }
        page += F("</table><p>");

        if (webServerSensorValuesUpdated == 0) {
            page += F("No measurements yet.");
        }
        else {
            page += F("Updated ");
            page += (millis() - webServerSensorValuesUpdated) / 1000;
            page += F(" s ago.");
        }
        page += F("</p>");
    }

    page += F("<ul><li><a href=\"/\">Reload</a></li>");
    page += F("<li><a href=\"/admin\">Change settings</a></li>");
    page += F("<li><a href=\"/restart\">Restart sensor</a></ul></body></html>");

    nemokWebServer.send(200, "text/html", page);
}

void webServerHandleRestart() {
    String page;
    page.reserve(512);

    page += F("<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
              "<meta http-equiv=\"refresh\" content=\"15;url=/\">"
              "<title>Nemo-K</title></head><body>"
              "<p>Restarting. This page returns to the front page in 15 seconds.</p>"
              "</body></html>");

    nemokWebServer.send(200, "text/html", page);
    webServerRestartAt = millis() + NEMOK_WEB_SERVER_RESTART_DELAY_MS;
}

void webServerSendForm(const String& message) {
    String page;
    page.reserve(2048);

    webServerAppendPageHeader(page);

    if (message.length() > 0) {
        page += F("<p><b>");
        page += message;
        page += F("</b></p>");
    }

    page += F("<form method=\"post\" action=\"/admin\">");

    for (int n = 0; n < NemokPreferences::STRING_KEY_COUNT; n++) {
        NemokPreferences::StringKey key = static_cast<NemokPreferences::StringKey>(n);
        if (!nemokPrefs.isDefined(key)) continue;

        webServerAppendField(page, NemokPreferences::keyName(key), nemokPrefs.get(key), "text");
    }

    for (int n = 0; n < NemokPreferences::INT_KEY_COUNT; n++) {
        NemokPreferences::IntKey key = static_cast<NemokPreferences::IntKey>(n);
        if (!nemokPrefs.isDefined(key)) continue;

        webServerAppendField(page, NemokPreferences::keyName(key), String(nemokPrefs.get(key)), "number");
    }

    page += F("<p><input type=\"submit\" value=\"Save\"></p></form>"
              "<p>Restart the sensor to take the new values into use.</p>"
              "<p><a href=\"/\">Back</a></p>"
              "</body></html>");

    nemokWebServer.send(200, "text/html", page);
}

void webServerHandleAdmin() {
    if (!webServerAuthenticate()) return;

    webServerSendForm("");
}

void webServerHandleSave() {
    if (!webServerAuthenticate()) return;

    bool writeFailed = false;
    bool tooLongValues = false;

    String invalidFields;

    for (int n = 0; n < NemokPreferences::STRING_KEY_COUNT; n++) {
        NemokPreferences::StringKey key = static_cast<NemokPreferences::StringKey>(n);
        const char* name = NemokPreferences::keyName(key);
        if (!nemokPrefs.isDefined(key) || !nemokWebServer.hasArg(name)) continue;

        String value = nemokWebServer.arg(name);
        if (value.length() > NEMOK_WEB_SERVER_MAX_VALUE_LENGTH) {
            tooLongValues = true;
            continue;
        }

        if (value != nemokPrefs.get(key)) {
            if (!nemokPrefs.set(key, value)) writeFailed = true;
        }
    }

    for (int n = 0; n < NemokPreferences::INT_KEY_COUNT; n++) {
        NemokPreferences::IntKey key = static_cast<NemokPreferences::IntKey>(n);
        const char* name = NemokPreferences::keyName(key);
        if (!nemokPrefs.isDefined(key) || !nemokWebServer.hasArg(name)) continue;

        String value = nemokWebServer.arg(name);
        value.trim();
        if (!webServerIsInteger(value)) {
            if (invalidFields.length() > 0) invalidFields += F(", ");
            invalidFields += name;
            continue;
        }

        int32_t intValue = value.toInt();
        if (intValue != nemokPrefs.get(key)) {
            if (!nemokPrefs.set(key, intValue)) writeFailed = true;
        }
    }

    String message;
    if (tooLongValues) {
        message += F("Error: some values were too long. These values were not saved. ");
    }

    if (writeFailed) {
        message += F("Error: some values could not be written. ");
    }
    else if (invalidFields.length() > 0) {
        message += F("Saved, except these fields which are not valid integers: ");
        message += invalidFields;
    }
    else {
        message += F("Saved.");
    }

    webServerSendForm(message);
}

void webServerHandleNotFound() {
    nemokWebServer.send(404, "text/plain", "404: Not found");
}

void webServerSetupMdns() {
    if (!MDNS.isRunning()) {
        if (!MDNS.begin(nemokPrefs.get(NemokPreferences::HOSTNAME).c_str())) {
            nemokPrint("Error starting mDNS responder");
            return;
        }
    }

    String instanceName = nemokPrefs.get(NemokPreferences::HOSTNAME) + "-config";
    if (MDNS.addService(instanceName.c_str(), "http", "tcp", NEMOK_WEB_SERVER_PORT)) {
        nemokPrint("mDNS: web server advertised as http://" + nemokPrefs.get(NemokPreferences::HOSTNAME) + ".local/");
    }
    else {
        nemokPrint("Error adding mDNS service for the web server");
    }
}

void webServerSetup() {
    nemokWebServer.on("/", HTTP_GET, webServerHandleIndex);
    nemokWebServer.on("/admin", HTTP_GET, webServerHandleAdmin);
    nemokWebServer.on("/admin", HTTP_POST, webServerHandleSave);
    nemokWebServer.on("/restart", HTTP_GET, webServerHandleRestart);
    nemokWebServer.onNotFound(webServerHandleNotFound);
    nemokWebServer.begin();
    nemokPrint("Web server started on port 80");

    webServerSetupMdns();
}

void webServerHandle() {
    nemokWebServer.handleClient();
    MDNS.update();

    if (webServerRestartAt != 0 && (long)(millis() - webServerRestartAt) >= 0) {
        nemokPrint("Restart requested from web server");
        ESP.restart();
    }
}
