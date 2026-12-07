"""Exercise actual task bodies with deterministic platform stubs."""
import os
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[2]
s=(root/'slowphaseOS/src/core/wifi/wifi_common.cpp').read_text()
start=s.index('void updateTimezoneTask(void *pvParameters) {')
# This function is the last definition in the file.
timezone=s[start:]
s=(root/'slowphaseOS/src/core/utils.cpp').read_text()
start=s.index('static void time_persist_task(void *param) {')
end=s.index('// Restore the last-saved time',start)
persist=s[start:end]
harness=r'''
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>
struct Stop{};
std::vector<std::string> events;
bool connected=true,wifiConnected=true,clock_set=true,prefsOK=true;
uint32_t now=0,delayCount=0;
bool persistent=false;
void* timezoneTaskHandle=reinterpret_cast<void*>(1);
struct { bool isConnected(){return connected;} } WiFi;
void updateClockTimezone(){events.push_back("sync");}
void vTaskDelay(int ms){ now+=ms; if(persistent && ++delayCount==3)throw Stop{}; }
void vTaskDelete(void* task){assert(task==nullptr);events.push_back("delete");throw Stop{};}
uint32_t millis(){return now;}
struct Preferences {
 bool begin(const char*,bool){events.push_back("open");return prefsOK;}
 void putULong(const char*,uint32_t){events.push_back("write");}
 void end(){events.push_back("close");}
};
struct { uint32_t getEpoch(){return 1800000000;} } rtc;
#define portTICK_PERIOD_MS 1
#define pdMS_TO_TICKS(ms) (ms)
#define CLOCK_PERSIST_NS "clock"
#define CLOCK_PERSIST_KEY "epoch"
#define CLOCK_PERSIST_INTERVAL_MS 300000
#define RAM_LOG(stage) events.push_back(stage)
#define RAM_STACK_LOG(stage) events.push_back(stage)
'''
main=r'''
void reset(){events.clear();now=delayCount=0;connected=wifiConnected=clock_set=prefsOK=true;timezoneTaskHandle=reinterpret_cast<void*>(1);persistent=false;}
int main(){
 for(bool online:{true,false}){
  reset();connected=online;
  try {updateTimezoneTask(nullptr);}catch(Stop&){}
  assert(now==5000 && timezoneTaskHandle==nullptr && events.back()=="delete");
  auto stack=std::find(events.begin(),events.end(),"NTP stack (4096)");
  assert(stack!=events.end() && stack<events.end()-1);
  assert(std::count(events.begin(),events.end(),"sync")==static_cast<int>(online));
  if(online) assert(std::find(events.begin(),events.end(),"clock post-NTP")<stack);
 }
 reset();persistent=true;
 try{time_persist_task(nullptr);}catch(Stop&){}
 assert(std::count(events.begin(),events.end(),"write")==1);
 assert(std::count(events.begin(),events.end(),"save stack (4096)")==1);
 assert(std::find(events.begin(),events.end(),"close")<std::find(events.begin(),events.end(),"save stack (4096)"));
 reset();persistent=true;prefsOK=false;
 try{time_persist_task(nullptr);}catch(Stop&){}
 assert(std::count(events.begin(),events.end(),"write")==0);
 assert(std::count(events.begin(),events.end(),"save stack (4096)")==2);
 reset();persistent=true;clock_set=false;
 try{time_persist_task(nullptr);}catch(Stop&){}
 assert(events.empty());
}
'''
with tempfile.TemporaryDirectory(prefix='clock-stack-test-') as temp:
 path=Path(temp)/'tasks.cpp';binary=Path(temp)/'tasks'
 path.write_text(harness+timezone+persist+main)
 subprocess.run([os.environ.get('CXX', 'clang++'),'-std=c++20',str(path),'-o',str(binary)],check=True)
 subprocess.run([str(binary)],check=True)
print('PASS: actual NTP task samples itself after online/offline work before deletion; persistence samples after success/failure with existing interval and unset-clock behaviour. Platform/time simulated; real watermark API checked separately.')
