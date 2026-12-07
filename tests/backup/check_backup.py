"""Run real save/copy function bodies with in-memory filesystem and allocator faults."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]

def body(path, signature, next_marker):
    text = (root / path).read_text()
    start = text.index(signature)
    return text[start:text.index(next_marker, start)]

copy = body('slowphaseOS/src/core/sd_functions.cpp', 'bool copyToFs(', '\n/***************************************************************************************')
save = body('slowphaseOS/src/core/config.cpp', 'void BruceConfig::saveFile()', '\nvoid BruceConfig::factoryReset()')
credential = body('slowphaseOS/src/core/config.cpp', 'void BruceConfig::addWifiCredential(', '\nString BruceConfig::getWifiPassword(')
harness = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>
using std::size_t;
struct String : std::string {
    using std::string::string;
    String(std::string s) : std::string(std::move(s)) {}
    int lastIndexOf(char c) const { auto i=rfind(c); return i==npos ? -1 : static_cast<int>(i); }
    String substring(size_t pos) const { return substr(pos); }
    bool startsWith(const char* prefix) const { return rfind(prefix,0)==0; }
};
constexpr int FILE_READ=0, FILE_WRITE=1;
int activeJson=0, openHandles=0, outstandingBuffers=0, reads=0, writes=0, backups=0;
bool allocationFails=false, destFails=false, sourceFails=false, configOpenFails=false;
bool shortRead=false, shortWrite=false, sdOK=true, fsOK=true, sdcardMounted=true;
std::vector<std::string> events;
struct Store { std::map<std::string,std::string> files; bool isSd=false; };
struct Handle {
    std::shared_ptr<Store> store;
    std::string path;
    size_t cursor=0;
    bool open=true, writing=false;
    Handle(std::shared_ptr<Store> s,std::string p,bool w) : store(s),path(p),writing(w) { ++openHandles; }
    void close() { if(open) { open=false; --openHandles; } }
    ~Handle() { close(); }
};
struct File {
    std::shared_ptr<Handle> h;
    File()=default;
    explicit File(std::shared_ptr<Handle> p):h(p){}
    explicit operator bool() const { return h && h->open; }
    void close() { if(h) h->close(); }
    int size() { assert(*this); return h->store->files[h->path].size(); }
    size_t read(uint8_t* buffer,size_t n) {
        assert(*this && buffer); ++reads;
        auto &data=h->store->files[h->path];
        auto left=data.size()-h->cursor;
        if(shortRead && h->cursor>0) return 0;
        auto count=std::min(left,n);
        std::copy_n(data.data()+h->cursor,count,buffer); h->cursor+=count; return count;
    }
    size_t write(const uint8_t* buffer,size_t n) {
        assert(*this && buffer); ++writes;
        auto count=shortWrite && n ? n-1:n;
        h->store->files[h->path].append(reinterpret_cast<const char*>(buffer),count); return count;
    }
};
struct FS {
    std::shared_ptr<Store> store=std::make_shared<Store>();
    File open(String path,int mode) {
        if(mode==FILE_READ) {
            if(sourceFails || !store->files.count(path)) return {};
        } else {
            if((store->isSd && destFails) || (!store->isSd && configOpenFails)) return {};
            events.push_back(store->isSd ? "SD open-write":"config open-write");
            if(store->isSd) { assert(activeJson==0); ++backups; }
            store->files[path].clear();
        }
        return File(std::make_shared<Handle>(store,path,mode==FILE_WRITE));
    }
    size_t totalBytes() { return 1000000; }
    size_t usedBytes() { return 0; }
} LittleFS,SD;
bool setupSdCard() { assert(activeJson==0); return sdOK; }
bool setupLittleFS() { return fsOK; }
void displayError(const char*,bool){}
struct { void println(const char*){} } Serial;
struct { template<class... T> void drawArc(T...){} } tft;
int tftWidth=240,tftHeight=135,ALCOLOR=0;
void* testMalloc(size_t n) { events.push_back("alloc"); if(allocationFails) return nullptr; ++outstandingBuffers; return std::malloc(n); }
void testFree(void* p) { if(p) --outstandingBuffers; std::free(p); }
struct JsonDocument {
    std::string bytes;
    explicit JsonDocument(std::string s):bytes(s){++activeJson;events.push_back("JSON create");}
    ~JsonDocument(){--activeJson;events.push_back("JSON destroy");}
};
struct BruceConfig {
    int bgColor=0;
    String filepath="/bruce.conf";
    std::map<String,String> wifi;
    JsonDocument toJson() const {
        std::string contents="{settings-retained:";
        for(auto &pair:wifi) contents+=pair.first+"="+pair.second+";";
        contents+="}";
        return JsonDocument(contents);
    }
    void saveFile();
    void addWifiCredential(const String&,const String&);
} bruceConfig;
size_t serializeJsonPretty(const JsonDocument &doc,File &file) {
    assert(activeJson==1);
    return file.write(reinterpret_cast<const uint8_t*>(doc.bytes.data()),doc.bytes.size());
}
template<class T> size_t serializeJsonPretty(const JsonDocument &doc,T&) { assert(activeJson==1); return doc.bytes.size(); }
#define log_e(...) ((void)0)
#define log_i(...) ((void)0)
#define RAM_LOG(stage) events.push_back(stage)
'''
main = r'''
void reset() {
    assert(openHandles==0 && outstandingBuffers==0 && activeJson==0);
    LittleFS.store->files.clear(); SD.store->files.clear(); SD.store->isSd=true;
    allocationFails=destFails=sourceFails=configOpenFails=shortRead=shortWrite=false;
    sdOK=fsOK=sdcardMounted=true;
    reads=writes=backups=0; events.clear();
    bruceConfig.wifi.clear();
}
void closed() { assert(openHandles==0 && outstandingBuffers==0 && activeJson==0); }
void seed() { LittleFS.store->files["/source"]=std::string(2500,'x'); SD.store->files["/source"]="old backup"; }
int main() {
    reset(); seed(); assert(copyToFs(LittleFS,SD,"/source",false));
    assert(SD.store->files["/source"]==std::string(2500,'x')); closed();
    assert(std::find(events.begin(),events.end(),"alloc")<std::find(events.begin(),events.end(),"SD open-write"));
    reset(); seed(); allocationFails=true; assert(!copyToFs(LittleFS,SD,"/source",false));
    assert(SD.store->files["/source"]=="old backup" && reads==0 && writes==0 && backups==0); closed();
    reset(); seed(); destFails=true; assert(!copyToFs(LittleFS,SD,"/source",false)); closed();
    reset(); seed(); sourceFails=true; assert(!copyToFs(LittleFS,SD,"/source",false)); closed();
    reset(); seed(); shortWrite=true; assert(!copyToFs(LittleFS,SD,"/source",false)); closed();
    reset(); seed(); shortRead=true; assert(!copyToFs(LittleFS,SD,"/source",false)); closed();
    reset(); sdcardMounted=false; sdOK=false; assert(!copyToFs(LittleFS,SD,"/source",false)); closed();
    reset(); fsOK=false; assert(!copyToFs(LittleFS,SD,"/source",false)); closed();
    reset(); bruceConfig.addWifiCredential("network","first"); closed();
    assert(SD.store->files["/bruce.conf"]==LittleFS.store->files["/bruce.conf"]);
    assert(LittleFS.store->files["/bruce.conf"]=="{settings-retained:network=first;}");
    assert(std::find(events.begin(),events.end(),"JSON destroy")<std::find(events.begin(),events.end(),"SD open-write"));
    bruceConfig.addWifiCredential("network","changed"); closed();
    assert(LittleFS.store->files["/bruce.conf"]=="{settings-retained:network=changed;}");
    assert(SD.store->files["/bruce.conf"]==LittleFS.store->files["/bruce.conf"]);
    auto count=backups; bruceConfig.addWifiCredential("network","changed");
    assert(backups==count+1); closed(); // identical credentials still perform the normal save/backup
    reset(); sdOK=false; bruceConfig.addWifiCredential("network","first");
    assert(!LittleFS.store->files["/bruce.conf"].empty() && backups==0); closed();
    reset(); configOpenFails=true; bruceConfig.saveFile(); assert(backups==0); closed();
    reset(); allocationFails=true; SD.store->files["/bruce.conf"]="existing backup";
    bruceConfig.addWifiCredential("network","first");
    assert(SD.store->files["/bruce.conf"]=="existing backup");
    assert(LittleFS.store->files["/bruce.conf"]=="{settings-retained:network=first;}"); closed();
    reset(); LittleFS.store->files["/empty"]=""; assert(copyToFs(LittleFS,SD,"/empty",false)); closed();
}
'''
with tempfile.TemporaryDirectory(prefix='backup-test-') as temp:
    path=Path(temp)/'backup.cpp'; binary=Path(temp)/'backup'
    path.write_text(harness+'\n#define malloc testMalloc\n#define free testFree\n'+copy+'\n#undef malloc\n#undef free\n'+save+credential+main)
    subprocess.run([os.environ.get('CXX', 'clang++'),'-std=c++20','-fsanitize=address,undefined','-fno-omit-frame-pointer',str(path),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print('PASS: actual save/copy/credential function bodies; JSON released before backup; unchanged and changed credentials persist and back up; allocation failure preserves destination; copy/open/read/write/mount failures release handles/buffer; empty and multi-chunk files; address/undefined sanitizers. Filesystem, JSON payload and allocator faults simulated.')
