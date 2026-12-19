#include <windows.h>
#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <random>

using namespace std;

struct Player {
    char name[64];
    long long health = 500000;
    long long maxHealth = 500000;
    int damage = 12000;
    int specialDamage = 30000;
    int attackCooldown = 2;
    int specialCooldown = 5;
    int defense = 20;
    int dodgeChance = 15;
    DWORD lastAttackTime = 0;
    DWORD lastSpecialTime = 0;
    long long totalDamage = 0;
    bool isAlive = true;
};

struct Boss {
    long long health = 2200000;
    long long maxHealth = 2200000;
    int resist = 44;
    int damage = 73843;
    int specialDamage = 150000;
    int attackCooldown = 5;
    int specialCooldown = 10;
    DWORD lastAttackTime = 0;
    DWORD lastSpecialTime = 0;
    bool isAlive = true;
};

struct SharedState {
    CRITICAL_SECTION cs;
    vector<Player> players;
    Boss boss;
    DWORD startTime = 0;
    DWORD totalPauseTime = 0;
    DWORD pauseStartTime = 0;
    bool isPaused = false;
    bool isTerminated = false;
};

SharedState g_state;

HANDLE hEventStart;
HANDLE hEventPause;
HANDLE hEventResume;
HANDLE hEventTerminate;
HANDLE hEventBossSpecial;
HANDLE hEventServerReady;

void PrintLog(const string& message) {
    EnterCriticalSection(&g_state.cs);
    DWORD currentTime = GetTickCount64() - g_state.startTime - g_state.totalPauseTime;
    cout << "[Время: " << currentTime / 1000 << "с] " << message << endl;
    LeaveCriticalSection(&g_state.cs);
}

DWORD GetEffectiveTime() {
    return GetTickCount64() - g_state.startTime - g_state.totalPauseTime;
}

DWORD WINAPI PlayerThreadProc(LPVOID lpParam) {
    int playerIndex = *(int*)lpParam;
    delete (int*)lpParam;

    while (true) {
        if (WaitForSingleObject(hEventTerminate, 0) == WAIT_OBJECT_0) break;
        if (WaitForSingleObject(hEventPause, 0) == WAIT_OBJECT_0) {
            PrintLog(string(g_state.players[playerIndex].name) + " ожидает возобновления (Пауза).");
            HANDLE waitHandles[] = { hEventResume, hEventTerminate };
            DWORD waitResult = WaitForMultipleObjects(2, waitHandles, FALSE, INFINITE);
            if (waitResult == WAIT_OBJECT_0 + 1) break;
        }
        EnterCriticalSection(&g_state.cs);
        Player& p = g_state.players[playerIndex];
        if (!p.isAlive || !g_state.boss.isAlive) {
            LeaveCriticalSection(&g_state.cs);
            break;
        }
        DWORD currentTime = GetEffectiveTime();
        if (currentTime - p.lastAttackTime >= (DWORD)p.attackCooldown * 1000) {
            long long effDamage = p.damage * (100 - g_state.boss.resist) / 100;
            g_state.boss.health -= effDamage;
            p.totalDamage += effDamage;
            p.lastAttackTime = currentTime;
            string log = string(p.name) + " атакует босса. Урон: " + to_string(effDamage) + ". Здоровье босса: " + to_string(max(0LL, g_state.boss.health));
            if (g_state.boss.health <= 0) {
                g_state.boss.isAlive = false;
                log += " [БОСС ПОВЕРЖЕН!]";
            }
            LeaveCriticalSection(&g_state.cs);
            PrintLog(log);
            continue;
        }
        if (currentTime - p.lastSpecialTime >= (DWORD)p.specialCooldown * 1000) {
            long long effSpecDamage = p.specialDamage * (100 - g_state.boss.resist) / 100;
            g_state.boss.health -= effSpecDamage;
            p.totalDamage += effSpecDamage;
            p.lastSpecialTime = currentTime;
            string log = string(p.name) + " использует спец. атаку на босса! Урон: " + to_string(effSpecDamage) + ". Здоровье босса: " + to_string(max(0LL, g_state.boss.health));
            if (g_state.boss.health <= 0) {
                g_state.boss.isAlive = false;
                log += " [БОСС ПОВЕРЖЕН!]";
            }
            LeaveCriticalSection(&g_state.cs);
            PrintLog(log);
            continue;
        }
        if (WaitForSingleObject(hEventBossSpecial, 0) == WAIT_OBJECT_0) {
            int aliveCount = 0;
            for (const auto& pl : g_state.players) if (pl.isAlive) aliveCount++;
            double reductionFactor = 1.0 - 0.05 * (aliveCount - 1);
            long long baseSpecialDamage = (long long)(g_state.boss.specialDamage * reductionFactor);
            long long effDamage = (long long)(baseSpecialDamage * (100 - p.defense) / 100);
            random_device rd;
            mt19937 gen(rd());
            uniform_int_distribution<> dis(1, 100);
            if (dis(gen) <= p.dodgeChance) {
                LeaveCriticalSection(&g_state.cs);
                PrintLog(string(p.name) + " УКЛОНИЛСЯ от специальной атаки босса!");
            }
            else {
                p.health -= effDamage;
                string log = string(p.name) + " получает спец. урон от босса: " + to_string(effDamage) + ". Здоровье: " + to_string(max(0LL, p.health));
                if (p.health <= 0) {
                    p.isAlive = false;
                    p.health = 0;
                    log += " [" + string(p.name) + " ПОГИБ!]";
                }
                LeaveCriticalSection(&g_state.cs);
                PrintLog(log);
            }
        }
        else {
            LeaveCriticalSection(&g_state.cs);
        }
        Sleep(100);
    }
    return 0;
}

DWORD WINAPI BossThreadProc(LPVOID lpParam) {
    while (true) {
        if (WaitForSingleObject(hEventTerminate, 0) == WAIT_OBJECT_0) break;

        if (WaitForSingleObject(hEventPause, 0) == WAIT_OBJECT_0) {
            HANDLE waitHandles[] = { hEventResume, hEventTerminate };
            WaitForMultipleObjects(2, waitHandles, FALSE, INFINITE);
        }
        EnterCriticalSection(&g_state.cs);
        if (!g_state.boss.isAlive) {
            LeaveCriticalSection(&g_state.cs);
            break;
        }
        int aliveCount = 0;
        vector<int> aliveIndices;
        for (size_t i = 0; i < g_state.players.size(); ++i) {
            if (g_state.players[i].isAlive) {
                aliveCount++;
                aliveIndices.push_back(i);
            }
        }
        if (aliveCount == 0) {
            LeaveCriticalSection(&g_state.cs);
            break;
        }
        DWORD currentTime = GetEffectiveTime();
        if (currentTime - g_state.boss.lastAttackTime >= (DWORD)g_state.boss.attackCooldown * 1000) {
            random_device rd;
            mt19937 gen(rd());
            uniform_int_distribution<> dis(0, aliveCount - 1);
            int targetIdx = aliveIndices[dis(gen)];
            Player& target = g_state.players[targetIdx];
            uniform_int_distribution<> dodgeDis(1, 100);
            if (dodgeDis(gen) <= target.dodgeChance) {
                g_state.boss.lastAttackTime = currentTime;
                LeaveCriticalSection(&g_state.cs);
                PrintLog("Босс атакует " + string(target.name) + ", но тот УКЛОНИЛСЯ!");
            }
            else {
                long long effDamage = (long long)(g_state.boss.damage * (100 - target.defense) / 100);
                target.health -= effDamage;
                g_state.boss.lastAttackTime = currentTime;
                string log = "Босс атакует " + string(target.name) + ". Урон: " + to_string(effDamage) + ". Здоровье: " + to_string(max(0LL, target.health));
                if (target.health <= 0) {
                    target.isAlive = false;
                    target.health = 0;
                    log += " [" + string(target.name) + " ПОГИБ!]";
                }
                LeaveCriticalSection(&g_state.cs);
                PrintLog(log);
            }
            continue;
        }
        if (currentTime - g_state.boss.lastSpecialTime >= (DWORD)g_state.boss.specialCooldown * 1000) {
            g_state.boss.lastSpecialTime = currentTime;
            LeaveCriticalSection(&g_state.cs);
            PrintLog("БОСС НАЧИНАЕТ СПЕЦИАЛЬНУЮ АТАКУ ПО ВСЕМ ЖИВЫМ ИГРОКАМ!");
            SetEvent(hEventBossSpecial);
            Sleep(200);
            ResetEvent(hEventBossSpecial);
            continue;
        }

        LeaveCriticalSection(&g_state.cs);
        Sleep(100);
    }
    return 0;
}

int main(int argc, char* argv[]) {
    setlocale(LC_ALL, "Russian");
    if (argc < 2) {
        cerr << "Использование: server.exe <количество_игроков>" << endl;
        return 1;
    }
    int playerCount = atoi(argv[1]);
    if (playerCount < 1 || playerCount > 10) playerCount = 1;
    InitializeCriticalSection(&g_state.cs);
    for (int i = 0; i < playerCount; ++i) {
        Player p;
        sprintf_s(p.name, "Игрок_%d", i + 1);
        g_state.players.push_back(p);
    }
    int attempts = 0;
    const int maxAttempts = 10;

    while (attempts < maxAttempts) {
        hEventStart = OpenEvent(EVENT_ALL_ACCESS, FALSE, L"RaidStart");
        hEventPause = OpenEvent(EVENT_ALL_ACCESS, FALSE, L"RaidPause");
        hEventResume = OpenEvent(EVENT_ALL_ACCESS, FALSE, L"RaidResume");
        hEventTerminate = OpenEvent(EVENT_ALL_ACCESS, FALSE, L"RaidTerminate");
        hEventBossSpecial = OpenEvent(EVENT_ALL_ACCESS, FALSE, L"RaidBossSpecial");
        hEventServerReady = OpenEvent(EVENT_ALL_ACCESS, FALSE, L"RaidServerReady");

        if (hEventStart && hEventPause && hEventResume && hEventTerminate &&
            hEventBossSpecial && hEventServerReady) {
            break;
        }

        if (hEventStart) CloseHandle(hEventStart);
        if (hEventPause) CloseHandle(hEventPause);
        if (hEventResume) CloseHandle(hEventResume);
        if (hEventTerminate) CloseHandle(hEventTerminate);
        if (hEventBossSpecial) CloseHandle(hEventBossSpecial);
        if (hEventServerReady) CloseHandle(hEventServerReady);

        hEventStart = hEventPause = hEventResume = nullptr;
        hEventTerminate = hEventBossSpecial = hEventServerReady = nullptr;

        attempts++;
        Sleep(500);
    }

    if (!hEventStart || !hEventPause || !hEventResume || !hEventTerminate ||
        !hEventBossSpecial || !hEventServerReady) {
        cerr << "Ошибка открытия событий после " << maxAttempts << " попыток." << endl;
        return 1;
    }
    SetEvent(hEventServerReady);
    PrintLog("Игровой сервер запущен. Ожидание команды начала от менеджера...");
    WaitForSingleObject(hEventStart, INFINITE);
    PrintLog("СРАЖЕНИЕ НАЧАЛОСЬ!");
    g_state.startTime = GetTickCount64();
    vector<HANDLE> threads;
    for (int i = 0; i < playerCount; ++i) {
        int* idx = new int(i);
        threads.push_back(CreateThread(NULL, 0, PlayerThreadProc, idx, 0, NULL));
    }
    threads.push_back(CreateThread(NULL, 0, BossThreadProc, NULL, 0, NULL));
    WaitForMultipleObjects((DWORD)threads.size(), threads.data(), TRUE, INFINITE);
    DWORD endTime = GetTickCount64();
    DWORD duration = (endTime - g_state.startTime - g_state.totalPauseTime) / 1000;
    PrintLog("=== СРАЖЕНИЕ ЗАВЕРШЕНО ===");
    if (g_state.boss.isAlive) {
        PrintLog("ПОБЕДИТЕЛЬ: БОСС");
    }
    else {
        PrintLog("ПОБЕДИТЕЛЬ: ИГРОКИ");
    }
    PrintLog("Продолжительность боя (чистое время): " + to_string(duration) + " сек.");
    vector<Player> sortedPlayers = g_state.players;
    sort(sortedPlayers.begin(), sortedPlayers.end(), [](const Player& a, const Player& b) {
        return a.totalDamage > b.totalDamage;
        });

    PrintLog("--- Топ-3 по нанесенному урону ---");
    for (int i = 0; i < min(3, (int)sortedPlayers.size()); ++i) {
        string status = sortedPlayers[i].isAlive ? "Жив" : "Погиб";
        PrintLog(string(sortedPlayers[i].name) + ": Урон = " + to_string(sortedPlayers[i].totalDamage) + " (" + status + ")");
    }
    for (HANDLE t : threads) CloseHandle(t);
    CloseHandle(hEventStart);
    CloseHandle(hEventPause);
    CloseHandle(hEventResume);
    CloseHandle(hEventTerminate);
    CloseHandle(hEventBossSpecial);
    CloseHandle(hEventServerReady);
    DeleteCriticalSection(&g_state.cs);
    return 0;
}