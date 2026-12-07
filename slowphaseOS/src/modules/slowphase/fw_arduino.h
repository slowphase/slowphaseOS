#pragma once

#include "fw_store.h"

// SD-card filesystem and running-firmware source for the firmware store.
class SdFwFs : public FwFs {
public:
    bool exists(const std::string &path) override;
    bool remove(const std::string &path) override;
    bool rename(const std::string &from, const std::string &to) override;
    bool mkdir(const std::string &path) override;
    std::unique_ptr<FwFile> open(const std::string &path, bool forWrite) override;
    int64_t size(const std::string &path) override;
    uint64_t freeBytes() override;
    std::vector<std::string> list(const std::string &dir) override;
};

// Reads the running app partition. Read-only: never writes flash.
class RunningFwSource : public FwSource {
public:
    RunningFwSource();
    uint32_t length() override { return _length; }
    uint32_t slotBytes() override { return _slot; }
    bool read(uint32_t offset, uint8_t *buf, size_t len) override;

private:
    const void *_partition = nullptr;
    uint32_t _length = 0, _slot = 0;
};

std::string fwNowString();
