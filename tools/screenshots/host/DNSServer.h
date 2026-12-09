#pragma once
#include "Arduino.h"
#include "IPAddress.h"
class DNSServer { public: bool start(uint16_t, const String &, const IPAddress &) { return true; } void stop() {} void processNextRequest() {} void setErrorReplyCode(int) {} void setTTL(uint32_t) {} };
