// Scripted stand-in for libssh, used only by the screenshot renderer.
// It accepts any host, never opens a socket, and plays back a fixed, fictional
// terminal transcript (scenes.cpp sets it) as if a server had sent it.
#include <libssh/libssh.h>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <string>

std::string hostSshTranscript;          // bytes the "server" sends after the shell opens
std::atomic<bool> hostSshDelivered{false};

struct ssh_session_struct { bool connected = false; };
struct ssh_channel_struct { bool open = false; size_t sent = 0; };
struct ssh_key_struct { int dummy = 0; };

extern "C" {
int ssh_init(void) { return SSH_OK; }
ssh_session ssh_new(void) { return new ssh_session_struct; }
void ssh_free(ssh_session s) { delete s; }
int ssh_options_set(ssh_session, enum ssh_options_e, const void *) { return SSH_OK; }
int ssh_connect(ssh_session s) { s->connected = true; return SSH_OK; }
void ssh_disconnect(ssh_session s) { s->connected = false; }
int ssh_is_connected(ssh_session s) { return s->connected; }
const char *ssh_get_error(void *) { return "renderer: no network"; }
int ssh_get_server_publickey(ssh_session, ssh_key *k) { *k = new ssh_key_struct; return SSH_OK; }
int ssh_get_publickey_hash(const ssh_key, enum ssh_publickey_hash_type, unsigned char **h, size_t *n) {
    *h = (unsigned char *)calloc(32, 1);
    *n = 32;
    return 0;
}
char *ssh_get_fingerprint_hash(enum ssh_publickey_hash_type, unsigned char *, size_t) {
    return strdup("SHA256:EXAMPLEexampleEXAMPLEexampleEXAMPLE0000000");
}
void ssh_string_free_char(char *s) { free(s); }
void ssh_clean_pubkey_hash(unsigned char **h) { free(*h); *h = nullptr; }
void ssh_key_free(ssh_key k) { delete k; }
enum ssh_known_hosts_e ssh_session_is_known_server(ssh_session) { return SSH_KNOWN_HOSTS_OK; }
int ssh_session_update_known_hosts(ssh_session) { return SSH_OK; }
int ssh_pki_import_privkey_file(const char *, const char *, ssh_auth_callback, void *, ssh_key *k) { *k = new ssh_key_struct; return SSH_OK; }
int ssh_pki_export_privkey_file(const ssh_key, const char *, ssh_auth_callback, void *, const char *) { return SSH_ERROR; }
int ssh_pki_export_pubkey_base64(const ssh_key, char **) { return SSH_ERROR; }
int ssh_pki_generate(enum ssh_keytypes_e, int, ssh_key *) { return SSH_ERROR; }
int ssh_userauth_publickey(ssh_session, const char *, const ssh_key) { return SSH_AUTH_SUCCESS; }
int ssh_userauth_password(ssh_session, const char *, const char *) { return SSH_AUTH_SUCCESS; }
int ssh_userauth_kbdint(ssh_session, const char *, const char *) { return SSH_AUTH_SUCCESS; }
int ssh_userauth_kbdint_getnprompts(ssh_session) { return 0; }
const char *ssh_userauth_kbdint_getprompt(ssh_session, unsigned int, char *) { return ""; }
int ssh_userauth_kbdint_setanswer(ssh_session, unsigned int, const char *) { return 0; }
ssh_channel ssh_channel_new(ssh_session) { return new ssh_channel_struct; }
int ssh_channel_open_session(ssh_channel c) { c->open = true; return SSH_OK; }
int ssh_channel_request_pty_size(ssh_channel, const char *, int, int) { return SSH_OK; }
int ssh_channel_request_shell(ssh_channel) { return SSH_OK; }
int ssh_channel_read_nonblocking(ssh_channel c, void *buf, uint32_t n, int stream) {
    if (stream != 0) return 0;
    const size_t left = hostSshTranscript.size() - c->sent;
    if (!left) { hostSshDelivered = true; return 0; }
    const size_t take = left < n ? left : n;
    memcpy(buf, hostSshTranscript.data() + c->sent, take);
    c->sent += take;
    return (int)take;
}
int ssh_channel_write(ssh_channel, const void *, uint32_t n) { return (int)n; }
int ssh_channel_is_open(ssh_channel c) { return c->open; }
int ssh_channel_is_closed(ssh_channel c) { return !c->open; }
int ssh_channel_is_eof(ssh_channel) { return 0; }
int ssh_channel_close(ssh_channel c) { c->open = false; return SSH_OK; }
void ssh_channel_free(ssh_channel c) { delete c; }
}
