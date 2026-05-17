#include <windows.h>
#include <iostream>
#include <string>
#include <vector>
#include <strsafe.h>

using namespace std;

CRITICAL_SECTION g_csConsole;

void ChildProcessLogic(int id, HANDLE hStartEvent, HANDLE hSemaphore, HANDLE hOutputMutex) {
    WaitForSingleObject(hStartEvent, INFINITE);

    DWORD waitResult = WaitForSingleObject(hSemaphore, INFINITE);

    if (waitResult == WAIT_OBJECT_0) {
        WaitForSingleObject(hOutputMutex, INFINITE);
        cout << " [Process ‘ << id << ’] Operating within the semaphore limit..." << endl;
        ReleaseMutex(hOutputMutex);

        Sleep(1000 + (id * 200));

        WaitForSingleObject(hOutputMutex, INFINITE);
        cout << " [Process " << id << "] is shutting down." << endl;
        ReleaseMutex(hOutputMutex);

        ReleaseSemaphore(hSemaphore, 1, NULL);
    }
}

int main(int argc, char* argv[]) {
    SetConsoleCP(1251);
    SetConsoleOutputCP(1251);

    InitializeCriticalSection(&g_csConsole);

    if (argc >= 6 && string(argv[1]) == "child") {
        int id = stoi(argv[2]);
        HANDLE hStartEvent = (HANDLE)(uintptr_t)stoull(argv[3]);
        HANDLE hSemaphore = (HANDLE)(uintptr_t)stoull(argv[4]);
        HANDLE hOutputMutex = (HANDLE)(uintptr_t)stoull(argv[5]);

        ChildProcessLogic(id, hStartEvent, hSemaphore, hOutputMutex);
        return 0;
    }

    HANDLE hSingleInstanceMutex = CreateMutexA(NULL, TRUE, "Local\\MyUniqueLabMutexName");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        cerr << "Error: The programm is already running!" << endl;
        return 1;
    }

    cout << " The main process has been started. ID: " << GetCurrentProcessId() << endl;

    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = NULL;

    HANDLE hSemaphore = CreateSemaphoreA(&sa, 3, 3, NULL);

    HANDLE hStartEvent = CreateEventA(&sa, TRUE, FALSE, NULL);

    HANDLE hOutputMutex = CreateMutexA(&sa, FALSE, NULL);

    const int NUM_CHILDREN = 10;
    vector<HANDLE> childHandles;
    vector<PROCESS_INFORMATION> childInfoList;

    char szFileName[MAX_PATH];
    GetModuleFileNameA(NULL, szFileName, MAX_PATH);

    cout << " Launching " << NUM_CHILDREN << " child processes..." << endl;

    for (int i = 0; i < NUM_CHILDREN; ++i) {
        PROCESS_INFORMATION pi;
        STARTUPINFOA si;
        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        ZeroMemory(&pi, sizeof(pi));

        string cmdLine = "\"" + string(szFileName) + "\" child " +
            to_string(i) + " " +
            to_string((uintptr_t)hStartEvent) + " " +
            to_string((uintptr_t)hSemaphore) + " " +
            to_string((uintptr_t)hOutputMutex);


        BOOL result = CreateProcessA(
            NULL,
            &cmdLine[0],
            NULL, NULL,
            TRUE,
            0, NULL, NULL, &si, &pi
        );

        if (result) {
            childHandles.push_back(pi.hProcess);
            childInfoList.push_back(pi);
        }
        else {
            cerr << " Failed to create the process " << i << ". Error: " << GetLastError() << endl;
        }
    }

    Sleep(500);
    SetEvent(hStartEvent);

    HANDLE hTimer = CreateWaitableTimerA(NULL, TRUE, "MyWaitableTimer");
    LARGE_INTEGER liDueTime;
    liDueTime.QuadPart = -50000000LL;
    
    WaitForSingleObject(hOutputMutex, INFINITE);
    cout << " Main: Timer set to 5 seconds..." << endl;
    ReleaseMutex(hOutputMutex);

    SetWaitableTimer(hTimer, &liDueTime, 0, NULL, NULL, 0);

    WaitForSingleObject(hTimer, INFINITE);
    cout << " Main: 5 seconds have elapsed. Checking process status..." << endl;

    for (int i = 0; i < childHandles.size(); ++i) {
        DWORD res = WaitForSingleObject(childHandles[i], 0);
        if (res == WAIT_OBJECT_0) {
            cout << " -> Process " << i << " COMPLETED." << endl;
        }
        else if (res == WAIT_TIMEOUT) {
            cout << " -> Process " << i << " STILL WORKING." << endl;
        }
    }

    cout << " Main: Waiting for the remaining processes to complete..." << endl;
    WaitForMultipleObjects(childHandles.size(), childHandles.data(), TRUE, INFINITE);

    for (auto& pi : childInfoList) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    CloseHandle(hSemaphore);
    CloseHandle(hStartEvent);
    CloseHandle(hOutputMutex);
    CloseHandle(hTimer);
    CloseHandle(hSingleInstanceMutex);
    DeleteCriticalSection(&g_csConsole);

    cout << " All done." << endl;
    return 0;
}