#include "main_menu.h"
#include "modules/slowphase/mem_recorder.h"
#include "display.h"
#include "modules/slowphase/slowphase_ui.h"
#include "modules/slowphase/spui_icons.h"
#include "utils.h"
#include <globals.h>

MainMenu::MainMenu() {
    _menuItems = {
        &sshMenu,
        &vitalsMenu,
        &labMenu,
        &wifiMenu,
        &bleMenu,
        &rfMenu,
        &nrf24Menu,
#if !defined(LITE_VERSION) && !defined(SLOWPHASE_NO_LORA)
        &loraMenu,
#endif
#if !defined(LITE_VERSION) && !defined(SLOWPHASE_NO_FM)
        &fmMenu,
#endif
        &irMenu,
#if !defined(LITE_VERSION) && !defined(SLOWPHASE_NO_ETHERNET)
        &ethernetMenu,
#endif
#if !defined(SLOWPHASE_NO_GPS)
        &gpsMenu,
#endif
        &rfidMenu,
        &fileMenu,
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER)
        &scriptsMenu,
#endif
        &clockMenu,
        &othersMenu,
#if !defined(LITE_VERSION)
        &wireToolsMenu,
#endif
        &configMenu,
        &powerMenu,
    };

    _totalItems = _menuItems.size();

#if defined(HAS_TOUCH)
    gridPageTapHandler = [](int x, int y, int currentIndex, int &newIndex) -> bool {
        return mainMenu.handleGridPageTap(x, y, currentIndex, newIndex);
    };
#endif
}

MainMenu::~MainMenu() {}

void MainMenu::begin(void) {
    returnToMenu = false;
    options = {};

    bool gridStyle = bruceConfig.mainMenuStyle == MAIN_MENU_GRID;
    bool listStyle = bruceConfig.mainMenuStyle == MAIN_MENU_LIST;

    // Option::hover is a plain function pointer, so both renderers stay capture-less
    // and the grid one resolves its own position from the item pointer it receives.
    bool (*renderItem)(void *menuItem, bool shouldRender) = [](void *menuItem, bool shouldRender) {
        if (!shouldRender) return false;
        drawMainBorder(false);

        MenuItemInterface *obj = static_cast<MenuItemInterface *>(menuItem);
        float scale = float((float)tftWidth / (float)240);
        if (bruceConfigPins.rotation & 0b01) scale = float((float)tftHeight / (float)135);
        obj->draw(scale);
#if defined(HAS_TOUCH)
        TouchFooter();
#endif
        return true;
    };

    if (gridStyle) {
        renderItem = [](void *menuItem, bool shouldRender) {
            if (!shouldRender) return false;
            mainMenu.drawGrid(mainMenu.gridIndexOf(static_cast<MenuItemInterface *>(menuItem)));
            return true;
        };
    }

    if (listStyle) {
        renderItem=[](void *menuItem, bool shouldRender) {
            if (!shouldRender) return false;
            mainMenu.drawList(mainMenu.gridIndexOf(static_cast<MenuItemInterface *>(menuItem)));
            return true;
        };
    }

    std::vector<String> l = bruceConfig.disabledMenus;
    const char *names[slowphase_menu::MAX_ITEMS];
    uint8_t order[slowphase_menu::MAX_ITEMS];
    // Current build has fewer than MAX_ITEMS; fall back without hiding apps if expanded.
    if (_totalItems<=slowphase_menu::MAX_ITEMS) {
        for (int i=0;i<_totalItems;++i) names[i]=_menuItems[i]->nameKey();
        slowphase_menu::indices(bruceConfig.menuOrder,names,_totalItems,order);
    }
    for (int position = 0; position < _totalItems; position++) {
        const int i=_totalItems<=slowphase_menu::MAX_ITEMS ? order[position] : position;
        String itemName = _menuItems[i]->getName();
        if (find(l.begin(), l.end(), itemName) == l.end()) { // If menu item is not disabled
            options.push_back(
                {// selected lambda
                 itemName,
                 [this, i]() {
                     // Remember the app opened last, by its stable name key. Set here, when the
                     // item is known, because running the app overwrites the shared `options`
                     // list, so reading it back after the app returns would find the wrong item.
                     _lastKey = _menuItems[i]->nameKey();
                     memRecorderSetFeature(_menuItems[i]->nameKey());
                     _menuItems[i]->optionsMenu();
                     memRecorderSetFeature("Main menu");
                 },
                 false, // selected = false
                 renderItem,
                 _menuItems[i]
                }
            );
        }
    }

    // The grid needs a fresh full repaint every time we come back to the main menu,
    // since loopOptions clears the screen before the first render.
    if (gridStyle) {
        buildGridLayout(options.size());
        _gridScroll = 0;
        _gridLastIndex = -1;
        _gridRedrawAll = true;
        mainMenuGridColumns = _grid.cols;
    } else {
        mainMenuGridColumns = 0;
        if (listStyle) { _gridScroll=0; _gridLastIndex=-1; _gridRedrawAll=true; }
    }

    // Come back to the app opened last, found by its name (stays right after reordering or
    // hiding apps). Kept in RAM only: navigating never writes to flash.
    if (_lastKey) {
        for (size_t i = 0; i < options.size(); ++i) {
            auto *item = static_cast<MenuItemInterface *>(options[i].hoverPointer);
            if (item && !strcmp(item->nameKey(), _lastKey)) { _currentIndex = static_cast<int>(i); break; }
        }
    }
    if (_currentIndex < 0 || _currentIndex >= static_cast<int>(options.size())) _currentIndex = 0;

    // _lastKey is set when an app is opened (in the option lambda above), not here: by the time
    // loopOptions returns, the app has overwritten the shared `options` list.
    _currentIndex = loopOptions(options, MENU_TYPE_MAIN, "Main Menu", _currentIndex);
};

/*********************************************************************
**  Function: gridIndexOf
**  Position of a menu item inside the currently built options list.
**  The hover callback is a plain function pointer and cannot capture the
**  index, so it is resolved back from the item pointer it receives.
**********************************************************************/
int MainMenu::gridIndexOf(MenuItemInterface *item) {
    for (size_t i = 0; i < options.size(); i++) {
        if (options[i].hoverPointer == item) return (int)i;
    }
    return 0;
}

/*********************************************************************
**  Function: buildGridLayout
**  Picks the column count that makes cells (and therefore icons) as large as possible for the
**  available area, instead of just cramming in as many columns as fit at the minimum size. Only
**  falls back to the minimum size, with paging, once even one column can't make cells that big.
**********************************************************************/
void MainMenu::buildGridLayout(int itemCount) {
    if (itemCount < 1) itemCount = 1;
    if (spui::enabled()) { // slowphase launcher (UI-4): fixed 4 x 2 tiles per page under a 14 px header
        _grid.cols = spui::TILE_COLS;
        _grid.cellW = spui::TILE_PITCH_X;
        _grid.cellH = spui::TILE_PITCH_Y;
        _grid.rows = (itemCount + _grid.cols - 1) / _grid.cols;
        _grid.visibleRows = _grid.rows < spui::TILE_ROWS ? _grid.rows : spui::TILE_ROWS;
        _grid.x = spui::TILE_X0;
        _grid.y = spui::TILE_Y0;
        _grid.labelSize = FP;
        _grid.iconBox = spui::APP_ICON;
        _gridItemCount = itemCount;
        _gridRotation = bruceConfigPins.rotation;
        _gridSlowphase = true;
        return;
    }
    _gridSlowphase = false;
    // Floor so a cell never gets too small to tap/read — this is what triggers paging, not a
    // preferred size. Scaled by FP so it still means something on high-res boards.
    const int MIN_CELL_W = 54 * FP;
    const int MIN_CELL_H = 40 * FP;
    // Right-edge column reserved for the scrollbar and the page-up/page-down tap zone (see
    // MainMenu::handleGridPageTap()) — wide enough to actually tap, not just the 3px bar itself.
    const int PAGE_TAP_W = 4 * BORDER_OFFSET_FROM_SCREEN_EDGE;

    if (itemCount < 1) itemCount = 1;

    int areaX = BORDER_OFFSET_FROM_SCREEN_EDGE + 2;
    int areaY = STATUS_BAR_HEIGHT - 2; // first line free under the status bar separator
    int areaW = tftWidth - 2 * areaX - PAGE_TAP_W;
    int areaH = tftHeight - areaY - areaX;

    // Try every column count down to the MIN_CELL_W floor and keep the one whose resulting cells
    // are largest in their smaller dimension (min(cellW, cellH)) — that's what a lopsided grid
    // wastes: a handful of very wide, short rows or very tall, narrow columns both score low here,
    // while a balanced, roughly-square cell that actually fills the screen scores high.
    int maxCols = max(1, min(itemCount, areaW / MIN_CELL_W));
    int bestCols = 1;
    int bestScore = -1;
    for (int cols = 1; cols <= maxCols; cols++) {
        int rows = (itemCount + cols - 1) / cols;
        int score = min(areaW / cols, areaH / rows);
        if (score > bestScore) {
            bestScore = score;
            bestCols = cols;
        }
    }

    _grid.cols = bestCols;
    _grid.cellW = areaW / _grid.cols;
    _grid.rows = (itemCount + _grid.cols - 1) / _grid.cols;

    // Rows still get capped to what fits at MIN_CELL_H — that's the paging trigger when there
    // are simply too many items for one screen even at the smallest usable size.
    _grid.visibleRows = max(1, areaH / MIN_CELL_H);
    if (_grid.visibleRows > _grid.rows) _grid.visibleRows = _grid.rows;
    _grid.cellH = areaH / _grid.visibleRows; // fills whatever height is actually available

    _grid.labelSize = _grid.cellW >= 8 * LW * FM ? FM : FP;
    // Everything the cell has left once the label and a thin margin are taken out
    _grid.iconBox = _grid.cellH - LH * _grid.labelSize - 6;
    if (_grid.iconBox > _grid.cellW - 4) _grid.iconBox = _grid.cellW - 4; // narrow cells cap it
    if (_grid.iconBox < 12) _grid.iconBox = 12;

    // Center whatever is left over so the grid doesn't hug the border
    _grid.x = areaX + (areaW - _grid.cols * _grid.cellW) / 2;
    _grid.y = areaY + (areaH - _grid.visibleRows * _grid.cellH) / 2;

    _gridItemCount = itemCount;
    _gridRotation = bruceConfigPins.rotation;
}

/*********************************************************************
**  Function: drawGrid
**  Draws the module grid highlighting `index`. Only the two cells that
**  changed are repainted unless the whole view has to come back.
**********************************************************************/
void MainMenu::drawGrid(int index) {
    int itemCount = options.size();
    if (itemCount < 1) return;
    if (index < 0 || index >= itemCount) index = 0;

    if (itemCount != _gridItemCount || _gridRotation != bruceConfigPins.rotation || _gridSlowphase != spui::enabled()) {
        buildGridLayout(itemCount);
        _gridScroll = 0;
        _gridLastIndex = -1;
        _gridRedrawAll = true;
    }

    // Keep the selected cell inside the visible window
    int scroll = _gridScroll;
    int row = index / _grid.cols;
    if (_gridSlowphase) scroll = row / _grid.visibleRows * _grid.visibleRows; // whole pages
    else if (row < scroll) scroll = row;
    else if (row >= scroll + _grid.visibleRows) scroll = row - _grid.visibleRows + 1;

    bool redrawAll = _gridRedrawAll || scroll != _gridScroll;
    _gridScroll = scroll;

    if (redrawAll) {
        // Cells scrolled out of the visible window won't get a drawGridCell() call below to refresh
        // their tap rect, so clear everyone's first (mirrors drawOptions()'s same stale-rect concern).
        for (auto &opt : options) {
            opt.w = 0;
            opt.h = 0;
        }
        int first = _gridScroll * _grid.cols;
        int last = min(itemCount, first + _grid.visibleRows * _grid.cols);
        if (_gridSlowphase) {
            tft.fillRect(0, 0, tftWidth, tftHeight, bruceConfig.bgColor);
            drawLauncherHeader();
            for (int i = first; i < last; i++) drawGridCell(i, i == index);
            const int pages = (_grid.rows + _grid.visibleRows - 1) / _grid.visibleRows;
            spui::launcherPageDots(pages, _gridScroll / _grid.visibleRows);
        } else {
            drawMainBorder(false);
            tft.fillRect(
                _grid.x, _grid.y, _grid.cols * _grid.cellW, _grid.visibleRows * _grid.cellH, bruceConfig.bgColor
            );
            for (int i = first; i < last; i++) drawGridCell(i, i == index);
            drawGridScrollBar();
        }
#if defined(HAS_TOUCH)
        TouchFooter();
#endif
    } else {
        if (_gridLastIndex >= 0 && _gridLastIndex != index && _gridLastIndex < itemCount)
            drawGridCell(_gridLastIndex, false);
        drawGridCell(index, true);
    }

    _gridLastIndex = index;
    _gridRedrawAll = false;
}

/*********************************************************************
**  Function: drawGridCell
**  Paints a single module cell, inverted when it is the selected one
**********************************************************************/
void MainMenu::drawGridCell(int index, bool selected) {
    int row = index / _grid.cols - _gridScroll;
    int col = index % _grid.cols;
    if (row < 0 || row >= _grid.visibleRows) return;

    int x = _grid.x + col * _grid.cellW;
    int y = _grid.y + row * _grid.cellH;

    if (_gridSlowphase) {
        options[index].x = x;
        options[index].y = y;
        options[index].w = spui::TILE_W;
        options[index].h = spui::TILE_H;
        auto *item = static_cast<MenuItemInterface *>(options[index].hoverPointer);
        const uint8_t *icon = item ? spui::appIcon(item->nameKey()) : nullptr;
        spui::launcherTile(x, y, spui::tileLabel(item ? item->nameKey() : nullptr, options[index].label.c_str()), icon,
                           selected);
        if (!icon && item) // an app without a slowphase icon keeps its own drawing
            item->drawIconInBox(x + spui::TILE_W / 2, y + 18, 24, spui::launcherIconColour(selected),
                                spui::launcherTileFill(selected));
        return;
    }

    options[index].x = x;
    options[index].y = y;
    options[index].w = _grid.cellW;
    options[index].h = _grid.cellH;

    uint16_t bgColor = selected ? bruceConfig.priColor : bruceConfig.bgColor;
    uint16_t fgColor = selected ? bruceConfig.bgColor : bruceConfig.priColor;

    tft.fillRect(x, y, _grid.cellW, _grid.cellH, bruceConfig.bgColor);
    if (selected) tft.fillRoundRect(x + 1, y + 1, _grid.cellW - 2, _grid.cellH - 2, 3, bgColor);

    MenuItemInterface *item = static_cast<MenuItemInterface *>(options[index].hoverPointer);
    if (item)
        item->drawIconInBox(x + _grid.cellW / 2, y + 3 + _grid.iconBox / 2, _grid.iconBox, fgColor, bgColor);

    int maxChars = (_grid.cellW - 4) / (LW * _grid.labelSize);
    tft.setTextSize(_grid.labelSize);
    tft.setTextColor(fgColor, bgColor);
    tft.drawCentreString(
        options[index].label.substring(0, maxChars),
        x + _grid.cellW / 2,
        y + _grid.cellH - LH * _grid.labelSize - 3,
        1
    );
}

/*********************************************************************
**  Function: drawGridScrollBar
**  Thin indicator on the right telling there are more rows off screen
**********************************************************************/
void MainMenu::drawGridScrollBar() {
    int barX = tftWidth - BORDER_OFFSET_FROM_SCREEN_EDGE - 4;
    int trackY = _grid.y;
    int trackH = _grid.visibleRows * _grid.cellH;

    tft.fillRect(barX, trackY, 3, trackH, bruceConfig.bgColor);
    if (_grid.rows <= _grid.visibleRows) return;

    int thumbH = max(6, trackH * _grid.visibleRows / _grid.rows);
    int thumbY = trackY + (trackH - thumbH) * _gridScroll / (_grid.rows - _grid.visibleRows);
    tft.fillRect(barX, thumbY, 3, thumbH, bruceConfig.priColor);
}

/*********************************************************************
**  Function: handleGridPageTap
**  Right-edge strip (see PAGE_TAP_W in buildGridLayout): tapping the top half jumps a full page
**  up, the bottom half a full page down. Needed because a tap can only select a cell that's
**  already on screen, unlike Prev/Next which auto-scroll into view one cell at a time.
**********************************************************************/
bool MainMenu::handleGridPageTap(int x, int y, int currentIndex, int &newIndex) {
    if (_grid.rows <= _grid.visibleRows) return false; // everything already fits on one page

    int zoneX = _grid.x + _grid.cols * _grid.cellW;
    int zoneY = _grid.y;
    int zoneW = tftWidth - BORDER_OFFSET_FROM_SCREEN_EDGE - zoneX;
    int zoneH = _grid.visibleRows * _grid.cellH;
    if (x < zoneX || x >= zoneX + zoneW || y < zoneY || y >= zoneY + zoneH) return false;

    int maxScroll = _grid.rows - _grid.visibleRows;
    int targetScroll = (y < zoneY + zoneH / 2) ? max(0, _gridScroll - _grid.visibleRows)
                                               : min(maxScroll, _gridScroll + _grid.visibleRows);

    // Keep the same column, jump to the first row of the new page.
    int col = currentIndex % _grid.cols;
    int itemCount = static_cast<int>(options.size());
    newIndex = min(targetScroll * _grid.cols + col, itemCount - 1);
    return true;
}

/*********************************************************************
**  Function: hideAppsMenu
**  Menu to Hide or show menus
**********************************************************************/

void MainMenu::hideAppsMenu() {
    auto items = this->getItems();
    int index = 0;
RESTART: // using gotos to avoid stackoverflow after many choices
    options.clear();
    for (auto item : items) {
        String label = item->getName();
        std::vector<String> l = bruceConfig.disabledMenus;
        bool enabled = find(l.begin(), l.end(), label) == l.end();
        options.push_back(
            {label,
             [this, label, enabled]() {
                 if (enabled) bruceConfig.addDisabledMenu(label);
                 else bruceConfig.removeDisabledMenu(label);
             },
             enabled}
        );
    }
    options.push_back({"Show All", [=]() { bruceConfig.disabledMenus.clear(); }, true});
    addOptionToMainMenu();
    index = loopOptions(options, index);
    bruceConfig.saveFile();
    if (!returnToMenu) goto RESTART;
}


void MainMenu::orderMenu() {
    slowphase_menu::Order draft;
    const char *names[slowphase_menu::MAX_ITEMS];
    uint8_t order[slowphase_menu::MAX_ITEMS];
    if (_totalItems>slowphase_menu::MAX_ITEMS) { displayError("Too many menu items",true); return; }
    for (int i=0;i<_totalItems;++i) names[i]=_menuItems[i]->nameKey();
    slowphase_menu::indices(bruceConfig.menuOrder,names,_totalItems,order);
    for (int i=0;i<_totalItems;++i) draft.append(names[order[i]]);
    int cursor=0;
    while (!returnToMenu) {
        int selected;
        {
            std::vector<Option> rows;
            for (size_t i=0;i<draft.count;++i) rows.push_back({draft.name(i),[](){}});
            rows.push_back({"Save and exit",[](){}});
            rows.push_back({"Discard changes",[](){}});
            rows.push_back({"Restore default order",[](){}});
            selected=loopOptions(rows,MENU_TYPE_SUBMENU,"Menu Order",cursor);
        }
        if (returnToMenu || selected<0 || selected==draft.count+1) return;
        if (selected==draft.count) {
            bruceConfig.menuOrder=draft; bruceConfig.saveFile(); _currentIndex=0; return;
        }
        if (selected==draft.count+2) {
            draft.clear();
            for (int i=0;i<_totalItems;++i) draft.append(names[i]);
            cursor=0; continue;
        }
        cursor=selected;
        int action;
        {
            std::vector<Option> actions={
                {"Move up",[](){}}, {"Move down",[](){}},
                {"Move to first",[](){}}, {"Move to last",[](){}}, {"Back",[](){}}
            };
            action=loopOptions(actions,MENU_TYPE_SUBMENU,draft.name(cursor));
        }
        if (returnToMenu) return;
        int destination=cursor;
        if (action==0 && cursor>0) --destination;
        if (action==1 && cursor+1<draft.count) ++destination;
        if (action==2) destination=0;
        if (action==3) destination=draft.count-1;
        draft.move(cursor,destination); cursor=destination;
    }
}


void MainMenu::drawList(int index) {
    const int count=options.size();
    if (!count) return;
    if (index<0 || index>=count) index=0;
    if (spui::enabled()) { // slowphase list launcher (UI-4): 4 rows of icon + name under the header
        int first = _gridScroll;
        if (index < first) first = index;
        if (index >= first + spui::LIST_ROWS) first = index - spui::LIST_ROWS + 1;
        if (first > count - spui::LIST_ROWS) first = count - spui::LIST_ROWS > 0 ? count - spui::LIST_ROWS : 0;
        const bool full = _gridRedrawAll || first != _gridScroll || _gridRotation != bruceConfigPins.rotation ||
                          !_gridSlowphase;
        _gridScroll = first;
        _gridRotation = bruceConfigPins.rotation;
        _gridSlowphase = true;
        if (full) {
            for (auto &option : options) { option.w = 0; option.h = 0; }
            tft.fillRect(0, 0, tftWidth, tftHeight, bruceConfig.bgColor);
            drawLauncherHeader();
            for (int i = first; i < count && i < first + spui::LIST_ROWS; ++i) drawListRow(i, i == index);
            if (count > spui::LIST_ROWS)
                spui::scrollbar(234, spui::LIST_Y0, spui::LIST_ROWS * spui::LIST_ROW_H - 2, first, spui::LIST_ROWS, count);
        } else if (_gridLastIndex != index) {
            if (_gridLastIndex >= 0 && _gridLastIndex < count) drawListRow(_gridLastIndex, false);
            drawListRow(index, true);
        }
        _gridLastIndex = index;
        _gridRedrawAll = false;
        return;
    }
    if (_gridSlowphase) { _gridSlowphase = false; _gridRedrawAll = true; }
    const int first=slowphase_menu::firstVisible(index,count,_gridScroll);
    const bool full=_gridRedrawAll || first!=_gridScroll || _gridRotation!=bruceConfigPins.rotation;
    _gridScroll=first;
    _gridRotation=bruceConfigPins.rotation;
    _grid.x=7; _grid.y=STATUS_BAR_HEIGHT;
    _grid.cellW=tftWidth-20; _grid.cellH=(tftHeight-_grid.y-6)/3;
    if (full) {
        for (auto &option:options) { option.w=0; option.h=0; }
        drawMainBorder(false);
        tft.fillRect(_grid.x,_grid.y,_grid.cellW,3*_grid.cellH,bruceConfig.bgColor);
        for (int i=first;i<count && i<first+3;++i) drawListRow(i,i==index);
        tft.fillRect(tftWidth-9,_grid.y,3,3*_grid.cellH,bruceConfig.bgColor);
        if (count>3) {
            const int height=3*_grid.cellH, thumb=max(6,height*3/count);
            const int y=_grid.y+(height-thumb)*first/(count-3);
            tft.fillRect(tftWidth-9,y,3,thumb,bruceConfig.priColor);
        }
    } else if (_gridLastIndex!=index) {
        if (_gridLastIndex>=0 && _gridLastIndex<count) drawListRow(_gridLastIndex,false);
        drawListRow(index,true);
    }
    _gridLastIndex=index; _gridRedrawAll=false;
}

void MainMenu::drawListRow(int index, bool selected) {
    if (spui::enabled()) {
        const int row = index - _gridScroll;
        if (row < 0 || row >= spui::LIST_ROWS) return;
        const int y = spui::LIST_Y0 + row * spui::LIST_ROW_H;
        options[index].x = 4; options[index].y = y; options[index].w = 226; options[index].h = spui::LIST_ROW_H;
        auto *item = static_cast<MenuItemInterface *>(options[index].hoverPointer);
        const uint8_t *icon = item ? spui::appIcon(item->nameKey()) : nullptr;
        spui::launcherRow(y, options[index].label.c_str(), icon, selected);
        if (!icon && item)
            item->drawIconInBox(24, y + 12, 24, spui::launcherIconColour(selected),
                                selected ? spui::selected() : bruceConfig.bgColor);
        return;
    }
    const int row=index-_gridScroll;
    if (row<0 || row>=3) return;
    const int x=_grid.x, y=_grid.y+row*_grid.cellH, w=_grid.cellW, h=_grid.cellH;
    const uint16_t bg=selected ? bruceConfig.priColor : bruceConfig.bgColor;
    const uint16_t fg=selected ? bruceConfig.bgColor : bruceConfig.priColor;
    options[index].x=x; options[index].y=y; options[index].w=w; options[index].h=h;
    tft.fillRect(x,y,w,h,bruceConfig.bgColor);
    tft.fillRoundRect(x+1,y+1,w-2,h-2,4,bg);
    auto *item=static_cast<MenuItemInterface *>(options[index].hoverPointer);
    if (item) item->drawIconInBox(x+18,y+h/2,min(24,h-6),fg,bg);
    tft.setTextDatum(0); tft.setTextSize(FM); tft.setTextColor(fg,bg);
    tft.drawString(options[index].label.substring(0,(w-44)/(LW*FM)),x+40,y+(h-LH*FM)/2,1);
}
