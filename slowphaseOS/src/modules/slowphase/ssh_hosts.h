#pragma once

#include <Arduino.h>
#include <vector>

// Saved SSH hosts for slowphaseOS. Passwords are never stored.
// File: LittleFS /slowphase/ssh_hosts.txt, one host per line, tab-separated:
// name, host, port, user, login (p = password, k = device key), command 1..3.

constexpr size_t SSH_MAX_HOSTS = 12;
constexpr size_t SSH_QUICK_COMMANDS = 3;

struct SshHost {
    String name;
    String host;
    uint16_t port = 22;
    String user;
    bool useKey = false;
    String commands[SSH_QUICK_COMMANDS];
};

// Loads saved hosts (an empty list when none have been saved yet).
std::vector<SshHost> sshHostsLoad();
bool sshHostsSave(const std::vector<SshHost> &hosts);
// Removes tabs/newlines so user text can never break the file format.
String sshCleanField(const String &value);
