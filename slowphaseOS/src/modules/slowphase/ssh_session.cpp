#include "ssh_session.h"

#include "keytap.h"
#include "vt_term.h"
#include "core/display.h"
#include "core/powerSave.h"
#include "core/wifi/wifi_common.h"
#include <LittleFS.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <globals.h>
#include <libssh/libssh.h>
#include <new>
#include "slowphase_ui.h"
#include <string.h>

namespace {
constexpr uint32_t WORKER_STACK = 16 * 1024;
constexpr int TERM_COLS = 40;
constexpr int TERM_ROWS = 15;
constexpr int CELL_W = 6, CELL_H = 8;
constexpr size_t RX_CAP = 2048;
constexpr size_t TX_CAP = 128;

enum Phase : int { CONNECTING, HOSTKEY, AUTH, OPEN, CLOSED };

struct Shared {
    SshTarget target;
    portMUX_TYPE mux;
    volatile int phase = CONNECTING;
    volatile int decision = -1; // host key: -1 pending, 0 reject, 1 trust
    volatile bool stop = false;
    volatile bool done = false;
    volatile bool failed = false;
    int knownState = 0;
    char fingerprint[100] = {};
    char message[120] = {};
    uint8_t rx[RX_CAP];
    size_t rxHead = 0, rxTail = 0;
    char tx[TX_CAP];
    size_t txLen = 0;
};

void wipe(String &s) {
    for (size_t i = 0; i < s.length(); ++i) s.setCharAt(i, '\0');
    s = "";
}

void setMessage(Shared &s, const char *text, const char *detail = nullptr) {
    portENTER_CRITICAL(&s.mux);
    if (detail && *detail) snprintf(s.message, sizeof(s.message), "%s: %s", text, detail);
    else snprintf(s.message, sizeof(s.message), "%s", text);
    portEXIT_CRITICAL(&s.mux);
}

// Worker side: append received bytes, waiting briefly if the UI has not drained yet.
void pushRx(Shared &s, const char *data, int len) {
    int i = 0;
    while (i < len && !s.stop) {
        bool pushed = false;
        portENTER_CRITICAL(&s.mux);
        const size_t next = (s.rxHead + 1) % RX_CAP;
        if (next != s.rxTail) {
            s.rx[s.rxHead] = static_cast<uint8_t>(data[i]);
            s.rxHead = next;
            pushed = true;
        }
        portEXIT_CRITICAL(&s.mux);
        if (pushed) ++i;
        else vTaskDelay(pdMS_TO_TICKS(5));
    }
}

bool passwordAuth(ssh_session ss, const char *pw) {
    if (!pw || !*pw) return false;
    if (ssh_userauth_password(ss, nullptr, pw) == SSH_AUTH_SUCCESS) return true;
    // Many servers (PAM) only offer keyboard-interactive for passwords.
    int rc = ssh_userauth_kbdint(ss, nullptr, nullptr);
    for (int round = 0; rc == SSH_AUTH_INFO && round < 4; ++round) {
        const int prompts = ssh_userauth_kbdint_getnprompts(ss);
        for (int i = 0; i < prompts; ++i) {
            char echo = 0;
            ssh_userauth_kbdint_getprompt(ss, i, &echo);
            ssh_userauth_kbdint_setanswer(ss, i, echo ? "" : pw);
        }
        rc = ssh_userauth_kbdint(ss, nullptr, nullptr);
    }
    return rc == SSH_AUTH_SUCCESS;
}

void worker(void *arg) {
    Shared &s = *static_cast<Shared *>(arg);
    ssh_session ss = ssh_new();
    ssh_channel ch = nullptr;
    char buf[256];

    if (!ss) { setMessage(s, "SSH session allocation failed"); s.failed = true; goto finish; }
    {
        int port = s.target.port;
        long timeout = 10;
        bool processConfig = false;
        ssh_options_set(ss, SSH_OPTIONS_HOST, s.target.host.c_str());
        ssh_options_set(ss, SSH_OPTIONS_PORT, &port);
        ssh_options_set(ss, SSH_OPTIONS_USER, s.target.user.c_str());
        ssh_options_set(ss, SSH_OPTIONS_SSH_DIR, SSH_DIR_VFS);
        ssh_options_set(ss, SSH_OPTIONS_KNOWNHOSTS, SSH_KNOWN_HOSTS_VFS);
        ssh_options_set(ss, SSH_OPTIONS_GLOBAL_KNOWNHOSTS, SSH_KNOWN_HOSTS_VFS);
        ssh_options_set(ss, SSH_OPTIONS_PROCESS_CONFIG, &processConfig);
        ssh_options_set(ss, SSH_OPTIONS_TIMEOUT, &timeout);
    }
    if (ssh_connect(ss) != SSH_OK) {
        setMessage(s, "Could not connect", ssh_get_error(ss));
        s.failed = true;
        goto finish;
    }

    // Host identity: trust on first use, refuse if it ever changes.
    {
        ssh_key serverKey = nullptr;
        unsigned char *hash = nullptr;
        size_t hlen = 0;
        if (ssh_get_server_publickey(ss, &serverKey) == SSH_OK &&
            ssh_get_publickey_hash(serverKey, SSH_PUBLICKEY_HASH_SHA256, &hash, &hlen) == 0) {
            char *fp = ssh_get_fingerprint_hash(SSH_PUBLICKEY_HASH_SHA256, hash, hlen);
            if (fp) {
                snprintf(s.fingerprint, sizeof(s.fingerprint), "%s", fp);
                ssh_string_free_char(fp);
            }
        }
        if (hash) ssh_clean_pubkey_hash(&hash);
        if (serverKey) ssh_key_free(serverKey);
    }
    {
        const enum ssh_known_hosts_e known = ssh_session_is_known_server(ss);
        s.knownState = known;
        if (known == SSH_KNOWN_HOSTS_CHANGED || known == SSH_KNOWN_HOSTS_OTHER) {
            setMessage(s, "HOST KEY CHANGED - refusing to connect", s.fingerprint);
            s.failed = true;
            goto finish;
        }
        if (known == SSH_KNOWN_HOSTS_ERROR) {
            setMessage(s, "Host key check failed", ssh_get_error(ss));
            s.failed = true;
            goto finish;
        }
        if (known != SSH_KNOWN_HOSTS_OK) { // NOT_FOUND / UNKNOWN: ask the user
            s.phase = HOSTKEY;
            while (s.decision < 0 && !s.stop) vTaskDelay(pdMS_TO_TICKS(50));
            if (s.decision != 1) { setMessage(s, "Host not trusted; disconnected"); goto finish; }
            if (ssh_session_update_known_hosts(ss) != SSH_OK)
                setMessage(s, "Warning: could not save host key", ssh_get_error(ss));
        }
    }

    s.phase = AUTH;
    {
        bool ok = false;
        if (s.target.useKey) {
            ssh_key key = nullptr;
            const char *pass = s.target.passphrase.isEmpty() ? nullptr : s.target.passphrase.c_str();
            if (ssh_pki_import_privkey_file(SSH_PRIVATE_KEY_VFS, pass, nullptr, nullptr, &key) == SSH_OK) {
                ok = ssh_userauth_publickey(ss, nullptr, key) == SSH_AUTH_SUCCESS;
                ssh_key_free(key);
            } else {
                setMessage(s, "Device key could not be loaded (wrong passphrase?)");
            }
        }
        if (!ok) ok = passwordAuth(ss, s.target.password.c_str());
        wipe(s.target.password);
        wipe(s.target.passphrase);
        if (!ok) {
            if (!s.message[0]) setMessage(s, s.target.useKey ? "Key login refused by host" : "Login refused (check user/password)");
            s.failed = true;
            goto finish;
        }
    }

    ch = ssh_channel_new(ss);
    if (!ch || ssh_channel_open_session(ch) != SSH_OK ||
        ssh_channel_request_pty_size(ch, "vt100", TERM_COLS, TERM_ROWS) != SSH_OK ||
        ssh_channel_request_shell(ch) != SSH_OK) {
        setMessage(s, "Could not open a shell", ssh_get_error(ss));
        s.failed = true;
        goto finish;
    }
    s.phase = OPEN;
    if (!s.target.initialCmd.isEmpty()) {
        String cmd = s.target.initialCmd + "\n";
        ssh_channel_write(ch, cmd.c_str(), cmd.length());
    }

    while (!s.stop) {
        bool idle = true;
        for (int stream = 0; stream < 2; ++stream) {
            const int n = ssh_channel_read_nonblocking(ch, buf, sizeof(buf), stream);
            if (n > 0) { pushRx(s, buf, n); idle = false; }
            else if (n == SSH_ERROR) { setMessage(s, "Connection lost", ssh_get_error(ss)); s.stop = true; }
        }
        char out[TX_CAP];
        size_t outLen = 0;
        portENTER_CRITICAL(&s.mux);
        if (s.txLen) {
            memcpy(out, s.tx, s.txLen);
            outLen = s.txLen;
            s.txLen = 0;
        }
        portEXIT_CRITICAL(&s.mux);
        if (outLen) { ssh_channel_write(ch, out, outLen); idle = false; }
        if (ssh_channel_is_eof(ch) || ssh_channel_is_closed(ch)) {
            if (!s.message[0]) setMessage(s, "Session closed by host");
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(idle ? 15 : 1));
    }

finish:
    wipe(s.target.password);
    wipe(s.target.passphrase);
    if (ch) {
        if (ssh_channel_is_open(ch)) ssh_channel_close(ch);
        ssh_channel_free(ch);
    }
    if (ss) {
        if (ssh_is_connected(ss)) ssh_disconnect(ss);
        ssh_free(ss);
    }
    s.phase = CLOSED;
    s.done = true;
    vTaskDelete(nullptr);
}

// ---------------- UI side ----------------

// Slim status bar under the terminal: connection dot, host, size, how to quit (slowphaseUI).
void drawStatus(const String &title, const char *right) {
    const int y = TERM_ROWS * CELL_H + 2;
    tft.fillRect(0, y, tftWidth, tftHeight - y, spui::SURFACE);
    tft.fillCircle(6, y + 6, 2, spui::SUCCESS);
    char name[20];
    snprintf(name, sizeof(name), "%.16s", title.c_str());
    spui::text(12, y + 3, name, spui::primary(), spui::SURFACE);
    char size[8];
    snprintf(size, sizeof(size), "%dx%d", TERM_COLS, TERM_ROWS);
    spui::text(tftWidth / 2 + 6, y + 3, size, spui::MUTED, spui::SURFACE);
    spui::textRight(tftWidth - 4, y + 3, right, spui::MUTED, spui::SURFACE);
}

void drawRow(const VtTerm &t, int r, bool cursorHere, int cursorX) {
    char line[TERM_COLS + 1];
    for (int c = 0; c < TERM_COLS; ++c) line[c] = t.cell(r, c);
    line[TERM_COLS] = '\0';
    tft.setTextSize(1);
    tft.setTextColor(spui::TEXT, bruceConfig.bgColor); // terminal text in white, cursor in the primary
    tft.setCursor(0, r * CELL_H);
    tft.print(line);
    if (cursorHere) {
        tft.setTextColor(bruceConfig.bgColor, spui::primary());
        tft.setCursor(cursorX * CELL_W, r * CELL_H);
        tft.print(t.cell(r, cursorX));
    }
}

// Connecting / logging in / host key screens. The last line is the key hint (footer).
void showLines(const String &title, const char *const *lines, size_t count, size_t accentFrom = 99) {
    spui::frame("TERMINAL");
    char name[24];
    snprintf(name, sizeof(name), "%.22s", title.c_str());
    spui::status(name);
    for (size_t i = 0; i + 1 < count; ++i) spui::text(8, 20 + 11 * i, lines[i], i < accentFrom ? spui::TEXT : spui::secondary(), spui::bg());
    if (count) spui::footer(lines[count - 1]);
}

// Word-wraps text into up to `maxLines` lines of 38 characters.
size_t wrap(const char *text, char out[][39], size_t maxLines) {
    size_t lines = 0, len = strlen(text), pos = 0;
    while (pos < len && lines < maxLines) {
        size_t take = len - pos > 38 ? 38 : len - pos;
        memcpy(out[lines], text + pos, take);
        out[lines][take] = '\0';
        pos += take;
        ++lines;
    }
    return lines;
}

void waitAnyKey() {
    while (true) {
        if (check(SelPress) || check(EscPress) || check(AnyKeyPress)) break;
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}
} // namespace

SshResult slowphaseSshRun(SshTarget target) {
    static bool libsshReady = false;
    if (!libsshReady) { ssh_init(); libsshReady = true; }
    if (!LittleFS.exists("/slowphase")) LittleFS.mkdir("/slowphase");
    if (!LittleFS.exists("/slowphase/ssh")) LittleFS.mkdir("/slowphase/ssh");

    if (!WiFi.isConnected() && !wifiConnectMenu()) {
        wipe(target.password);
        wipe(target.passphrase);
        return SshResult::Cancelled;
    }

    Shared *s = static_cast<Shared *>(heap_caps_malloc(sizeof(Shared), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!s) { displayError("Not enough memory for SSH", true); return SshResult::Failed; }
    new (s) Shared();
    portMUX_INITIALIZE(&s->mux);
    s->target = target;
    wipe(target.password);
    wipe(target.passphrase);

    TaskHandle_t handle = nullptr;
    if (xTaskCreate(worker, "slowSSH", WORKER_STACK, s, 1, &handle) != pdPASS) {
        const unsigned long freeB = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        const unsigned long block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        wipe(s->target.password);
        wipe(s->target.passphrase);
        s->~Shared();
        heap_caps_free(s);
        char msg[64];
        snprintf(msg, sizeof(msg), "SSH needs 16 KB block: free %lu, block %lu", freeB, block);
        displayError(msg, true);
        return SshResult::Failed;
    }

    VtTerm term;
    term.reset(TERM_COLS, TERM_ROWS);
    int shownPhase = -1;
    int lastCursorX = 0, lastCursorY = 0;
    bool cancelled = false;
    tft.fillScreen(bruceConfig.bgColor);

    while (!s->done) {
        const int phase = s->phase;
        if (phase != shownPhase) {
            shownPhase = phase;
            if (phase == CONNECTING || phase == AUTH) {
                const char *lines[] = {phase == CONNECTING ? "Connecting..." : "Logging in...", "", "Esc: cancel"};
                showLines(target.title, lines, 3);
            } else if (phase == HOSTKEY) {
                char fp[3][39];
                const size_t n = wrap(s->fingerprint[0] ? s->fingerprint : "(fingerprint unavailable)", fp, 3);
                const char *lines[8] = {"First connection to this host.", "Check its key fingerprint:", "", "", "", "", "Enter: trust & save  Esc: cancel"};
                for (size_t i = 0; i < n; ++i) lines[2 + i] = fp[i];
                showLines(target.title, lines, 7, 2); // fingerprint lines in the secondary colour
            } else if (phase == OPEN) {
                tft.fillScreen(bruceConfig.bgColor);
                term.markAllDirty();
                drawStatus(target.title, "Fn+Esc: quit");
                slowphaseKeyTapSetEnabled(true);
            }
        }

        if (phase == CONNECTING || phase == AUTH) {
            if (check(EscPress)) { s->stop = true; cancelled = true; }
        } else if (phase == HOSTKEY) {
            if (check(SelPress)) s->decision = 1;
            else if (check(EscPress)) { s->decision = 0; cancelled = true; }
        } else if (phase == OPEN) {
            // Drain received bytes into the emulator in small batches.
            uint8_t chunk[256];
            size_t got;
            do {
                got = 0;
                portENTER_CRITICAL(&s->mux);
                while (got < sizeof(chunk) && s->rxTail != s->rxHead) {
                    chunk[got++] = s->rx[s->rxTail];
                    s->rxTail = (s->rxTail + 1) % RX_CAP;
                }
                portEXIT_CRITICAL(&s->mux);
                for (size_t i = 0; i < got; ++i) term.feedByte(chunk[i]);
            } while (got == sizeof(chunk));

            TapKey key;
            while (slowphaseKeyTapPop(key)) {
                char bytes[8];
                bool quit = false;
                const size_t n = slowphaseTranslateKey(key, bytes, &quit);
                if (quit) { s->stop = true; cancelled = true; break; }
                portENTER_CRITICAL(&s->mux);
                if (s->txLen + n <= TX_CAP) {
                    memcpy(s->tx + s->txLen, bytes, n);
                    s->txLen += n;
                }
                portEXIT_CRITICAL(&s->mux);
            }

            const int cx = term.cursorX(), cy = term.cursorY();
            if (cx != lastCursorX || cy != lastCursorY) {
                term.markAllDirty(); // cheap enough at 15 rows; keeps the old cursor cell clean
                lastCursorX = cx;
                lastCursorY = cy;
            }
            for (int r = 0; r < TERM_ROWS; ++r) {
                if (!term.rowDirty(r)) continue;
                drawRow(term, r, term.cursorVisible() && r == cy, cx);
                term.clearDirty(r);
            }
        }
        checkPowerSaveTime();
        vTaskDelay(pdMS_TO_TICKS(15));
    }

    slowphaseKeyTapSetEnabled(false);
    const bool failed = s->failed;
    char message[120];
    memcpy(message, s->message, sizeof(message));
    s->~Shared();
    heap_caps_free(s);

    // Clear any key state left from the session before returning to menus.
    vTaskDelay(pdMS_TO_TICKS(150));
    check(EscPress); check(SelPress); check(AnyKeyPress);

    if (failed || (message[0] && !cancelled)) {
        char lines[3][39];
        const size_t n = wrap(message[0] ? message : "Disconnected", lines, 3);
        const char *ptrs[5] = {lines[0], n > 1 ? lines[1] : "", n > 2 ? lines[2] : "", "", "Press any key"};
        showLines(target.title, ptrs, 5);
        waitAnyKey();
    }
    return failed ? SshResult::Failed : (cancelled ? SshResult::Cancelled : SshResult::Ended);
}
