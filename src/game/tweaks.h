#pragma once
// Tow chain strength and walking camera distance: avatar.toml figures held in the game state.
bool TweaksInit();
void TweaksOnTick(void* state);                 // the game's thread
void TweaksControl(bool noSnap, float camScale);
bool TweaksChain();                             // found in this game version
bool TweaksCamera();
