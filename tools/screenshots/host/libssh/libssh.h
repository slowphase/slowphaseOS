#pragma once
// Declarations of the libssh API used by slowphaseOS, for the screenshot renderer.
// fake_libssh.cpp implements a scripted session that never touches the network.
#include <cstddef>
#include <cstdint>
typedef struct ssh_session_struct *ssh_session;
typedef struct ssh_channel_struct *ssh_channel;
typedef struct ssh_key_struct *ssh_key;
enum { SSH_OK = 0, SSH_ERROR = -1, SSH_AGAIN = -2, SSH_EOF = -127 };
enum ssh_auth_e { SSH_AUTH_SUCCESS = 0, SSH_AUTH_DENIED, SSH_AUTH_PARTIAL, SSH_AUTH_INFO, SSH_AUTH_AGAIN, SSH_AUTH_ERROR = -1 };
enum ssh_known_hosts_e { SSH_KNOWN_HOSTS_ERROR = -2, SSH_KNOWN_HOSTS_NOT_FOUND = -1, SSH_KNOWN_HOSTS_UNKNOWN = 0, SSH_KNOWN_HOSTS_OK, SSH_KNOWN_HOSTS_CHANGED, SSH_KNOWN_HOSTS_OTHER };
enum ssh_keytypes_e { SSH_KEYTYPE_UNKNOWN = 0, SSH_KEYTYPE_RSA = 1, SSH_KEYTYPE_ED25519 = 8 };
enum ssh_publickey_hash_type { SSH_PUBLICKEY_HASH_SHA1, SSH_PUBLICKEY_HASH_MD5, SSH_PUBLICKEY_HASH_SHA256 };
enum ssh_options_e { SSH_OPTIONS_HOST, SSH_OPTIONS_PORT, SSH_OPTIONS_PORT_STR, SSH_OPTIONS_FD, SSH_OPTIONS_USER, SSH_OPTIONS_SSH_DIR, SSH_OPTIONS_IDENTITY, SSH_OPTIONS_ADD_IDENTITY, SSH_OPTIONS_KNOWNHOSTS, SSH_OPTIONS_TIMEOUT, SSH_OPTIONS_TIMEOUT_USEC, SSH_OPTIONS_GLOBAL_KNOWNHOSTS = 37, SSH_OPTIONS_PROCESS_CONFIG = 41 };
typedef int (*ssh_auth_callback)(const char *prompt, char *buf, size_t len, int echo, int verify, void *userdata);
extern "C" {
int ssh_init(void);
ssh_session ssh_new(void);
void ssh_free(ssh_session);
int ssh_options_set(ssh_session, enum ssh_options_e, const void *);
int ssh_connect(ssh_session);
void ssh_disconnect(ssh_session);
int ssh_is_connected(ssh_session);
const char *ssh_get_error(void *);
int ssh_get_server_publickey(ssh_session, ssh_key *);
int ssh_get_publickey_hash(const ssh_key, enum ssh_publickey_hash_type, unsigned char **, size_t *);
char *ssh_get_fingerprint_hash(enum ssh_publickey_hash_type, unsigned char *, size_t);
void ssh_string_free_char(char *);
void ssh_clean_pubkey_hash(unsigned char **);
void ssh_key_free(ssh_key);
enum ssh_known_hosts_e ssh_session_is_known_server(ssh_session);
int ssh_session_update_known_hosts(ssh_session);
int ssh_pki_import_privkey_file(const char *, const char *, ssh_auth_callback, void *, ssh_key *);
int ssh_pki_export_privkey_file(const ssh_key, const char *, ssh_auth_callback, void *, const char *);
int ssh_pki_export_pubkey_base64(const ssh_key, char **);
int ssh_pki_generate(enum ssh_keytypes_e, int, ssh_key *);
int ssh_userauth_publickey(ssh_session, const char *, const ssh_key);
int ssh_userauth_password(ssh_session, const char *, const char *);
int ssh_userauth_kbdint(ssh_session, const char *, const char *);
int ssh_userauth_kbdint_getnprompts(ssh_session);
const char *ssh_userauth_kbdint_getprompt(ssh_session, unsigned int, char *);
int ssh_userauth_kbdint_setanswer(ssh_session, unsigned int, const char *);
ssh_channel ssh_channel_new(ssh_session);
int ssh_channel_open_session(ssh_channel);
int ssh_channel_request_pty_size(ssh_channel, const char *, int, int);
int ssh_channel_request_shell(ssh_channel);
int ssh_channel_read_nonblocking(ssh_channel, void *, uint32_t, int);
int ssh_channel_write(ssh_channel, const void *, uint32_t);
int ssh_channel_is_open(ssh_channel);
int ssh_channel_is_closed(ssh_channel);
int ssh_channel_is_eof(ssh_channel);
int ssh_channel_close(ssh_channel);
void ssh_channel_free(ssh_channel);
}
