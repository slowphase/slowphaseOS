#pragma once
#include "Arduino.h"
class AsyncClient { public: bool connected() { return false; } void close(bool = false) {} };
