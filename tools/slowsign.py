#!/usr/bin/env python3
"""slowphaseOS release signing tool (Ed25519). Python 3.8+, standard library only.

  keygen [--replace-header]
                    create a new signing key, print its backup line once, and write the
                    public key header the firmware is built with
                    (slowphaseOS/include/slowphase_release_key.h). --replace-header is
                    needed when the header already holds someone else's key (for example
                    the official public key in a fresh clone).
  restore           rebuild the private key from its backup line
  sign BIN VER OUT  write OUT (format 1 signature, slowphaseOS.bin.sig) for BIN, version VER
  sign2 BIN VER TYPE OUT
                    write OUT (format 2 signature, .sig2) for BIN; TYPE is slowphaseOS or
                    slowboot. Format 2 adds type, target, protocol and minimum slot size.
  verify BIN        check BIN.sig and/or BIN.sig2 against the public key in the header
                    (or the key given with --pubkey HEX); needs no private key
  pubkey            show the key id and public key from the header
  backup            show the backup line of the private key again
  selftest          run the RFC 8032 self-test

The private key is a 32-byte Ed25519 seed stored as 64 hex characters in
~/.slowphaseOS/signing-key/ed25519.seed (mode 600), or in the folder named by the
SLOWPHASE_KEY_DIR environment variable. It must never be put in the repository.
Ed25519 follows RFC 8032 section 6 (reference arithmetic) and is self-tested against the
RFC test vectors on every run. The firmware verifies with its own independent code
(slowphaseOS/src/modules/slowphase/fw_ed25519.cpp).
"""
import hashlib
import os
import stat
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / 'slowphaseOS/include/slowphase_release_key.h'
KEY_DIR = Path(os.environ.get('SLOWPHASE_KEY_DIR', Path.home() / '.slowphaseOS/signing-key'))
SEED = KEY_DIR / 'ed25519.seed'
FORMAT = 1

# ---- Ed25519, RFC 8032 section 6 ----
p = 2**255 - 19
q = 2**252 + 27742317777372353535851937790883648493


def _inv(x):
    return pow(x, p - 2, p)


d = -121665 * _inv(121666) % p
_SQRT_M1 = pow(2, (p - 1) // 4, p)


def _add(P, Q):
    A = (P[1] - P[0]) * (Q[1] - Q[0]) % p
    B = (P[1] + P[0]) * (Q[1] + Q[0]) % p
    C = 2 * P[3] * Q[3] * d % p
    D = 2 * P[2] * Q[2] % p
    E, F, G, H = B - A, D - C, D + C, B + A
    return (E * F % p, G * H % p, F * G % p, E * H % p)


def _mul(s, P):
    Q = (0, 1, 1, 0)
    while s > 0:
        if s & 1:
            Q = _add(Q, P)
        P = _add(P, P)
        s >>= 1
    return Q


def _equal(P, Q):
    return (P[0] * Q[2] - Q[0] * P[2]) % p == 0 and (P[1] * Q[2] - Q[1] * P[2]) % p == 0


def _recover_x(y, sign):
    if y >= p:
        return None
    x2 = (y * y - 1) * _inv(d * y * y + 1)
    if x2 == 0:
        return None if sign else 0
    x = pow(x2, (p + 3) // 8, p)
    if (x * x - x2) % p != 0:
        x = x * _SQRT_M1 % p
    if (x * x - x2) % p != 0:
        return None
    if (x & 1) != sign:
        x = p - x
    return x


_gy = 4 * _inv(5) % p
_gx = _recover_x(_gy, 0)
G = (_gx, _gy, 1, _gx * _gy % p)


def _compress(P):
    zi = _inv(P[2])
    x, y = P[0] * zi % p, P[1] * zi % p
    return int.to_bytes(y | ((x & 1) << 255), 32, 'little')


def _decompress(s):
    if len(s) != 32:
        return None
    y = int.from_bytes(s, 'little')
    sign = y >> 255
    y &= (1 << 255) - 1
    x = _recover_x(y, sign)
    return None if x is None else (x, y, 1, x * y % p)


def _h(m):
    return int.from_bytes(hashlib.sha512(m).digest(), 'little') % q


def _expand(seed):
    h = hashlib.sha512(seed).digest()
    a = int.from_bytes(h[:32], 'little')
    a &= (1 << 254) - 8
    a |= 1 << 254
    return a, h[32:]


def public_key(seed):
    return _compress(_mul(_expand(seed)[0], G))


def sign(seed, msg):
    a, prefix = _expand(seed)
    A = _compress(_mul(a, G))
    r = _h(prefix + msg)
    R = _compress(_mul(r, G))
    s = (r + _h(R + A + msg) * a) % q
    return R + int.to_bytes(s, 32, 'little')


def verify(pub, msg, sig):
    if len(sig) != 64:
        return False
    A, R = _decompress(pub), _decompress(sig[:32])
    s = int.from_bytes(sig[32:], 'little')
    if A is None or R is None or s >= q:
        return False
    return _equal(_mul(s, G), _add(R, _mul(_h(sig[:32] + pub + msg), A)))


def _selftest():
    # RFC 8032 section 7.1, TEST 1 and TEST 3
    for sk, pk, msg, sg in (
        ('9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60',
         'd75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a', '',
         'e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b'),
        ('c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7',
         'fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025', 'af82',
         '6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a'),
    ):
        sk, pk, msg, sg = (bytes.fromhex(v) for v in (sk, pk, msg, sg))
        assert public_key(sk) == pk and sign(sk, msg) == sg and verify(pk, msg, sg)
        assert not verify(pk, msg + b'x', sg)


# ---- slowphaseOS release files ----
def key_id(pub):
    return hashlib.sha256(pub).hexdigest()[:16]


def signed_message(kid, sha, version, size):
    return f'slowphaseOS-release:{FORMAT}\nkey={kid}\nsha256={sha}\nversion={version}\nsize={size}\n'.encode()


FORMAT2 = 2
TARGET, CHIP, FLASH, PROTOCOL = 'cardputer-adv', 'esp32s3', '8MB', 1
FIELDS2 = ['slowphase-sig', 'key', 'type', 'target', 'chip', 'flash', 'protocol', 'slot-min',
           'sha256', 'version', 'size', 'sig', 'end']


def slot_min(size):
    return (size + 0xFFFF) & ~0xFFFF


def signed_message2(f):
    return (f'slowphaseOS-release:{FORMAT2}\nkey={f["key"]}\ntype={f["type"]}\ntarget={f["target"]}\n'
            f'chip={f["chip"]}\nflash={f["flash"]}\nprotocol={f["protocol"]}\nslot-min={f["slot-min"]}\n'
            f'sha256={f["sha256"]}\nversion={f["version"]}\nsize={f["size"]}\n').encode()


def sig2_text(f, sig):
    vals = dict(f, **{'slowphase-sig': FORMAT2, 'sig': sig.hex(), 'end': 1})
    return ''.join(f'{k}={vals[k]}\n' for k in FIELDS2)


def parse_sig2(text):
    lines = [l for l in text.splitlines() if l]
    assert [l.split('=', 1)[0] for l in lines] == FIELDS2, 'sig2 fields out of order'
    return dict(l.split('=', 1) for l in lines)


def header_text(pub):
    rows = ', '.join(f'0x{b:02x}' for b in pub)
    return ('#pragma once\n'
            '// slowphaseOS release public key (Ed25519), written by tools/slowsign.py keygen.\n'
            '// Public and safe to commit. The matching private key is never stored in the repository.\n'
            f'#define SLOWPHASE_RELEASE_KEY_ID "{key_id(pub)}"\n'
            f'#define SLOWPHASE_RELEASE_PUBKEY_HEX "{pub.hex()}"\n'
            '// "used" keeps the 32 bytes together in flash, so packaging can confirm them.\n'
            f'static const unsigned char SLOWPHASE_RELEASE_PUBKEY[32] __attribute__((used, aligned(4))) = {{{rows}}};\n')


def header_pubkey():
    if not HEADER.exists():
        return None
    for line in HEADER.read_text().splitlines():
        if line.startswith('#define SLOWPHASE_RELEASE_PUBKEY_HEX'):
            return bytes.fromhex(line.split('"')[1])
    return None


def _write_seed(seed):
    KEY_DIR.mkdir(parents=True, exist_ok=True)
    try:
        os.chmod(KEY_DIR, stat.S_IRWXU)
    except OSError:
        pass
    fd = os.open(SEED, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, 'w') as f:
        f.write(seed.hex() + '\n')


def load_seed():
    if not SEED.exists():
        sys.exit(f'No signing key at {SEED}. Run: python3 tools/slowsign.py keygen (or restore).')
    if os.name != 'nt' and SEED.stat().st_mode & 0o077:
        os.chmod(SEED, 0o600)
    seed = bytes.fromhex(SEED.read_text().strip())
    assert len(seed) == 32
    return seed


def to_terminal(text):
    """Writes secret text to the terminal window only, never to stdout/stderr, so it cannot
    end up in a log file when a build script copies its output."""
    # Only a real console device: never a path that could become an ordinary file.
    dev = 'CON' if os.name == 'nt' else '/dev/tty'
    if os.name != 'nt' and not os.path.exists(dev):
        return False
    try:
        with open(dev, 'w') as tty:
            tty.write(text)
        return True
    except OSError:
        return False


def backup_line(seed):
    h = seed.hex()
    return ' '.join(h[i:i + 8] for i in range(0, 64, 8))


def show_backup(seed):
    shown = to_terminal(
        '\nBACKUP LINE (shown only in this window, never written to a log).\n'
        'Store it now in a password manager. Anyone who has it can sign firmware that\n'
        'your devices will accept. Spaces are ignored when you restore it.\n\n'
        '    ' + backup_line(seed) + '\n\n')
    if not shown:
        print('Could not open the terminal window to show the backup line.')
        print('Run this in a terminal to see it: python3 tools/slowsign.py backup')


def cmd_keygen(replace_header=False):
    if SEED.exists():
        sys.exit(f'A signing key already exists at {SEED}. Refusing to replace it.\n'
                 'Use another folder with SLOWPHASE_KEY_DIR=... if you really want a second key.')
    if HEADER.exists() and not replace_header:
        sys.exit(f'{HEADER.name} already holds a public key, so the firmware already trusts a key.\n'
                 'To build firmware that trusts your own new key instead, run:\n'
                 '    python3 tools/slowsign.py keygen --replace-header\n'
                 'If you lost your own private key, use: python3 tools/slowsign.py restore')
    seed = os.urandom(32)
    pub = public_key(seed)
    assert verify(pub, b'check', sign(seed, b'check'))
    _write_seed(seed)
    HEADER.write_text(header_text(pub))
    print('Signing key created.')
    print(f'  Private key: {SEED} (keep it private; never commit it)')
    print(f'  Key id:      {key_id(pub)}')
    print(f'  Public key header written: {HEADER.relative_to(ROOT)}')
    print()
    show_backup(seed)


def cmd_restore():
    pub_expected = header_pubkey()
    text = input('Paste the backup line, then press Return: ')
    h = ''.join(c for c in text.lower() if c in '0123456789abcdef')
    if len(h) != 64:
        sys.exit('That is not a 64-character backup line. Nothing was changed.')
    seed = bytes.fromhex(h)
    pub = public_key(seed)
    if pub_expected and pub != pub_expected:
        sys.exit('That backup line does not match the key in slowphase_release_key.h. Nothing was changed.')
    if SEED.exists():
        if bytes.fromhex(SEED.read_text().strip()) == seed:
            print('The key on this computer already matches. Nothing to do.')
            return
        sys.exit(f'A different key exists at {SEED}. Move it away first. Nothing was changed.')
    _write_seed(seed)
    print(f'Signing key restored. Key id {key_id(pub)}.')


def _seed_matching_header():
    seed = load_seed()
    pub = public_key(seed)
    if header_pubkey() != pub:
        sys.exit('The private key does not match slowphase_release_key.h. Not signing.\n'
                 'Firmware built from this header would refuse the signature.')
    return seed, pub


def cmd_sign(binpath, version, out):
    seed, pub = _seed_matching_header()
    data = Path(binpath).read_bytes()
    sha = hashlib.sha256(data).hexdigest()
    kid = key_id(pub)
    msg = signed_message(kid, sha, version, len(data))
    sg = sign(seed, msg)
    assert verify(pub, msg, sg), 'signature self-check failed'
    Path(out).write_text(f'slowphase-sig={FORMAT}\nkey={kid}\nsha256={sha}\nversion={version}\n'
                         f'size={len(data)}\nsig={sg.hex()}\nend=1\n')
    print(f'Signed {Path(binpath).name} {version} with key {kid}')


def cmd_sign2(binpath, version, kind, out):
    if kind not in ('slowphaseOS', 'slowboot'):
        sys.exit('TYPE must be slowphaseOS or slowboot')
    seed, pub = _seed_matching_header()
    data = Path(binpath).read_bytes()
    f = {'key': key_id(pub), 'type': kind, 'target': TARGET, 'chip': CHIP, 'flash': FLASH,
         'protocol': PROTOCOL, 'slot-min': slot_min(len(data)), 'sha256': hashlib.sha256(data).hexdigest(),
         'version': version, 'size': len(data)}
    msg = signed_message2(f)
    sg = sign(seed, msg)
    assert verify(pub, msg, sg), 'signature self-check failed'
    Path(out).write_text(sig2_text(f, sg))
    print(f'Signed (format 2) {Path(binpath).name} {kind} {version} with key {f["key"]}')


def verify_files(binpath, pub):
    """Returns a list of (file, ok, detail). Checks whichever of .sig / .sig2 exist."""
    data = Path(binpath).read_bytes()
    sha = hashlib.sha256(data).hexdigest()
    out = []
    sig1 = Path(str(binpath) + '.sig')
    if sig1.exists():
        try:
            v = dict(l.split('=', 1) for l in sig1.read_text().splitlines() if '=' in l)
            ok = (v.get('slowphase-sig') == '1' and v.get('end') == '1' and v['key'] == key_id(pub) and v['sha256'] == sha
                  and int(v['size']) == len(data)
                  and verify(pub, signed_message(v['key'], v['sha256'], v['version'], int(v['size'])), bytes.fromhex(v['sig'])))
            out.append((sig1.name, ok, f"format 1, version {v.get('version')}"))
        except Exception as e:  # malformed file
            out.append((sig1.name, False, f'unreadable ({e})'))
    sig2 = Path(str(binpath) + '.sig2')
    if sig2.exists():
        try:
            v = parse_sig2(sig2.read_text())
            f = {k: v[k] for k in ('key', 'type', 'target', 'chip', 'flash', 'protocol', 'slot-min', 'sha256', 'version', 'size')}
            ok = (v['key'] == key_id(pub) and v['sha256'] == sha and int(v['size']) == len(data)
                  and verify(pub, signed_message2(f), bytes.fromhex(v['sig'])))
            out.append((sig2.name, ok, f"format 2, {v['type']} {v['version']} for {v['target']}"))
        except Exception as e:
            out.append((sig2.name, False, f'unreadable ({e})'))
    return out


def cmd_verify(binpath, pubhex=None):
    pub = bytes.fromhex(pubhex) if pubhex else header_pubkey()
    if not pub or len(pub) != 32:
        sys.exit('No public key (header missing and no --pubkey given).')
    results = verify_files(binpath, pub)
    if not results:
        sys.exit(f'No {Path(binpath).name}.sig or .sig2 found beside the image.')
    for name, ok, detail in results:
        print(f'{"OK " if ok else "BAD"} {name}: {detail}, key {key_id(pub)}')
    sys.exit(0 if all(ok for _, ok, _ in results) else 1)


def main():
    _selftest()
    args = sys.argv[1:]
    if args in (['keygen'], ['keygen', '--replace-header']):
        cmd_keygen(replace_header=len(args) == 2)
    elif args == ['restore']:
        cmd_restore()
    elif len(args) == 4 and args[0] == 'sign':
        cmd_sign(*args[1:])
    elif len(args) == 5 and args[0] == 'sign2':
        cmd_sign2(*args[1:])
    elif len(args) == 2 and args[0] == 'verify':
        cmd_verify(args[1])
    elif len(args) == 4 and args[0] == 'verify' and args[2] == '--pubkey':
        cmd_verify(args[1], args[3])
    elif args == ['pubkey']:
        pub = header_pubkey()
        print(f'key id {key_id(pub)}  public key {pub.hex()}' if pub else 'No public key header yet.')
    elif args == ['backup']:
        show_backup(load_seed())
    elif args == ['selftest']:
        print('Ed25519 self-test passed (RFC 8032 vectors)')
    else:
        print(__doc__)
        sys.exit(2)


if __name__ == '__main__':
    main()
