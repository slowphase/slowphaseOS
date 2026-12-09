#pragma once
#include "Arduino.h"
#include "FS.h"
#include "AsyncTCP.h"
#include <functional>
enum WebRequestMethod { HTTP_GET = 1, HTTP_POST = 2, HTTP_DELETE = 4, HTTP_PUT = 8, HTTP_PATCH = 16, HTTP_HEAD = 32, HTTP_OPTIONS = 64, HTTP_ANY = 127 };
typedef int WebRequestMethodComposite;
class AsyncWebParameter { public: const String &name() const { static String s; return s; } const String &value() const { static String s; return s; } bool isPost() const { return false; } bool isFile() const { return false; } size_t size() const { return 0; } };
typedef AsyncWebParameter AsyncWebHeader;
class AsyncWebServerResponse { public: void addHeader(const String &, const String &, bool = true) {} void setCode(int) {} };
class AsyncResponseStream : public AsyncWebServerResponse, public Print { public: size_t write(uint8_t) override { return 1; } };
class AsyncWebServerRequest { public:
    AsyncClient *client() { return nullptr; } bool hasParam(const String &, bool = false, bool = false) const { return false; } const AsyncWebParameter *getParam(const String &, bool = false, bool = false) const { return nullptr; } const AsyncWebParameter *getParam(size_t) const { return nullptr; } size_t params() const { return 0; }
    bool hasArg(const char *) const { return false; } const String &arg(const char *) const { static String s; return s; } const String &arg(const String &) const { static String s; return s; } const String &arg(size_t) const { static String s; return s; } size_t args() const { return 0; } const String &argName(size_t) const { static String s; return s; }
    void send(int, const String & = String(), const String & = String()) {} void send(int, const char *, const uint8_t *, size_t) {} void send(AsyncWebServerResponse *) {} void send(FS &, const String &, const String & = String(), bool = false) {}
    AsyncWebServerResponse *beginResponse(int, const String & = String(), const String & = String()) { return nullptr; } AsyncWebServerResponse *beginResponse(int, const String &, const uint8_t *, size_t) { return nullptr; } AsyncWebServerResponse *beginResponse(FS &, const String &, const String & = String(), bool = false) { return nullptr; }
    AsyncResponseStream *beginResponseStream(const String &, size_t = 1460) { return nullptr; } bool authenticate(const char *, const char *, const char * = nullptr, bool = false) { return true; } void requestAuthentication(const char * = nullptr, bool = true) {}
    const String &url() const { static String s; return s; } WebRequestMethodComposite method() const { return HTTP_GET; } bool hasHeader(const char *) const { return false; } const AsyncWebHeader *getHeader(const char *) const { return nullptr; } void redirect(const String &) {} long contentLength() const { return 0; } void *_tempObject = nullptr; void onDisconnect(std::function<void()>) {} };
typedef std::function<void(AsyncWebServerRequest *)> ArRequestHandlerFunction;
typedef std::function<void(AsyncWebServerRequest *, const String &, size_t, uint8_t *, size_t, bool)> ArUploadHandlerFunction;
typedef std::function<void(AsyncWebServerRequest *, uint8_t *, size_t, size_t, size_t)> ArBodyHandlerFunction;
class AsyncWebHandler { public: virtual ~AsyncWebHandler() {} AsyncWebHandler &setFilter(std::function<bool(AsyncWebServerRequest *)>) { return *this; } AsyncWebHandler &setAuthentication(const char *, const char *) { return *this; } };
class AsyncCallbackWebHandler : public AsyncWebHandler {};
class AsyncStaticWebHandler : public AsyncWebHandler { public: AsyncStaticWebHandler &setDefaultFile(const char *) { return *this; } AsyncStaticWebHandler &setCacheControl(const char *) { return *this; } };
class AsyncWebServer { public: AsyncWebServer(uint16_t = 80) {} void begin() {} void end() {} void reset() {}
    AsyncCallbackWebHandler &on(const char *, WebRequestMethodComposite, ArRequestHandlerFunction, ArUploadHandlerFunction = nullptr, ArBodyHandlerFunction = nullptr) { static AsyncCallbackWebHandler h; return h; }
    AsyncCallbackWebHandler &on(const char *, ArRequestHandlerFunction) { static AsyncCallbackWebHandler h; return h; }
    AsyncStaticWebHandler &serveStatic(const char *, FS &, const char *, const char * = nullptr) { static AsyncStaticWebHandler h; return h; }
    void onNotFound(ArRequestHandlerFunction) {} void onFileUpload(ArUploadHandlerFunction) {} void onRequestBody(ArBodyHandlerFunction) {} bool removeHandler(AsyncWebHandler *) { return true; } AsyncWebHandler &addHandler(AsyncWebHandler *h) { return *h; } };
class AsyncEventSource : public AsyncWebHandler { public: AsyncEventSource(const char *) {} void send(const char *, const char * = nullptr, uint32_t = 0, uint32_t = 0) {} size_t count() const { return 0; } };
class AsyncWebSocket : public AsyncWebHandler { public: AsyncWebSocket(const char *) {} void textAll(const String &) {} void cleanupClients(uint16_t = 4) {} size_t count() const { return 0; } };
