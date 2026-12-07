#pragma once
// slowphaseUI key handling. Pure and host-tested.
// Cardputer ADV keyboard (TCA8418): ';' = Prev+Up, '.' = Next+Down, ',' = Prev only,
// '/' = Next only, Enter = Sel, '`' or Backspace = Esc. The original Cardputer also raises
// PrevPage/NextPage for ',' and '/'.
namespace spui {

struct Keys {
    bool esc, sel, up, down, prev, next, pagePrev, pageNext;
};

enum class Act { None, Up, Down, PagePrev, PageNext, Select, Back };

// Lists: every arrow key moves the selection.
inline Act listAction(const Keys &k) {
    if (k.esc) return Act::Back;
    if (k.sel) return Act::Select;
    if (k.up || k.prev || k.pagePrev) return Act::Up;
    if (k.down || k.next || k.pageNext) return Act::Down;
    return Act::None;
}

// Paged screens: ';' '.' move within a page, ',' '/' change page.
inline Act pagedAction(const Keys &k) {
    if (k.esc) return Act::Back;
    if (k.sel) return Act::Select;
    if (k.up) return Act::Up;
    if (k.down) return Act::Down;
    if (k.prev || k.pagePrev) return Act::PagePrev;
    if (k.next || k.pageNext) return Act::PageNext;
    return Act::None;
}

} // namespace spui
