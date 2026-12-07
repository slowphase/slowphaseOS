"""Exercise actual bounded ordering, editor flow and JSON persistence snippets."""
import os
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[2]
source=(root/'slowphaseOS/src/core/main_menu.cpp').read_text()
editor=source[source.index('void MainMenu::orderMenu()'):source.index('\nvoid MainMenu::drawList(')].strip()
config=(root/'slowphaseOS/src/core/config.cpp').read_text()
a=config.index('    if (menuOrder.count) {');b=config.index('\n\n',a)
serialize=config[a:b]
a=config.index('    menuOrder.clear();');b=config.index('\n\n',a)
load=config[a:b]
layout_save=config[config.index('    setting["mainMenuStyle"] = mainMenuStyle;'):config.index('    if (menuOrder.count)')]
layout_load='if (!setting["slowphaseMenuList"].as<bool>()) mainMenuStyle=MAIN_MENU_LIST;'
harness=r'''
#include "slowphaseOS/src/core/menu_order.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <deque>
using slowphase_menu::Order;
struct Option { std::string label;std::function<void()> operation; };
constexpr int MENU_TYPE_SUBMENU=1;
bool returnToMenu=false;
int saves=0;
struct Config { Order menuOrder;void saveFile(){++saves;} } bruceConfig;
struct Item{const char *key;const char *nameKey(){return key;}};
struct MainMenu {
 std::vector<Item*> _menuItems;int _totalItems=0,_currentIndex=3;
 void orderMenu();
};
std::deque<int> choices;
std::vector<std::string> seen;
void displayError(const char*,bool){assert(false);}
int loopOptions(std::vector<Option>&rows,int,const char *title,int cursor=0){
 assert(cursor>=0&&cursor<int(rows.size())); assert(!choices.empty());
 seen.push_back(title);int choice=choices.front();choices.pop_front();
 assert(choice<int(rows.size()));if(choice>=0)rows[choice].operation();return choice;
}
'''
main=r'''
void persist(const Order &menuOrder,JsonObject setting){SERIALIZE}
void restore(Order &menuOrder,JsonObject setting){LOAD}
constexpr int MAIN_MENU_LIST=2;
void saveLayout(int mainMenuStyle,JsonObject setting){LAYOUT_SAVE}
int readLayout(JsonObject setting){int mainMenuStyle=setting["mainMenuStyle"].as<int>();LAYOUT_LOAD return mainMenuStyle;}
int main(){
 const char *names[]={"SSH","WiFi","Config","Clock"};uint8_t indices[4];
 Order order;slowphase_menu::indices(order,names,4,indices);
 for(int i=0;i<4;++i)assert(indices[i]==i);
 order.append("Clock");order.append("Clock");order.append("garbage");order.append(nullptr);order.append("WiFi");
 assert(order.count==2);slowphase_menu::indices(order,names,4,indices);
 assert(indices[0]==3&&indices[1]==1&&indices[2]==0&&indices[3]==2);
 order.move(0,1);assert(std::string(order.name(0))=="WiFi");order.move(99,0);assert(order.count==2);
 JsonDocument json;persist(order,json.to<JsonObject>());std::string wire;serializeJson(json,wire);
 JsonDocument disk;assert(!deserializeJson(disk,wire));Order reread;restore(reread,disk.as<JsonObject>());
 assert(reread.count==2&&std::string(reread.name(0))=="WiFi"&&std::string(reread.name(1))=="Clock");
 assert(!deserializeJson(disk,R"({"mainMenuOrder":["Clock","Clock",22,null,"Unknown","Config"]})"));
 restore(reread,disk.as<JsonObject>());assert(reread.count==2&&std::string(reread.name(1))=="Config");
 assert(!deserializeJson(disk,"{}"));restore(reread,disk.as<JsonObject>());assert(reread.count==0);
 assert(!deserializeJson(disk,R"({"mainMenuOrder":"invalid"})"));restore(reread,disk.as<JsonObject>());assert(reread.count==0);
 JsonDocument layout;assert(!deserializeJson(layout,R"({"mainMenuStyle":0})"));assert(readLayout(layout.as<JsonObject>())==2);
 saveLayout(0,layout.as<JsonObject>());assert(readLayout(layout.as<JsonObject>())==0);
 saveLayout(1,layout.as<JsonObject>());assert(readLayout(layout.as<JsonObject>())==1);
 saveLayout(2,layout.as<JsonObject>());assert(readLayout(layout.as<JsonObject>())==2);
 // Scroll advances one row as selection moves beyond the three-row window.
 int first=0;for(int i=0;i<17;++i){int prev=first;first=slowphase_menu::firstVisible(i,17,first);assert(first<=i&&i<first+3&&first>=0&&first<=14);assert(first-prev<=1);}
 assert(first==14);for(int i=16;i>=0;--i){int prev=first;first=slowphase_menu::firstVisible(i,17,first);assert(prev-first<=1);assert(first<=i&&i<first+3);}
 assert(first==0);assert(slowphase_menu::firstVisible(0,17,14)==0);assert(slowphase_menu::firstVisible(1,2,100)==0);
 Item a{"SSH"},b{"WiFi"},c{"Config"};MainMenu menu;menu._menuItems={&a,&b,&c};menu._totalItems=3;
 bruceConfig.menuOrder.clear();choices={1,2,3};menu.orderMenu(); // WiFi -> first, save
 assert(choices.empty()&&saves==1&&std::string(bruceConfig.menuOrder.name(0))=="WiFi");
 Order before=bruceConfig.menuOrder;choices={0,3,4};menu.orderMenu(); // WiFi -> last, discard
 assert(choices.empty()&&saves==1&&std::string(bruceConfig.menuOrder.name(0))=="WiFi");
 choices={5,3};menu.orderMenu(); // Restore defaults, then save
 assert(choices.empty()&&saves==2&&std::string(bruceConfig.menuOrder.name(0))=="SSH");
 choices={0,-1,-1};menu.orderMenu(); // Escape actions, escape editor, no save
 assert(choices.empty()&&saves==2);
 puts("PASS: actual menu editor move/save/discard/reset/Esc; real ArduinoJson round-trip and old/malformed settings; stable ordering retains all apps; three-row scrolling advances one row and handles both ends.");
}
'''.replace('SERIALIZE',serialize).replace('LAYOUT_SAVE',layout_save).replace('LAYOUT_LOAD',layout_load).replace('LOAD',load)
with tempfile.TemporaryDirectory(prefix='menu-order-') as temp:
 cpp=Path(temp)/'order.cpp';binary=Path(temp)/'order';cpp.write_text(harness+editor+main)
 subprocess.run([os.environ.get('CXX', 'clang++'),'-std=c++20','-fsanitize=address,undefined','-I'+str(root),'-I'+str(root/'slowphaseOS/.pio/libdeps/m5stack-cardputer/ArduinoJson/src'),str(cpp),'-o',str(binary)],check=True)
 subprocess.run([str(binary)],check=True)
