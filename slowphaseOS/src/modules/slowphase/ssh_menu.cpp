#include "ssh_menu.h"

#include "ssh_hosts.h"
#include "ssh_session.h"
#include "slowphase_ui.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "modules/others/qrcode_menu.h"
#include <LittleFS.h>
#include <SD.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <globals.h>
#include <libssh/libssh.h>

namespace {
constexpr const char *KEY_DIR = "/slowphase/ssh";
constexpr const char *PRIVATE_KEY = "/slowphase/ssh/id_ed25519";
constexpr const char *PUBLIC_KEY = "/slowphase/ssh/id_ed25519.pub";
constexpr const char *KEY_ENCRYPTED_FLAG = "/slowphase/ssh/key_encrypted";
constexpr const char *KNOWN_HOSTS = "/slowphase/ssh/known_hosts";
constexpr const char *SD_PUBLIC_KEY = "/slowphase/id_ed25519.pub";

bool cancelled(const String &s) { return s == "\x1B"; }

constexpr const char *TITLE = "TERMINAL";

bool confirm(const String &question, const String &yesLabel) {
    const bool danger = yesLabel == "Delete" || yesLabel == "Forget" || yesLabel == "Replace key";
    return spui::confirm(TITLE, std::string(question.c_str()), yesLabel.c_str(), danger);
}

bool deviceKeyExists() { return LittleFS.exists(PRIVATE_KEY) && LittleFS.exists(PUBLIC_KEY); }

String readPublicKey() {
    File f = LittleFS.open(PUBLIC_KEY, "r");
    if (!f) return "";
    String key = f.readStringUntil('\n');
    f.close();
    key.trim();
    return key;
}

// ---- Device key generation runs in its own task: key export can use a lot of stack.
struct KeyJob {
    String passphrase;
    volatile bool done = false;
    volatile bool ok = false;
};

void keyWorker(void *arg) {
    KeyJob &job = *static_cast<KeyJob *>(arg);
    ssh_key key = nullptr;
    char *b64 = nullptr;
    if (ssh_pki_generate(SSH_KEYTYPE_ED25519, 0, &key) == SSH_OK) {
        const char *pass = job.passphrase.isEmpty() ? nullptr : job.passphrase.c_str();
        if (ssh_pki_export_privkey_file(key, pass, nullptr, nullptr, SSH_PRIVATE_KEY_VFS) == SSH_OK &&
            ssh_pki_export_pubkey_base64(key, &b64) == SSH_OK) {
            File f = LittleFS.open(PUBLIC_KEY, "w");
            if (f) {
                f.print("ssh-ed25519 ");
                f.print(b64);
                f.print(" slowphaseOS\n");
                f.close();
                job.ok = true;
            }
        }
    }
    if (b64) ssh_string_free_char(b64);
    if (key) ssh_key_free(key);
    job.done = true;
    vTaskDelete(nullptr);
}

void savePublicKeyToSd() {
    const String pub = readPublicKey();
    if (pub.isEmpty()) { displayError("No device key", true); return; }
    if (!setupSdCard()) { displayError("SD card not available", true); return; }
    if (!SD.exists("/slowphase")) SD.mkdir("/slowphase");
    File f = SD.open(SD_PUBLIC_KEY, FILE_WRITE);
    if (!f) { displayError("Could not write to SD", true); return; }
    f.print(pub);
    f.print('\n');
    f.close();
    displaySuccess("Saved SD /slowphase/id_ed25519.pub", true);
}

void createDeviceKey() {
    if (deviceKeyExists() && !confirm("Replace device key? Hosts using it stop working", "Replace key")) return;
    String pass = keyboard("", 64, "Key passphrase (blank = none)", true);
    if (cancelled(pass)) return;
    if (!LittleFS.exists("/slowphase")) LittleFS.mkdir("/slowphase");
    if (!LittleFS.exists(KEY_DIR)) LittleFS.mkdir(KEY_DIR);
    static bool libsshReady = false;
    if (!libsshReady) { ssh_init(); libsshReady = true; }

    KeyJob *job = new KeyJob();
    job->passphrase = pass;
    for (size_t i = 0; i < pass.length(); ++i) pass.setCharAt(i, '\0');
    displayInfo("Creating device key...", false);
    if (xTaskCreate(keyWorker, "slowKey", 16 * 1024, job, 1, nullptr) != pdPASS) {
        delete job;
        displayError("Not enough memory to create key", true);
        return;
    }
    while (!job->done) vTaskDelay(pdMS_TO_TICKS(50));
    const bool ok = job->ok;
    const bool encrypted = !job->passphrase.isEmpty();
    for (size_t i = 0; i < job->passphrase.length(); ++i) job->passphrase.setCharAt(i, '\0');
    delete job;
    if (!ok) { displayError("Key creation failed", true); return; }
    if (encrypted) { File f = LittleFS.open(KEY_ENCRYPTED_FLAG, "w"); if (f) f.close(); }
    else if (LittleFS.exists(KEY_ENCRYPTED_FLAG)) LittleFS.remove(KEY_ENCRYPTED_FLAG);
    displaySuccess("Device key created", true);
}

void showPublicKey() {
    const String pub = readPublicKey();
    if (pub.isEmpty()) { displayError("No device key yet", true); return; }
    spui::frame(TITLE);
    spui::status("PUBLIC KEY");
    spui::text(8, 18, "Device public key (safe to share)", spui::secondary(), spui::bg());
    for (int i = 0, y = 32; i < (int)pub.length() && y < 118; i += 38, y += 10)
        spui::text(4, y, pub.substring(i, i + 38).c_str(), spui::TEXT, spui::bg());
    spui::footer("OK QR code  ` back");
    while (!returnToMenu) {
        const spui::Act a = spui::listAction(spui::readKeys());
        if (a == spui::Act::Select) { qrcode_display(pub); break; }
        if (a == spui::Act::Back) break;
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

void deviceKeyMenu() {
    int sel = 0;
    while (true) {
        const bool exists = deviceKeyExists();
        std::vector<spui::MenuItem> items;
        if (exists) {
            items.push_back({"Show public key", "", 1});
            items.push_back({"Save key to SD", "", 2});
            items.push_back({"Replace key", "", 0});
            items.push_back({"Delete key", "", 3, spui::ERROR});
        } else {
            items.push_back({"Create device key", "", 0});
        }
        items.push_back({"Back", "", -1});
        spui::MenuSpec spec;
        spec.title = TITLE;
        spec.status = exists ? "device key: ed25519" : "device key: none";
        const int choice = spui::menu(spec, items, sel);
        if (choice < 0) return;
        if (choice == 0) createDeviceKey();
        else if (choice == 1) showPublicKey();
        else if (choice == 2) savePublicKeyToSd();
        else if (choice == 3 && confirm("Delete device key?", "Delete")) {
            LittleFS.remove(PRIVATE_KEY);
            LittleFS.remove(PUBLIC_KEY);
            LittleFS.remove(KEY_ENCRYPTED_FLAG);
            displaySuccess("Device key deleted", true);
        }
    }
}

bool editHost(SshHost &h, bool isNew) {
    String v = keyboard(h.name, 24, "Name");
    if (cancelled(v)) return false;
    h.name = sshCleanField(v);
    v = keyboard(h.host, 64, "Host (IP or name)");
    if (cancelled(v)) return false;
    h.host = sshCleanField(v);
    v = num_keyboard(String(h.port), 5, "Port");
    if (cancelled(v)) return false;
    const long port = v.toInt();
    h.port = (port > 0 && port <= 65535) ? static_cast<uint16_t>(port) : 22;
    v = keyboard(h.user, 32, "User");
    if (cancelled(v)) return false;
    h.user = sshCleanField(v);
    for (size_t i = 0; i < SSH_QUICK_COMMANDS; ++i) {
        v = keyboard(h.commands[i], 76, "Quick command " + String(i + 1) + " (blank = none)");
        if (cancelled(v)) break; // keep the rest unchanged
        h.commands[i] = sshCleanField(v);
    }
    if (h.name.isEmpty() || h.host.isEmpty() || h.user.isEmpty()) {
        displayError("Name, host and user are required", true);
        return false;
    }
    (void)isNew;
    return true;
}

// Builds a target, asking for the password or key passphrase as needed.
bool prepareTarget(const SshHost &h, SshTarget &t, bool forcePassword) {
    t.title = h.name;
    t.host = h.host;
    t.port = h.port;
    t.user = h.user;
    t.useKey = h.useKey && !forcePassword && deviceKeyExists();
    if (t.useKey) {
        if (LittleFS.exists(KEY_ENCRYPTED_FLAG)) {
            String p = keyboard("", 64, "Device key passphrase", true);
            if (cancelled(p)) return false;
            t.passphrase = p;
        }
    } else {
        String p = keyboard("", 76, "Password for " + h.user + "@" + h.host, true);
        if (cancelled(p)) return false;
        t.password = p;
    }
    return true;
}

void connectHost(const SshHost &h, const String &command) {
    SshTarget t;
    if (!prepareTarget(h, t, false)) return;
    t.initialCmd = command;
    slowphaseSshRun(t);
}

void installKeyOnHost(std::vector<SshHost> &hosts, size_t index) {
    const String pub = readPublicKey();
    if (pub.isEmpty()) { displayError("Create a device key first", true); return; }
    SshTarget t;
    if (!prepareTarget(hosts[index], t, true)) return;
    t.initialCmd = "umask 077; mkdir -p ~/.ssh && (grep -qxF '" + pub + "' ~/.ssh/authorized_keys 2>/dev/null || echo '" +
                   pub + "' >> ~/.ssh/authorized_keys) && echo 'slowphaseOS key installed. Fn+Esc to finish.'";
    if (slowphaseSshRun(t) == SshResult::Failed) return;
    if (confirm("Did it say 'key installed'? Use key login now?", "Use key login")) {
        hosts[index].useKey = true;
        sshHostsSave(hosts);
        displaySuccess("Key login on for " + hosts[index].name, true);
    }
}

void hostMenu(std::vector<SshHost> &hosts, size_t index) {
    int sel = 0; // kept while this host's menu is open
    while (index < hosts.size()) {
        SshHost &h = hosts[index];
        const bool keyExists = deviceKeyExists();
        std::vector<spui::MenuItem> items;
        items.push_back({"Connect", ">", 0});
        for (size_t i = 0; i < SSH_QUICK_COMMANDS; ++i) {
            if (h.commands[i].isEmpty()) continue;
            items.push_back({std::string("Run: ") + h.commands[i].c_str(), "", 10 + static_cast<int>(i)});
        }
        if (keyExists && !h.useKey) items.push_back({"Install device key", "", 1});
        if (keyExists) items.push_back({h.useKey ? "Login: device key" : "Login: password", "", 2});
        items.push_back({"Edit", "", 3});
        items.push_back({"Delete", "", 4, spui::ERROR});
        items.push_back({"Back", "", -1});
        const String where = h.user + "@" + h.host + ":" + String(h.port);
        char title[24];
        if (where.length() <= 22) snprintf(title, sizeof(title), "%s", where.c_str());
        else snprintf(title, sizeof(title), "%.20s..", where.c_str());
        spui::MenuSpec spec;
        spec.title = TITLE;
        spec.status = title;
        const int choice = spui::menu(spec, items, sel);

        if (choice < 0) return;
        if (choice == 0) connectHost(h, "");
        else if (choice >= 10) connectHost(h, h.commands[choice - 10]);
        else if (choice == 1) installKeyOnHost(hosts, index);
        else if (choice == 2) { h.useKey = !h.useKey; sshHostsSave(hosts); }
        else if (choice == 3) {
            SshHost copy = h;
            if (editHost(copy, false)) { h = copy; sshHostsSave(hosts); }
        } else if (choice == 4 && confirm("Delete " + h.name + "?", "Delete")) {
            hosts.erase(hosts.begin() + index);
            sshHostsSave(hosts);
            return;
        }
    }
}
} // namespace

void slowphaseSshMenu() {
    int idx = 0;
    while (true) {
        std::vector<SshHost> hosts = sshHostsLoad();
        std::vector<spui::MenuItem> items;
        for (size_t i = 0; i < hosts.size(); ++i) {
            const String &hh = hosts[i].host;
            std::string right = hh.length() <= 15 ? hh.c_str() : (std::string(hh.substring(0, 13).c_str()) + "..");
            items.push_back({hosts[i].name.c_str(), right, static_cast<int>(i)});
        }
        items.push_back({"+ New host", "", 100, spui::primary()});
        items.push_back({"Quick connect", "", 101});
        items.push_back({"Device key", "", 102});
        items.push_back({"Forget host keys", "", 103});
        items.push_back({"Main Menu", "", -1});
        spui::MenuSpec spec;
        spec.title = TITLE;
        spec.status = deviceKeyExists() ? "key: ed25519" : "key: none";
        const int choice = spui::menu(spec, items, idx);
        if (choice < 0) break;
        if (choice < 100) hostMenu(hosts, static_cast<size_t>(choice));
        else if (choice == 100) {
            if (hosts.size() >= SSH_MAX_HOSTS) { displayError("Host list is full (12)", true); continue; }
            SshHost h;
            if (editHost(h, true)) { hosts.push_back(h); sshHostsSave(hosts); }
        } else if (choice == 101) slowphaseSshConnectTo("");
        else if (choice == 102) deviceKeyMenu();
        else if (choice == 103 && confirm("Forget all saved host keys?", "Forget")) {
            LittleFS.remove(KNOWN_HOSTS);
            displaySuccess("Host keys forgotten", true);
        }
    }
    returnToMenu = true;
}

void slowphaseSshConnectTo(String host) {
    SshHost h;
    h.name = "SSH";
    String v = keyboard(host, 64, "Host (IP or name)");
    if (cancelled(v) || v.isEmpty()) return;
    h.host = sshCleanField(v);
    v = num_keyboard("22", 5, "Port");
    if (cancelled(v)) return;
    const long port = v.toInt();
    h.port = (port > 0 && port <= 65535) ? static_cast<uint16_t>(port) : 22;
    v = keyboard("", 32, "User");
    if (cancelled(v) || v.isEmpty()) return;
    h.user = sshCleanField(v);
    h.name = h.user + "@" + h.host;
    connectHost(h, "");
}
