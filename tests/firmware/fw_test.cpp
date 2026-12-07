// Host tests for the real slowphaseOS firmware checker, release signatures (Stage 2)
// and SD store, using an in-memory filesystem with simulated power loss at every step.
// The device verifier is fw_ed25519.cpp (small-stack, TweetNaCl-based). libssh's SUPERCOP
// reference code is linked here only as an independent signer to cross-check it.
#include "tests/firmware/test_support.h"

int main(int argc, char **argv) {
    // SHA-256 known answers
    assert(shaHex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    assert(shaHex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    std::string mil(1000000, 'a');
    assert(shaHex(mil) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    puts("PASS: SHA-256 known-answer vectors");

    // ---- Ed25519 (libssh ref code) against RFC 8032 section 7.1 ----
    struct V { const char *pk, *msg, *sig; } rfc[] = {
        {"d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
         "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"},
        {"3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
         "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"},
        {"fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
         "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a"},
    };
    for (auto &v : rfc) {
        std::string pk = unhex(v.pk), msg = unhex(v.msg), sg = unhex(v.sig);
        assert(fwsig::ed25519Verify((const uint8_t *)pk.data(), msg, (const uint8_t *)sg.data()) == 1);
        std::string m2 = msg + "x"; assert(fwsig::ed25519Verify((const uint8_t *)pk.data(), m2, (const uint8_t *)sg.data()) == 0);
        std::string s2 = sg; s2[10] ^= 1; assert(fwsig::ed25519Verify((const uint8_t *)pk.data(), msg, (const uint8_t *)s2.data()) == 0);
        std::string s3 = sg; s3[40] ^= 1; assert(fwsig::ed25519Verify((const uint8_t *)pk.data(), msg, (const uint8_t *)s3.data()) == 0);
        std::string p2 = pk; p2[3] ^= 1; assert(fwsig::ed25519Verify((const uint8_t *)p2.data(), msg, (const uint8_t *)sg.data()) == 0);
    }
    puts("PASS: Ed25519 verifier accepts RFC 8032 vectors and rejects altered message, R, S and public key");

    // SHA-512 known answers (FIPS 180-4 examples), including the one- and two-block tails
    auto sha512hex = [](const std::string &m) { uint8_t d[64]; fwSha512((const uint8_t *)m.data(), m.size(), d); std::string h; char b[3]; for (uint8_t c : d) { snprintf(b, 3, "%02x", c); h += b; } return h; };
    assert(sha512hex("") == "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e");
    assert(sha512hex("abc") == "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
    assert(sha512hex("abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu") ==
           "8e959b75dae313da8cf4f72814fc143f8f7779c6eb9f7fa17299aeadb6889018501d289e4900f7e4331b99dec4b5433ac7d329eeb6dd26545e96e55b874be909");
    for (size_t n : {111, 112, 127, 128, 129, 239, 240, 256}) { // every padding boundary vs libssh's independent SHA-512
        std::string m(n, 'q'); uint8_t a[64], b[64]; fwSha512((const uint8_t *)m.data(), n, a);
        SHA512CTX c = sha512_init(); sha512_update(c, m.data(), n); sha512_final(b, c); assert(memcmp(a, b, 64) == 0);
    }
    puts("PASS: SHA-512 known answers and every padding boundary");

    // ---- Python signer (tools/slowsign.py) and C agree byte for byte ----
    TestKey tk(unhex("b420460f452e285a386d5fd25897225e5c8e0c0a1ea8a74fefd7c9e3eedca70c"));
    assert(std::string((char *)tk.pk, 32) == unhex("7fc9d0f4f8de4785a2f3a4d039ae8f8276fceefc25475872b2b7708d1b772be5"));
    assert(fwsig::keyId(tk.pk) == "23cdadc60ffc4ad1");
    const std::string pySig = "slowphase-sig=1\nkey=23cdadc60ffc4ad1\nsha256="
        "abababababababababababababababababababababababababababababababab\nversion=9.9.9\nsize=4242\nsig="
        "c8e5bff5cd50c9936fb3d79f547533942860bb20789061e091daaba76588f0e899fb8b49210d85040fe3c30a2643bce5b51aca8477daf06ee0003e2850308a04\nend=1\n";
    std::string sha64; for (int i = 0; i < 32; ++i) sha64 += "ab";
    assert(fwsig::check(pySig, tk.pk, sha64, "9.9.9", 4242) == fwsig::Status::Valid);
    assert(tk.sigText(sha64, "9.9.9", 4242) == pySig); // deterministic Ed25519: identical signature
    assert(fwsig::check(pySig, tk.pk, sha64, "9.9.8", 4242) == fwsig::Status::Mismatch);
    assert(fwsig::check(pySig, tk.pk, sha64, "9.9.9", 4243) == fwsig::Status::Mismatch);
    std::string other = sha64; other[0] = 'c'; assert(fwsig::check(pySig, tk.pk, other, "9.9.9", 4242) == fwsig::Status::Mismatch);
    TestKey stranger(std::string(32, '\x42'));
    assert(fwsig::check(pySig, stranger.pk, sha64, "9.9.9", 4242) == fwsig::Status::WrongKey);
    // A stranger who copies our key id still cannot produce a valid signature
    assert(fwsig::check(stranger.sigText(sha64, "9.9.9", 4242, tk.pk), tk.pk, sha64, "9.9.9", 4242) == fwsig::Status::BadSignature);
    std::string tampered = pySig; size_t at = tampered.find("\nsig=") + 20; tampered[at] = tampered[at] == '0' ? '1' : '0';
    assert(fwsig::check(tampered, tk.pk, sha64, "9.9.9", 4242) == fwsig::Status::BadSignature);
    assert(fwsig::check("", tk.pk, sha64, "9.9.9", 4242) == fwsig::Status::Missing);
    for (std::string bad : {pySig.substr(0, pySig.size() - 6), pySig + "extra=1\n", std::string(pySig).replace(0, 15, "slowphase-sig=2"),
                            std::string(pySig).replace(pySig.find("\nsig=c8"), 7, "\nsig=C8"), std::string(pySig).replace(pySig.find("size=4242"), 9, "size=42x2")}) {
        assert(fwsig::check(bad, tk.pk, sha64, "9.9.9", 4242) == fwsig::Status::Malformed);
    }
    // 1000 signatures from libssh's independent signer: all verify, any single bit flip fails
    {
        unsigned seed = 99;
        for (int i = 0; i < 1000; ++i) {
            std::string sk(32, 0); for (auto &c : sk) { seed = seed * 1103515245 + 12345; c = (char)(seed >> 16); }
            TestKey k(sk);
            std::string msg(i % 300, 0); for (auto &c : msg) { seed = seed * 1103515245 + 12345; c = (char)(seed >> 16); }
            std::vector<uint8_t> sm(msg.size() + 64); uint64_t smlen = 0;
            crypto_sign_ed25519(sm.data(), &smlen, (const uint8_t *)msg.data(), msg.size(), k.sk);
            assert(fwEd25519Verify(k.pk, (const uint8_t *)msg.data(), msg.size(), sm.data()));
            sm[(seed >> 8) % 64] ^= (uint8_t)(1u << (seed % 8));
            assert(!fwEd25519Verify(k.pk, (const uint8_t *)msg.data(), msg.size(), sm.data()));
        }
        // Non-canonical S (S + L verifies in lax implementations) is refused, as RFC 8032 requires
        std::string pk = unhex(rfc[0].pk), sg = unhex(rfc[0].sig);
        unsigned carry = 0;
        for (int i = 0; i < 32; ++i) { unsigned v = (uint8_t)sg[32 + i] + L[i] + carry; sg[32 + i] = (char)v; carry = v >> 8; }
        assert(!fwEd25519Verify((const uint8_t *)pk.data(), nullptr, 0, (const uint8_t *)sg.data()));
        std::string big(FW_ED25519_MAX_MESSAGE + 1, 'x'); // over-long messages are refused, never overflow
        assert(!fwEd25519Verify((const uint8_t *)pk.data(), (const uint8_t *)big.data(), big.size(), (const uint8_t *)unhex(rfc[0].sig).data()));
    }
    puts("PASS: 1000 independently signed messages verify and every bit-flipped one fails; non-canonical S and over-long input refused");
    puts("PASS: Python signer and device verifier agree; wrong key, other image/version/size, forged, tampered and malformed signatures refused");

    // No release key configured: nothing can be staged
    {
        MemFs fs; std::string g = makeImage("0.0.16", 50000);
        fs.files[INCOMING_BIN] = g; fs.files[INCOMING_SHA] = shaHex(g); fs.files[INCOMING_SIG] = tk.sigText(shaHex(g), "0.0.16", g.size());
        assert(!checkIncoming(fs, 0x600000).ok && !stageIncoming(fs, 0x600000, "t").ok && !fs.exists(manifestPath(Slot::Staged)));
    }
    setReleaseKey(tk.pk);
    releaseKeyForTests = &tk;
    puts("PASS: a build without a release key refuses to stage anything");

    const uint32_t SLOT = 0x600000;
    // Real build artefact (optional): the freshly built slowphaseOS.bin, its SHA-256 and version
    if (argc > 3) {
        std::ifstream f(argv[1], std::ios::binary); std::stringstream ss; ss << f.rdbuf(); std::string real = ss.str();
        auto r = check(real, 0x6D0000, 4096);
        assert(r.structureOk && r.identityOk && r.ok && r.imageBytes == real.size());
        assert(r.fileSha256 == argv[2] && r.name == "slowphaseOS" && r.version == argv[3]);
        std::string bad = real; bad[real.size() / 3] ^= 1;
        assert(!check(bad, 0x6D0000).structureOk);
        puts("PASS: the real build parses as a valid ESP32-S3 slowphaseOS image with the expected identity, version and SHA-256; a one-bit change is refused");
    }
    // Synthetic images exercise every check (chunk sizes vary to cross boundaries)
    std::string good = makeImage("0.0.14", 300000);
    for (size_t chunk : {(size_t)1, (size_t)7, (size_t)4096, (size_t)65536, (size_t)(1u << 20)}) { auto r = check(good, SLOT, chunk); assert(r.ok && r.version == "0.0.14" && r.name == "slowphaseOS"); }
    std::string flipped = good; flipped[5000] ^= 0x10; assert(!check(flipped, SLOT).ok);
    assert(check(good.substr(0, good.size() - 1), SLOT).error.find("truncated") != std::string::npos);
    assert(check(good + "x", SLOT).error.find("extra data") != std::string::npos);
    assert(check(makeImage("0.0.14", 300000, true, 5), SLOT).error.find("ESP32-S3") != std::string::npos);
    assert(check(makeImage("0.0.14", 300000, false), SLOT).error.find("identity") != std::string::npos);
    assert(check(good, 200000).error.find("larger") != std::string::npos || !check(good, 200000).ok);
    std::string notesp = good; notesp[0] = 0; assert(check(notesp, SLOT).error.find("magic") != std::string::npos);
    puts("PASS: corrupt byte, truncated, trailing data, wrong chip, bad magic, no marker and oversized are all refused");

    // Manifest v1 round trip and strictness
    Manifest m; m.file = "images/0123456789abcdef.bin"; m.version = "0.0.14"; m.size = 123; m.sha256 = shaHex("x");
    m.identity = "slowphaseOS"; m.structure = "ok"; m.source = "sd-incoming"; m.created = "2026-12-05T19:30";
    Manifest back; assert(parseManifest(formatManifest(m), back) && back.version == "0.0.14" && back.authenticated == "no");
    assert(!parseManifest(formatManifest(m).substr(0, 40), back));          // truncated (no end=1)
    std::string v2 = formatManifest(m); v2.replace(19, 1, "2"); assert(!parseManifest(v2, back)); // future format refused
    std::string extra = formatManifest(m); extra.insert(extra.find("end=1"), "future_key=1\n"); assert(parseManifest(extra, back));
    std::string evil = formatManifest(m); evil.replace(evil.find("images/"), 7, "images/../"); assert(!parseManifest(evil, back));
    puts("PASS: manifest v1 round-trips; truncated, future-format and path-escaping manifests refused; unknown keys tolerated");

    // Staging: happy path, wrong .sha256, low space, discard
    {
        MemFs fs; putIncoming(fs, good, shaHex(good) + "  slowphaseOS.bin\n");
        size_t before = fs.files.size();
        auto chk = checkIncoming(fs, SLOT); assert(chk.ok && chk.report.version == "0.0.14" && fs.files.size() == before);
        auto r = stageIncoming(fs, SLOT, "t1"); assert(r.ok && r.manifest.authenticated == "yes" && r.sig == fwsig::Status::Valid);
        Manifest s; assert(readSlot(fs, Slot::Staged, s) && verifySlotImage(fs, Slot::Staged) && s.version == "0.0.14");
        assert(s.authenticated == "yes" && s.keyId == fwsig::keyId(tk.pk) && manifestSignature(s) == fwsig::Status::Valid);
        assert(r.message.find("authenticated") != std::string::npos && r.message.find("NOT") == std::string::npos);
        MemFs fs2; putIncoming(fs2, good, std::string(64, 'a')); assert(!checkIncoming(fs2, SLOT).ok); assert(!stageIncoming(fs2, SLOT, "t").ok && !fs2.exists(manifestPath(Slot::Staged)));
        MemFs fs3; fs3.capacity = good.size() * 2; putIncoming(fs3, good, shaHex(good));
        auto low = stageIncoming(fs3, SLOT, "t"); assert(!low.ok && low.message.find("SD space") != std::string::npos);
        auto d = discardStaged(fs); assert(d.ok && !fs.exists(manifestPath(Slot::Staged)) && fs.list(std::string(ROOT) + "/images").empty());
        assert(!discardStaged(fs).ok);
        // Restaging over an existing staged update keeps the old one until the new one commits
        putIncoming(fs, good, shaHex(good)); assert(stageIncoming(fs, SLOT, "t").ok);
        std::string newer = makeImage("0.0.15", 300000, true, 9, 7); putIncoming(fs, newer, shaHex(newer));
        assert(stageIncoming(fs, SLOT, "t").ok && readSlot(fs, Slot::Staged, s) && s.version == "0.0.15");
        assert(fs.list(std::string(ROOT) + "/images").size() == 1);
    }
    puts("PASS: check-only writes nothing; staging verifies .sha256 and image, refuses low space, discard works, restage replaces only on commit");

    // Stage 2: staging requires your signature
    {
        std::string g = makeImage("0.0.16", 300000, true, 9, 11);
        MemFs fs; putIncoming(fs, g, shaHex(g), false);
        auto c = checkIncoming(fs, SLOT); assert(!c.ok && c.sig == fwsig::Status::Missing && c.report.ok);
        auto r = stageIncoming(fs, SLOT, "t"); assert(!r.ok && r.sig == fwsig::Status::Missing && !fs.exists(manifestPath(Slot::Staged)));
        assert(fs.list(std::string(ROOT) + "/images").empty()); // the temporary copy is cleaned up
        fs.files[INCOMING_SIG] = stranger.sigText(shaHex(g), "0.0.16", g.size());
        assert(stageIncoming(fs, SLOT, "t").sig == fwsig::Status::WrongKey);
        std::string g2 = makeImage("0.0.16", 300000, true, 9, 12); // a different image with the first one's signature
        fs.files[INCOMING_SIG] = tk.sigText(shaHex(g), "0.0.16", g.size());
        fs.files[INCOMING_BIN] = g2; fs.files[INCOMING_SHA] = shaHex(g2);
        assert(stageIncoming(fs, SLOT, "t").sig == fwsig::Status::Mismatch && !fs.exists(manifestPath(Slot::Staged)));
        // Manifest signature survives the round trip and detects tampering
        putIncoming(fs, g, shaHex(g)); assert(stageIncoming(fs, SLOT, "t").ok);
        std::string text = fs.files[manifestPath(Slot::Staged)];
        Manifest m2; assert(parseManifest(text, m2) && manifestSignature(m2) == fwsig::Status::Valid);
        m2.version = "0.0.99"; assert(manifestSignature(m2) == fwsig::Status::Mismatch || manifestSignature(m2) == fwsig::Status::BadSignature);
        std::string noSig = text; size_t sp = noSig.find("\nsig=") + 1; noSig.erase(sp, noSig.find('\n', sp) - sp + 1);
        assert(!parseManifest(noSig, m2)); // "authenticated=yes" without a signature is refused
        std::string forged = text; size_t at = forged.find("\nsig=") + 10; forged[at] = forged[at] == '0' ? '1' : '0';
        assert(parseManifest(forged, m2) && manifestSignature(m2) == fwsig::Status::BadSignature);
    }
    puts("PASS: unsigned, stranger-signed and signature-swapped updates are refused; manifest signatures re-verify and catch tampering");

    // Format 2 signatures (.sig2): strict parsing and every refusal reason
    {
        std::string g = makeImage("0.0.17", 300000, true, 9, 21); const std::string sh = shaHex(g);
        const fwsig::Expect2 ex{"slowphaseOS", 0x6E0000};
        const std::string ok2 = tk.sig2Text(sh, "0.0.17", g.size());
        fwsig::Signature2 p2; assert(fwsig::parse2(ok2, p2) && p2.slotMin == fwsig::slotMinFor(g.size()) && p2.protocol == 1);
        assert(fwsig::check2(ok2, tk.pk, ex, sh, "0.0.17", g.size()) == fwsig::Status::Valid);
        assert(fwsig::check2(tk.sig2Text(sh, "0.0.17", g.size(), "slowboot"), tk.pk, ex, sh, "0.0.17", g.size()) == fwsig::Status::WrongType);
        assert(fwsig::check2(tk.sig2Text(sh, "0.0.17", g.size(), "slowphaseOS", "cardputer"), tk.pk, ex, sh, "0.0.17", g.size()) == fwsig::Status::WrongTarget);
        assert(fwsig::check2(tk.sig2Text(sh, "0.0.17", g.size(), "slowphaseOS", fwsig::TARGET, 2), tk.pk, ex, sh, "0.0.17", g.size()) == fwsig::Status::BadProtocol);
        assert(fwsig::check2(ok2, tk.pk, {"slowphaseOS", 0x40000}, sh, "0.0.17", g.size()) == fwsig::Status::TooLarge);
        assert(fwsig::check2(ok2, tk.pk, ex, sh, "0.0.18", g.size()) == fwsig::Status::Mismatch);
        assert(fwsig::check2(ok2, stranger.pk, ex, sh, "0.0.17", g.size()) == fwsig::Status::WrongKey);
        std::string forged = ok2; forged.replace(forged.find("type=slowphaseOS"), 16, "type=slowboot00X"); // claim changed, signature kept
        assert(fwsig::check2(forged, tk.pk, ex, sh, "0.0.17", g.size()) != fwsig::Status::Valid);
        std::string t2 = ok2; size_t at = t2.find("\nsig=") + 30; t2[at] = t2[at] == '0' ? '1' : '0';
        assert(fwsig::check2(t2, tk.pk, ex, sh, "0.0.17", g.size()) == fwsig::Status::BadSignature);
        for (std::string bad : {ok2 + "x=1\n", std::string(ok2).replace(0, 15, "slowphase-sig=1"), ok2.substr(0, ok2.size() - 6),
                                std::string(ok2).replace(ok2.find("chip="), 5, "chop=")}) {
            assert(fwsig::check2(bad, tk.pk, ex, sh, "0.0.17", g.size()) == fwsig::Status::Malformed);
        }
        std::string swapped = ok2; // fields out of order are refused
        const size_t c = swapped.find("chip="), fl = swapped.find("flash=");
        const std::string chipLine = swapped.substr(c, fl - c); swapped.erase(c, fl - c); swapped.insert(swapped.find("protocol="), chipLine);
        assert(fwsig::check2(swapped, tk.pk, ex, sh, "0.0.17", g.size()) == fwsig::Status::Malformed);
        // Python signer and C agree on format 2 too (message layout is byte-identical)
        fwsig::Signature2 q; assert(fwsig::parse2(ok2, q) && fwsig::format2(q) == ok2);
        std::string sha64b; for (int i = 0; i < 32; ++i) sha64b += "ab";
        const std::string pySig2 = "slowphase-sig=2\nkey=23cdadc60ffc4ad1\ntype=slowphaseOS\ntarget=cardputer-adv\nchip=esp32s3\nflash=8MB\nprotocol=1\nslot-min=65536\nsha256=abababababababababababababababababababababababababababababababab\nversion=9.9.9\nsize=4242\nsig=0b639455bd235c9cc624c74253ad5393bc09e143ea7c6c4eb63aabd5407209704d3ab5f09fb220fbe329d131dd92dcb133f9656d9f9af0a05c472b39f5e6cc08\nend=1\n"; // from tools/slowsign.py with the test key
        assert(tk.sig2Text(sha64b, "9.9.9", 4242) == pySig2);
        assert(fwsig::check2(pySig2, tk.pk, {"slowphaseOS", 0x10000}, sha64b, "9.9.9", 4242) == fwsig::Status::Valid);
    }
    puts("PASS: format 2 signatures: wrong type, target, protocol, size, key, version, forged claims, tampering and malformed files refused");

    // .sig2 kept beside staged and known-good images for slowboot; garbage-collected with them
    {
        MemFs fs; std::string g = makeImage("0.0.17", 300000, true, 9, 22);
        putIncoming(fs, g, shaHex(g), true, true);
        auto r = stageIncoming(fs, SLOT, "t"); assert(r.ok && r.sig2 == fwsig::Status::Valid);
        Manifest st; assert(readSlot(fs, Slot::Staged, st) && fs.exists(sig2PathFor(st.sha256)));
        assert(imageSignature2(fs, st, "slowphaseOS", SLOT) == fwsig::Status::Valid);
        assert(imageSignature2(fs, st, "slowboot", SLOT) == fwsig::Status::WrongType);
        collectGarbage(fs); assert(fs.exists(sig2PathFor(st.sha256)));
        assert(discardStaged(fs).ok && !fs.exists(sig2PathFor(st.sha256))); // removed with its image
        // staging without .sig2 still works but says slowboot cannot install it
        putIncoming(fs, g, shaHex(g), true, false);
        auto r2 = stageIncoming(fs, SLOT, "t"); assert(r2.ok && r2.sig2 == fwsig::Status::Missing && r2.message.find("no slowboot signature") != std::string::npos);
        // a known-good saved before .sig2 existed gets it added on the next save
        MemSource run(g, SLOT);
        putIncoming(fs, g, shaHex(g), true, false);
        assert(saveRunningAsKnownGood(fs, run, "t").ok);
        Manifest kg; assert(readSlot(fs, Slot::Current, kg) && kg.authenticated == "yes" && !fs.exists(sig2PathFor(kg.sha256)));
        putIncoming(fs, g, shaHex(g), true, true);
        auto up = saveRunningAsKnownGood(fs, run, "t"); assert(up.ok && up.sig2 == fwsig::Status::Valid && fs.exists(sig2PathFor(kg.sha256)));
        // a .sig2 for a different image is never kept
        std::string other = makeImage("0.0.17", 300000, true, 9, 23);
        fs.files[INCOMING_SIG2] = tk.sig2Text(shaHex(other), "0.0.17", other.size());
        putIncoming(fs, g, shaHex(g), true, false); fs.files[INCOMING_SIG2] = tk.sig2Text(shaHex(other), "0.0.17", other.size());
        auto r3 = stageIncoming(fs, SLOT, "t"); assert(r3.ok && r3.sig2 == fwsig::Status::Mismatch);
    }
    puts("PASS: format 2 signatures are kept beside staged and known-good images, added later when missing, and removed with their image");

    // Known-good: explicit save, rotation, no change when already known-good
    {
        MemFs fs; MemSource a(makeImage("0.0.14", 300000, true, 9, 3), SLOT);
        assert(saveRunningAsKnownGood(fs, a, "t").ok && validKnownGood(fs) == 1);
        auto again = saveRunningAsKnownGood(fs, a, "t"); assert(again.ok && again.message.find("already") != std::string::npos);
        MemSource b(makeImage("0.0.15", 300000, true, 9, 4), SLOT);
        assert(saveRunningAsKnownGood(fs, b, "t").ok);
        Manifest c, p; assert(readSlot(fs, Slot::Current, c) && c.version == "0.0.15" && c.knownGood == "yes");
        assert(readSlot(fs, Slot::Previous, p) && p.version == "0.0.14" && validKnownGood(fs) == 2);
        MemSource old(makeImage("0.0.13", 300000, false), SLOT);
        assert(!saveRunningAsKnownGood(fs, old, "t").ok && readSlot(fs, Slot::Current, c) && c.version == "0.0.15");
        assert(hashRunning(b) == shaHex(b.img));
        assert(c.authenticated == "no"); // no .sig in incoming/
        // Upload the matching .sig and save again: same record upgraded in place, no rotation
        putIncoming(fs, b.img, shaHex(b.img));
        auto up = saveRunningAsKnownGood(fs, b, "t"); assert(up.ok && up.message.find("now marked authenticated") != std::string::npos);
        assert(readSlot(fs, Slot::Current, c) && c.version == "0.0.15" && c.authenticated == "yes" && manifestSignature(c) == fwsig::Status::Valid);
        assert(readSlot(fs, Slot::Previous, p) && p.version == "0.0.14" && validKnownGood(fs) == 2);
        assert(saveRunningAsKnownGood(fs, b, "t").message.find("already") != std::string::npos);
        // A new running image saved with its signature is authenticated straight away
        MemSource d(makeImage("0.0.16", 300000, true, 9, 13), SLOT);
        putIncoming(fs, d.img, shaHex(d.img));
        auto sd = saveRunningAsKnownGood(fs, d, "t"); assert(sd.ok && sd.manifest.authenticated == "yes");
        // The .sig of a different image does not authenticate the running one
        MemSource e(makeImage("0.0.17", 300000, true, 9, 14), SLOT);
        auto se = saveRunningAsKnownGood(fs, e, "t"); assert(se.ok && se.manifest.authenticated == "no" && se.sig == fwsig::Status::Mismatch);
    }
    puts("PASS: known-good only changes on explicit save; rotation keeps previous; identity required; signature upgrade happens in place");

    // Power loss at every single mutating step of a rotation and of a restage
    int rotationCuts = 0, stageCuts = 0;
    for (long cut = 0;; ++cut) {
        MemFs fs; MemSource a(makeImage("0.0.14", 120000, true, 9, 3), SLOT), b{makeImage("0.0.15", 120000, true, 9, 4), SLOT};
        assert(saveRunningAsKnownGood(fs, a, "t").ok);
        fs.crashAfter = cut; fs.steps = 0;
        bool crashed = false;
        try { saveRunningAsKnownGood(fs, b, "t"); } catch (Crash &) { crashed = true; }
        fs.crashAfter = -1;
        collectGarbage(fs); // next boot/menu visit
        assert(validKnownGood(fs) >= 1); // never lose the last valid known-good
        Manifest c; assert(readSlot(fs, Slot::Current, c) || readSlot(fs, Slot::Previous, c));
        if (!crashed) break;
        ++rotationCuts;
    }
    for (long cut = 0;; ++cut) {
        MemFs fs; std::string g1 = makeImage("0.0.14", 120000, true, 9, 5), g2 = makeImage("0.0.15", 120000, true, 9, 6);
        putIncoming(fs, g1, shaHex(g1)); assert(stageIncoming(fs, SLOT, "t").ok);
        putIncoming(fs, g2, shaHex(g2));
        fs.crashAfter = cut; fs.steps = 0;
        bool crashed = false;
        try { stageIncoming(fs, SLOT, "t"); } catch (Crash &) { crashed = true; }
        fs.crashAfter = -1;
        collectGarbage(fs);
        Manifest s;
        if (readSlot(fs, Slot::Staged, s)) assert(verifySlotImage(fs, Slot::Staged) && (s.version == "0.0.14" || s.version == "0.0.15"));
        for (auto &n : fs.list(std::string(ROOT) + "/images")) assert(n.find(".tmp") == std::string::npos);
        if (!crashed) break;
        ++stageCuts;
    }
    int upgradeCuts = 0;
    for (long cut = 0;; ++cut) {
        MemFs fs; MemSource a(makeImage("0.0.16", 120000, true, 9, 8), SLOT);
        assert(saveRunningAsKnownGood(fs, a, "t").ok);
        putIncoming(fs, a.img, shaHex(a.img));
        fs.crashAfter = cut; fs.steps = 0;
        bool crashed = false;
        try { saveRunningAsKnownGood(fs, a, "t"); } catch (Crash &) { crashed = true; }
        fs.crashAfter = -1;
        collectGarbage(fs);
        Manifest c; assert(readSlot(fs, Slot::Current, c) && verifySlotImage(fs, Slot::Current) && c.version == "0.0.16");
        if (!crashed) { assert(c.authenticated == "yes"); break; }
        ++upgradeCuts;
    }
    printf("PASS: power cut at each of %d rotation, %d staging and %d signature-upgrade steps never leaves a corrupt or missing known-good, and a staged manifest always matches its image\n",
           rotationCuts, stageCuts, upgradeCuts);
}
