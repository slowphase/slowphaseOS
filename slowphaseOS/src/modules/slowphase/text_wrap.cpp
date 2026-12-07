#include "text_wrap.h"

std::vector<std::string> slowphaseWrap(const std::string &text, int width) {
    std::vector<std::string> out;
    std::string line, word;
    auto flushWord = [&]() {
        while ((int)word.size() > width) { // a single word longer than the line
            if (!line.empty()) { out.push_back(line); line.clear(); }
            out.push_back(word.substr(0, width));
            word.erase(0, width);
        }
        if (word.empty()) return;
        if (line.empty()) line = word;
        else if ((int)(line.size() + 1 + word.size()) <= width) line += " " + word;
        else { out.push_back(line); line = word; }
        word.clear();
    };
    for (char c : text) {
        if (c == ' ') flushWord();
        else word += c;
    }
    flushWord();
    if (!line.empty()) out.push_back(line);
    return out;
}
