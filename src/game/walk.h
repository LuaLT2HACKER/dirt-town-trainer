#pragma once

// Player (on foot) speed multiplier.
// The game's walker speed is:  stick input x walk.speed x max(1, walk.run or walk.sprint),
// all read from avatar.toml into the state. Scaling walk.speed scales walking, running
// and sprinting alike.

bool SpeedInit();
// Where avatar.toml's values start inside the game state (0 if unknown).
unsigned SpeedAvatarOffset();
void SpeedSetHooked();
void SpeedOnTick(void* state);

struct SpeedStatus {
    bool available;
    bool in_site;
    float base_walk;   // the game's own walk.speed, m/s
    float run, sprint; // the game's run/sprint factors
    float multiplier;
    bool scale_accel;
};
SpeedStatus SpeedGetStatus();

void SpeedSetMultiplier(float m);
void SpeedSetScaleAccel(bool on);
