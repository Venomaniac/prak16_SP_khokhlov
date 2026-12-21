#include <windows.h>
#include <iostream>
#include <string>

using namespace std;

int main() {
    setlocale(LC_ALL, "Russian");
    int playerCount = 0;
    cout << "=== УПРАВЛЕНИЕ РЕЙДОМ ===" << endl;
    cout << "Введите количество игроков (от 1 до 10): ";
    cin >> playerCount;
    if (playerCount < 1) playerCount = 1;
    if (playerCount > 10) playerCount = 10;
    HANDLE hEventStart = CreateEvent(NULL, TRUE, FALSE, L"RaidStart");
    HANDLE hEventPause = CreateEvent(NULL, TRUE, FALSE, L"RaidPause");
    HANDLE hEventResume = CreateEvent(NULL, TRUE, FALSE, L"RaidResume");
    HANDLE hEventTerminate = CreateEvent(NULL, TRUE, FALSE, L"RaidTerminate");
    HANDLE hEventServerReady = CreateEvent(NULL, FALSE, FALSE, L"RaidServerReady");
    HANDLE hEventBossSpecial = CreateEvent(NULL, TRUE, FALSE, L"RaidBossSpecial");
    if (!hEventStart || !hEventPause || !hEventResume || !hEventTerminate || !hEventServerReady || !hEventBossSpecial) {
        cerr << "Ошибка создания событий." << endl;
        return 1;
    }
    Sleep(500);
    char exePath[MAX_PATH];
    GetModuleFileNameA(NULL, exePath, MAX_PATH);
    string dir(exePath);
    size_t pos = dir.find_last_of("\\/");
    dir = (pos != string::npos) ? dir.substr(0, pos + 1) : "";
    string serverPath = dir + "server.exe";
    string cmdLine = "\"" + serverPath + "\" " + to_string(playerCount);
    cout << "Запуск игрового сервера: " << cmdLine << endl;
    STARTUPINFOA si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    if (!CreateProcessA(serverPath.c_str(), (LPSTR)cmdLine.c_str(), NULL, NULL, TRUE, 0, NULL, dir.c_str(), &si, &pi))
    {
        cerr << "Ошибка создания процесса. Код: " << GetLastError() << endl;
        return 1;
    }
    cout << "Ожидание инициализации сервера..." << endl;
    WaitForSingleObject(hEventServerReady, INFINITE);
    cout << "Сервер готов. Используйте меню для управления." << endl;
    bool running = true;
    bool isPaused = false;
    while (running) {
        cout << "\n--- Меню управления ---" << endl;
        cout << "1. Начать сражение" << endl;
        cout << "2. Пауза" << endl;
        cout << "3. Продолжить" << endl;
        cout << "4. Досрочное завершение" << endl;
        cout << "5. Выход (дождаться окончания боя)" << endl;
        cout << "Выберите действие: ";

        int choice;
        cin >> choice;
        switch (choice) {
        case 1:
            cout << "Отправлена команда: НАЧАТЬ." << endl;
            SetEvent(hEventStart);
            ResetEvent(hEventPause);
            ResetEvent(hEventResume);
            isPaused = false;
            break;
        case 2:
            if (!isPaused) {
                cout << "Отправлена команда: ПАУЗА." << endl;
                SetEvent(hEventPause);
                ResetEvent(hEventResume);
                isPaused = true;
            }
            else {
                cout << "Сражение уже на паузе." << endl;
            }
            break;
        case 3:
            if (isPaused) {
                cout << "Отправлена команда: ПРОДОЛЖИТЬ." << endl;
                SetEvent(hEventResume);
                ResetEvent(hEventPause);
                isPaused = false;
            }
            else {
                cout << "Сражение не на паузе." << endl;
            }
            break;
        case 4:
            cout << "Отправлена команда: ДОСРОЧНОЕ ЗАВЕРШЕНИЕ." << endl;
            SetEvent(hEventTerminate);
            running = false;
            break;
        case 5:
            cout << "Ожидание естественного завершения сражения..." << endl;
            running = false;
            break;
        default:
            cout << "Неверный выбор." << endl;
        }
    }
    cout << "Ожидание завершения процесса сервера..." << endl;
    WaitForSingleObject(pi.hProcess, INFINITE);
    cout << "Сражение полностью завершено." << endl;
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(hEventStart);
    CloseHandle(hEventPause);
    CloseHandle(hEventResume);
    CloseHandle(hEventTerminate);
    CloseHandle(hEventServerReady);
    CloseHandle(hEventBossSpecial);
    return 0;
}