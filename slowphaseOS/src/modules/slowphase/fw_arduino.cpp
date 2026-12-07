#include "fw_arduino.h"

#include <Arduino.h>
#include <SD.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <time.h>

namespace {
class SdFile : public FwFile {
public:
    explicit SdFile(File f) : _f(f) {}
    ~SdFile() override { close(); }
    size_t read(uint8_t *buf, size_t len) override { return _f ? _f.read(buf, len) : 0; }
    size_t write(const uint8_t *buf, size_t len) override { return _f ? _f.write(buf, len) : 0; }
    void close() override {
        if (_f) _f.close();
    }

private:
    File _f;
};
} // namespace

bool SdFwFs::exists(const std::string &p) { return SD.exists(p.c_str()); }
bool SdFwFs::remove(const std::string &p) { return SD.exists(p.c_str()) && SD.remove(p.c_str()); }
bool SdFwFs::rename(const std::string &a, const std::string &b) {
    return SD.exists(a.c_str()) && !SD.exists(b.c_str()) && SD.rename(a.c_str(), b.c_str());
}
bool SdFwFs::mkdir(const std::string &p) { return SD.mkdir(p.c_str()); }
std::unique_ptr<FwFile> SdFwFs::open(const std::string &p, bool w) {
    File f = SD.open(p.c_str(), w ? FILE_WRITE : FILE_READ);
    if (!f || f.isDirectory()) return nullptr;
    return std::unique_ptr<FwFile>(new SdFile(f));
}
int64_t SdFwFs::size(const std::string &p) {
    File f = SD.open(p.c_str(), FILE_READ);
    if (!f || f.isDirectory()) return -1;
    const int64_t s = f.size();
    f.close();
    return s;
}
uint64_t SdFwFs::freeBytes() {
    const uint64_t total = SD.totalBytes(), used = SD.usedBytes();
    return total > used ? total - used : 0;
}
std::vector<std::string> SdFwFs::list(const std::string &dir) {
    std::vector<std::string> names;
    File d = SD.open(dir.c_str());
    if (!d || !d.isDirectory()) return names;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        if (!f.isDirectory()) {
            std::string n = f.name();
            const size_t slash = n.rfind('/');
            names.push_back(slash == std::string::npos ? n : n.substr(slash + 1));
        }
        f.close();
    }
    d.close();
    return names;
}

RunningFwSource::RunningFwSource() {
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running) return;
    _partition = running;
    _slot = running->size;
    const esp_partition_pos_t pos = {.offset = running->address, .size = running->size};
    esp_image_metadata_t meta = {};
    if (esp_image_get_metadata(&pos, &meta) == ESP_OK && meta.image_len > 0 && meta.image_len <= _slot)
        _length = meta.image_len;
}

bool RunningFwSource::read(uint32_t offset, uint8_t *buf, size_t len) {
    if (!_partition || offset + len > _length) return false;
    return esp_partition_read(static_cast<const esp_partition_t *>(_partition), offset, buf, len) == ESP_OK;
}

std::string fwNowString() {
    char b[32];
    const time_t now = time(nullptr);
    if (now > 1700000000) {
        struct tm t;
        localtime_r(&now, &t);
        strftime(b, sizeof(b), "%Y-%m-%dT%H:%M:%S", &t);
    } else {
        snprintf(b, sizeof(b), "uptime-%lus", (unsigned long)(millis() / 1000));
    }
    return b;
}
