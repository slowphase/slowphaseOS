#pragma once

#include <Arduino.h>

// slowphaseOS SSH: saved hosts, quick commands, device key and host-key management.
void slowphaseSshMenu();
// Connect to an address found elsewhere (e.g. WiFi > Scan Hosts > SSH Connect).
void slowphaseSshConnectTo(String host);
