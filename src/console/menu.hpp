#pragma once

// В терминале показывает меню со стрелками. Для перенаправленного ввода
// программа использует обычное построчное меню.
bool hasInteractiveMenu();
int chooseAction(bool emptyCatalog);
void showTextMenu(bool expanded = false);
const char* highlight();
const char* endHighlight();
