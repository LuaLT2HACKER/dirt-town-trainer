#pragma once
#include "shared.h"
// The menu, shared by the in-game overlay and the backup window.
void UiSetup(float scale);                     // fonts and style, after ImGui::CreateContext
void UiFrame(Shared* shm, bool inGame, bool* open);
void UiKey(Shared* shm, int vk);               // F5 to F10
bool UiIsMenuKey(int vk);
bool UiPickKey(int vk);                        // true if the press was taken as the new menu key
// Waiting screen shown until the menu is up inside the game.
void UiLauncher(const char* title, const char* line, int build);
float UiWidth(); float UiHeight();
