// MBASICC - MBASIC 5.21 C++ Interpreter
// https://github.com/avwohl/mbasicc
//
// ConsoleIO Implementation - Standard console I/O using std::cin/std::cout

#include "mbasic/io_handler.hpp"
#include <iostream>
#include "mbasic/error.hpp"

namespace mbasic {

void ConsoleIO::print(const std::string& text) {
    for (char c : text) {
        if (c == '\n' || c == '\r') {
            column_ = 0;
        } else {
            if (width_ > 0 && width_ < 255 && column_ >= width_) {
                std::cout.put('\n');
                column_ = 0;
            }
            if (c == '\t') column_ = ((column_ / 14) + 1) * 14;
            else ++column_;
        }
        std::cout.put(c);
    }
    std::cout.flush();
}

std::string ConsoleIO::input(const std::string& prompt) {
    std::cout << prompt;
    std::cout.flush();
    std::string line;
    if (!std::getline(std::cin, line)) fail(ErrorCode::INPUT_PAST_END);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    column_ = 0;
    return line;
}

std::optional<char> ConsoleIO::inkey() {
    // Non-blocking input is platform-specific
    // On POSIX systems, this would require termios manipulation
    // On Windows, _kbhit() and _getch()
    // For portability, return nothing by default
    // Custom IOHandler implementations can provide platform-specific versions
    return std::nullopt;
}

} // namespace mbasic
