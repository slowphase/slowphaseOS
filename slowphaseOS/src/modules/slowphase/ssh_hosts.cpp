#include "ssh_hosts.h"

#include "core/sd_functions.h"
#include <LittleFS.h>

namespace {
constexpr const char *HOSTS_DIR = "/slowphase";
constexpr const char *HOSTS_PATH = "/slowphase/ssh_hosts.txt";

bool parseLine(const String &line, SshHost &out) {
    String fields[4 + 1 + SSH_QUICK_COMMANDS];
    const size_t fieldCount = sizeof(fields) / sizeof(fields[0]);
    size_t n = 0;
    int start = 0;
    while (n < fieldCount) {
        int tab = line.indexOf('\t', start);
        if (tab < 0) {
            fields[n++] = line.substring(start);
            break;
        }
        fields[n++] = line.substring(start, tab);
        start = tab + 1;
    }
    if (n < 5) return false;
    out = SshHost();
    out.name = fields[0];
    out.host = fields[1];
    const long port = fields[2].toInt();
    out.port = (port > 0 && port <= 65535) ? static_cast<uint16_t>(port) : 22;
    out.user = fields[3];
    out.useKey = fields[4] == "k";
    for (size_t i = 0; i < SSH_QUICK_COMMANDS && 5 + i < n; ++i) out.commands[i] = fields[5 + i];
    return !out.name.isEmpty() && !out.host.isEmpty() && !out.user.isEmpty();
}
} // namespace

String sshCleanField(const String &value) {
    String out = value;
    out.replace("\t", " ");
    out.replace("\r", " ");
    out.replace("\n", " ");
    out.trim();
    return out;
}

std::vector<SshHost> sshHostsLoad() {
    std::vector<SshHost> hosts;
    if (!LittleFS.exists(HOSTS_PATH)) return hosts; // no hosts saved yet
    File f = LittleFS.open(HOSTS_PATH, "r");
    if (!f) return hosts;
    while (f.available() && hosts.size() < SSH_MAX_HOSTS) {
        String line = f.readStringUntil('\n');
        line.replace("\r", "");
        SshHost h;
        if (parseLine(line, h)) hosts.push_back(h);
    }
    f.close();
    return hosts;
}

bool sshHostsSave(const std::vector<SshHost> &hosts) {
    if (!LittleFS.exists(HOSTS_DIR)) LittleFS.mkdir(HOSTS_DIR);
    File f = LittleFS.open(HOSTS_PATH, "w");
    if (!f) return false;
    size_t count = 0;
    for (const auto &h : hosts) {
        if (count++ >= SSH_MAX_HOSTS) break;
        f.print(sshCleanField(h.name)); f.print('\t');
        f.print(sshCleanField(h.host)); f.print('\t');
        f.print(String(h.port)); f.print('\t');
        f.print(sshCleanField(h.user)); f.print('\t');
        f.print(h.useKey ? "k" : "p");
        for (size_t i = 0; i < SSH_QUICK_COMMANDS; ++i) {
            f.print('\t');
            f.print(sshCleanField(h.commands[i]));
        }
        f.print('\n');
    }
    f.close();
    return true;
}
