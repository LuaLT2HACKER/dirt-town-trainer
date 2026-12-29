#pragma once
#include "shared.h"
// The menu, shared by the in-game overlay and the backup window.
void UiSetup(float scale);                     // fonts and style, after ImGui::CreateContext
void UiFrame(Shared* shm, bool inGame, bool* open);
void UiKey(Shared* shm, int vk);               // F5 to F10
bool UiIsMenuKey(int vk);
bool UiPickKey(int vk);                        // true if the press was taken as the new menu key
float UiWidth(); float UiHeight();
