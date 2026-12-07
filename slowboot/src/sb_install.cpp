// slowboot Stage 5: the installer. The only file in slowboot that writes the slowphaseOS slot
// (enforced by tests/slowboot/check_guards.py). Design: docs/SLOWBOOT.md, section 5.2.
// Called only after preflight() passed and the user confirmed on screen.
#include "sb_install.h"

#include "fw_sha256.h"
#include "fw_tx.h"
#include <esp_err.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#include <stdio.h>

namespace {
uint8_t buf[4096]; // off the stack (main task)

std::string failed(const char *what, esp_err_t e) {
    char b[96];
    snprintf(b, sizeof b, "%s failed (%s)", what, esp_err_to_name(e));
    return b;
}

const esp_partition_t *ota0Slot(const sb::FlashFacts &f) {
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
    return p && p->address == f.layout.ota0Addr ? p : nullptr;
}

bool otadataBlank() { // both sectors read back entirely 0xFF
    const esp_partition_t *d = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, nullptr);
    if (!d) return false;
    for (uint32_t off = 0; off < d->size; off += 512) {
        if (esp_partition_read(d, off, buf, 512) != ESP_OK) return false;
        for (int i = 0; i < 512; ++i) if (buf[i] != 0xFF) return false;
    }
    return true;
}

void record(FwFs &fs, sb::Phase phase, const fwstore::Manifest &m) { // advisory: a failed SD write is ignored
    sb::TxRecord t;
    t.phase = phase;
    t.sha256 = m.sha256;
    t.version = m.version;
    sb::writeTx(fs, t);
}
} // namespace

std::string sbActivate(FwFs &fs, const sb::FlashFacts &f, const fwstore::Manifest &m) {
    if (!f.layout.slowbootLayout) return "not the slowboot layout: nothing changed";
    const esp_partition_t *ota0 = ota0Slot(f);
    if (!ota0) return "slowphaseOS slot not found: nothing changed";
    const esp_err_t e = esp_ota_set_boot_partition(ota0); // also checks the image; state becomes NEW
    if (e != ESP_OK) return failed("activating", e);
    record(fs, sb::Phase::Activated, m);
    esp_restart(); // trial boot: slowphaseOS validates itself or the bootloader comes back here
    return "restart failed";
}

std::string sbInstall(FwFs &fs, const sb::FlashFacts &f, const fwstore::Manifest &m, const fwstore::Progress &progress) {
    if (!f.layout.slowbootLayout) return "not the slowboot layout: nothing written";
    const esp_partition_t *ota0 = ota0Slot(f);
    const esp_partition_t *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (!ota0 || !factory) return "slots not found: nothing written";
    if (m.size == 0 || m.size > ota0->size) return "the image does not fit: nothing written";
    auto file = fs.open(std::string(fwstore::ROOT) + "/" + m.file, false);
    if (!file) return "can't open the image on the SD card: nothing written";

    // 1. Boot selection cleared and both otadata sectors confirmed blank before any erase.
    if (!otadataBlank()) {
        const esp_err_t e = esp_ota_set_boot_partition(factory); // factory: erases otadata
        if (e != ESP_OK) { file->close(); return failed("clearing the boot selection", e) + ": nothing written"; }
        if (!otadataBlank()) { file->close(); return "the boot selection did not clear: nothing written"; }
    }
    record(fs, sb::Phase::Writing, m);

    // 2. Write exactly the image length into ota_0 only.
    esp_ota_handle_t h = 0;
    esp_err_t e = esp_ota_begin(ota0, m.size, &h);
    if (e != ESP_OK) { file->close(); return failed("erasing the slowphaseOS slot", e); }
    uint32_t done = 0;
    while (done < m.size) {
        const size_t want = m.size - done < sizeof buf ? m.size - done : sizeof buf;
        const size_t n = file->read(buf, want);
        if (n != want) { file->close(); esp_ota_abort(h); return "the SD card read failed during the write"; }
        e = esp_ota_write(h, buf, n);
        if (e != ESP_OK) { file->close(); esp_ota_abort(h); return failed("writing", e); }
        done += n;
        if (progress) progress(done, m.size, "Writing slowphaseOS");
    }
    file->close();
    e = esp_ota_end(h); // checks the image structure
    if (e != ESP_OK) return failed("finishing the write", e);

    // 3. Independent read-back over the authenticated length, compared with the signed record.
    FwSha256 sha;
    for (done = 0; done < m.size;) {
        const size_t n = m.size - done < sizeof buf ? m.size - done : sizeof buf;
        if (esp_partition_read(ota0, done, buf, n) != ESP_OK) return "the read-back failed: not activated";
        sha.update(buf, n);
        done += n;
        if (progress) progress(done, m.size, "Reading back");
    }
    uint8_t d[32];
    sha.finish(d);
    if (FwSha256::hex(d) != m.sha256) return "the read-back does not match the signed record: not activated";
    record(fs, sb::Phase::Written, m);

    // 4. Activate and restart into the trial boot.
    return sbActivate(fs, f, m);
}
