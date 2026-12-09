#pragma once
#include "Arduino.h"
#include "WiFi.h"
class HTTPClient { public: bool begin(const String &) { return false; } bool begin(WiFiClient &, const String &) { return false; } int GET() { return -1; } int POST(const String &) { return -1; } String getString() { return String(); } void end() {} void addHeader(const String &, const String &) {} int getSize() { return 0; } WiFiClient *getStreamPtr() { return nullptr; } void setTimeout(uint16_t) {} void setFollowRedirects(int) {} };
#define HTTP_CODE_OK 200
#define HTTPC_STRICT_FOLLOW_REDIRECTS 1
