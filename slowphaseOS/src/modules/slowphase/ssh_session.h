#pragma once

#include <Arduino.h>

// One interactive SSH session on the Cardputer screen (40 x 15 terminal).
// Runs libssh in its own 16 KB task; the UI task renders and sends keys.

constexpr const char *SSH_DIR_VFS = "/littlefs/slowphase/ssh";
constexpr const char *SSH_KNOWN_HOSTS_VFS = "/littlefs/slowphase/ssh/known_hosts";
constexpr const char *SSH_PRIVATE_KEY_VFS = "/littlefs/slowphase/ssh/id_ed25519";

struct SshTarget {
    String title;      // shown in the status bar
    String host;
    uint16_t port = 22;
    String user;
    String password;   // used for password/keyboard-interactive login; wiped after use
    bool useKey = false;
    String passphrase; // for an encrypted device key; wiped after use
    String initialCmd; // typed into the shell once it opens (quick commands, key install)
};

enum class SshResult : uint8_t { Ended, Cancelled, Failed };

// Blocks until the session ends. The caller's password/passphrase copies are not kept.
SshResult slowphaseSshRun(SshTarget target);
