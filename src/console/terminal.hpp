#pragma once

#ifndef _WIN32
#include <termios.h>
#endif

enum Key { up = -10, down, leftKey, rightKey, back, quit, ignore };

struct ScreenSize { int columns, rows; };
ScreenSize screenSize();
int readKey();
bool hasInteractiveMenu();

class MenuScreen {
public:
    MenuScreen();
    ~MenuScreen();
    MenuScreen(const MenuScreen&) = delete;
    MenuScreen& operator=(const MenuScreen&) = delete;
    bool active = false;
private:
#ifndef _WIN32
    termios original_{};
#endif
};
