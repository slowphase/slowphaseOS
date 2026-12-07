#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace slowphase_menu {
// Stable names on disk; fixed storage avoids persistent String/vector allocations.
constexpr const char *NAMES[] = {"WiFi", "BLE", "RF", "NRF24", "LoRa", "FM", "IR",
    "Ethernet", "GPS", "RFID", "Files", "JS Interpreter", "Clock", "Others", "Wire Tools", "Config",
    "SSH", "Lab", "Vitals", "Power"}; // append only: saved orders store these ids
constexpr size_t NAME_COUNT=sizeof(NAMES)/sizeof(NAMES[0]);
constexpr size_t MAX_ITEMS=24;
static_assert(NAME_COUNT<=MAX_ITEMS,"Expand the bounded menu order storage");
inline int firstVisible(int selected, int count, int previous) {
    if (count<=3) return 0;
    int first=previous;
    if (selected<first) first=selected;
    if (selected>=first+3) first=selected-2;
    if (first<0) first=0;
    if (first>count-3) first=count-3;
    return first;
}
struct Order {
    uint8_t ids[MAX_ITEMS] = {};
    uint8_t count=0;
    void clear() { count=0; }
    void append(const char *name) {
        if (!name || count>=MAX_ITEMS) return;
        for (size_t id=0; id<NAME_COUNT; ++id) if (!strcmp(name,NAMES[id])) {
            for (size_t i=0;i<count;++i) if (ids[i]==id) return;
            ids[count++]=id; return;
        }
    }
    const char *name(size_t index) const {
        return index<count && ids[index]<NAME_COUNT ? NAMES[ids[index]] : "";
    }
    unsigned rank(const char *name) const {
        for (size_t i=0;i<count;++i) if (!strcmp(name,this->name(i))) return i;
        return MAX_ITEMS;
    }
    void move(size_t from, size_t to) {
        if (from>=count || to>=count || from==to) return;
        const uint8_t value=ids[from];
        if (from<to) for (size_t i=from;i<to;++i) ids[i]=ids[i+1];
        else for (size_t i=from;i>to;--i) ids[i]=ids[i-1];
        ids[to]=value;
    }
};
// Missing/new apps retain default relative order after saved apps; no app is dropped.
inline void indices(const Order &order, const char *const *names, size_t count, uint8_t *out) {
    for (size_t i=0;i<count;++i) {
        out[i]=i;
        size_t j=i;
        while (j && order.rank(names[out[j]])<order.rank(names[out[j-1]])) {
            const uint8_t previous=out[j-1];out[j-1]=out[j];out[j]=previous;--j;
        }
    }
}
} // namespace slowphase_menu
