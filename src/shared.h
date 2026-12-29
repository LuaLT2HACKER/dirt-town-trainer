#pragma once
#define SHM_NAME L"Local\\DirtTownTrainer4"

// Written by the window, read by the game DLL.
struct Cmd {
    double speed = 1;
    float walk = 1;
    bool fly = false;
    bool charges = false, noDelay = false, noSafety = false, fullPack = false, noSnap = false;
    float camDist = 1;
    float drill = 1, blast = 1;
    bool holdWeather = false, holdHour = false;
    float temp = 20, rain = 0, snow = 0, hour = 12;
    // One-off actions: bump the number to run it once.
    unsigned moneySeq = 0; double moneyAdd = 0;
    unsigned seasonSeq = 0; int season = 0;
    unsigned tpSeq = 0; double tpX = 0, tpZ = 0;
    unsigned machineSeq = 0; unsigned long long machineId = 0; char machineName[48] = {};
    unsigned fillSeq = 0; char material[32] = "gravel"; float amount = 10;
};
struct Machine { unsigned long long id; char name[48]; };
// Written by the game DLL.
struct Status {
    unsigned long long beat, overlayBeat;
    bool flyCam, money, walk, teleport, weather, blast, truck, roller, chain, camera;
    bool inSite, onFoot;
    double balance, x, z;
    int machineCount; Machine machines[48];
    char message[160];
};
struct Shared {
    volatile unsigned long long beat;   // the trainer program is alive
    Cmd cmd; Status st;
    int build; char gameVer[64]; wchar_t exePath[520];   // filled in by the trainer program
};
