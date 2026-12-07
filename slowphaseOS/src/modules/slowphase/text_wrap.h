#pragma once
#include <string>
#include <vector>

// Word-wraps text to lines of at most `width` characters. Words longer than a line are split.
std::vector<std::string> slowphaseWrap(const std::string &text, int width);
