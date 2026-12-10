#include "terminal.hpp"

#include <iostream>
#include <cstdlib>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

using namespace std;

static bool enableTerminal() {
#ifdef _WIN32
    DWORD input, output;
    HANDLE screen = GetStdHandle(STD_OUTPUT_HANDLE);
    return GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &input) &&
           GetConsoleMode(screen, &output) &&
           SetConsoleMode(screen, output | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
    const char* term = getenv("TERM");
    return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO) && term && string(term) != "dumb";
#endif
}

MenuScreen::MenuScreen() {
#ifndef _WIN32
    if (tcgetattr(STDIN_FILENO, &original_) != 0) return;
    termios mode = original_;
    mode.c_lflag &= ~(ICANON | ECHO | ISIG);
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &mode) != 0) return;
#endif
    active = true;
    cout << "\033[?1049h\033[?25l";
}

MenuScreen::~MenuScreen() {
    if (!active) return;
    cout << "\033[0m\033[?25h\033[?1049l" << flush;
#ifndef _WIN32
    tcsetattr(STDIN_FILENO, TCSANOW, &original_);
#endif
}

int readKey() {
#ifdef _WIN32
    INPUT_RECORD event;
    DWORD count;
    while (ReadConsoleInputW(GetStdHandle(STD_INPUT_HANDLE), &event, 1, &count) && count) {
        if (event.EventType != KEY_EVENT || !event.Event.KeyEvent.bKeyDown) continue;
        const auto& key = event.Event.KeyEvent;
        if (key.wVirtualKeyCode == VK_UP) return up;
        if (key.wVirtualKeyCode == VK_DOWN) return down;
        if (key.wVirtualKeyCode == VK_LEFT) return leftKey;
        if (key.wVirtualKeyCode == VK_RIGHT) return rightKey;
        if (key.wVirtualKeyCode == VK_ESCAPE) return back;
        return key.uChar.UnicodeChar;
    }
    return quit;
#else
    unsigned char ch;
    if (read(STDIN_FILENO, &ch, 1) != 1) return quit;
    if (ch != 27) return ch;
    pollfd input{STDIN_FILENO, POLLIN, 0};
    if (poll(&input, 1, 100) <= 0) return back;
    if (read(STDIN_FILENO, &ch, 1) != 1 || (ch != '[' && ch != 'O')) return ignore;
    if (poll(&input, 1, 100) <= 0 || read(STDIN_FILENO, &ch, 1) != 1) return ignore;
    if (ch == 'A') return up;
    if (ch == 'B') return down;
    if (ch == 'C') return rightKey;
    if (ch == 'D') return leftKey;
    return ignore;
#endif
}

bool isEnterKey(int key) {
    return key == '\r' || key == '\n';
}

bool isExitKey(int key) {
    // Конец ввода, Ctrl+C, Ctrl+D или Ctrl+Z в режиме чтения клавиш.
    return key == quit || key == 3 || key == 4 || key == 26;
}

bool hasInteractiveMenu() {
    static const bool enabled = enableTerminal();
    return enabled;
}

ScreenSize screenSize() {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        return {info.srWindow.Right - info.srWindow.Left + 1,
                info.srWindow.Bottom - info.srWindow.Top + 1};
    }
#else
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col && size.ws_row)
        return {size.ws_col, size.ws_row};
#endif
    return {80, 25};
}

void configureTerminal() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
}

void clearScreen() {
    cout << "\033[H\033[2J";
}

string readLine() {
#ifdef _WIN32
    // Читаем клавиатуру как UTF-16. При перенаправленном stdin остаётся обычный UTF-8.
    const HANDLE keyboard = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (GetConsoleMode(keyboard, &mode)) {
        wstring line;
        wchar_t chunk[256];
        do {
            DWORD count = 0;
            if (!ReadConsoleW(keyboard, chunk, 256, &count, nullptr) || count == 0) {
                throw EndOfInput{};
            }
            line.append(chunk, count);
        } while (line.back() != L'\n');
        if (line.front() == L'\x1a') {
            throw EndOfInput{};
        }
        line.pop_back();
        if (line.empty()) {
            return {};
        }
        const int length = static_cast<int>(line.size());
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, line.data(), length, nullptr, 0, nullptr, nullptr);
        string text(bytes, '\0');
        WideCharToMultiByte(CP_UTF8, 0, line.data(), length, text.data(), bytes, nullptr, nullptr);
        return text;
    }
#endif
    string input;
    if (!getline(cin, input)) {
        throw EndOfInput{};
    }
    return input;
}
