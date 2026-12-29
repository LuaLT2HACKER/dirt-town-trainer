#pragma once
#define SHM_NAME L"Local\\DirtTownTrainerSpeed"
struct Shared { volatile double speed; volatile unsigned long long beat; };
