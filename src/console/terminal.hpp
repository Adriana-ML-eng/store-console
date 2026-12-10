#pragma once

#include <string>

#ifndef _WIN32
#include <termios.h>
#endif

struct EndOfInput {};

void configureTerminal();
void clearScreen();
std::string readLine();

enum Key { up = -10, down, leftKey, rightKey, back, quit, ignore };

struct ScreenSize { int columns, rows; };
ScreenSize screenSize();
int readKey();
bool isEnterKey(int key);
bool isExitKey(int key);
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
