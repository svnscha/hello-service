// hello_service.c - the smallest real Windows service: start, heartbeat, stop.
//
// Registered as a plain own-process service (no installer needed):
//   sc create hello-service binPath= C:\path\to\hello-service.exe
//   sc start  hello-service        // -> ServiceMain
//   sc stop   hello-service        // -> ServiceCtrlHandler(STOP)
//   sc delete hello-service
//
// It also runs as a normal console program with --console, so the same binary
// demonstrates remote *launch* debugging (dbgsrv) without the SCM involved.
//
// The heartbeat goes to OutputDebugString so it shows in the debugger /
// DebugView. Put breakpoints on ServiceMain and HeartbeatLoop to watch the
// service under the debugger.

#include <windows.h>
#include <stdio.h>
#include <string.h>

static SERVICE_STATUS_HANDLE g_statusHandle;
static SERVICE_STATUS g_status;
static HANDLE g_stopEvent; // NULL in console mode

static void HeartbeatLoop(void)
{
    int beat = 0;
    for (;;)
    {
        char line[64];
        sprintf_s(line, sizeof(line), "[hello-service] heartbeat %d\n", ++beat);
        OutputDebugStringA(line);
        if (g_stopEvent != NULL)
        {
            if (WaitForSingleObject(g_stopEvent, 3000) == WAIT_OBJECT_0)
            {
                return;
            }
        }
        else
        {
            printf("%s", line);
            Sleep(3000);
        }
    }
}

static void WINAPI ServiceCtrlHandler(DWORD control)
{
    if (control == SERVICE_CONTROL_STOP)
    {
        g_status.dwCurrentState = SERVICE_STOP_PENDING;
        SetServiceStatus(g_statusHandle, &g_status);
        SetEvent(g_stopEvent);
    }
}

// Parks the service until a debugger attaches, which is what makes
// deploy -> start -> attach land somewhere useful: the SCM starts the process,
// so without this the debugger arrives after ServiceMain has already run.
//
// The SCM kills a service that takes too long to report RUNNING, so the wait
// reports START_PENDING with a rising checkpoint - each one restarts its
// timeout. Bounded, so starting the service without a debugger still works.
// Returns FALSE when a stop was requested while waiting - the service accepts
// stop the whole time, so a debug session that is cancelled before it attaches
// can still shut this down instead of leaving it parked.
static BOOL WaitForDebugger(DWORD timeoutMs)
{
    DWORD waited = 0;
    DWORD checkpoint = 1;

    g_status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_status.dwControlsAccepted = SERVICE_ACCEPT_STOP;
    g_status.dwCurrentState = SERVICE_START_PENDING;
    g_status.dwWaitHint = 2000;

    while (!IsDebuggerPresent() && waited < timeoutMs)
    {
        if (WaitForSingleObject(g_stopEvent, 0) == WAIT_OBJECT_0)
        {
            OutputDebugStringA("[hello-service] stop requested while waiting for a debugger\n");
            return FALSE;
        }
        if (waited % 1000 == 0)
        {
            g_status.dwCheckPoint = checkpoint++;
            SetServiceStatus(g_statusHandle, &g_status);
        }
        Sleep(200);
        waited += 200;
    }

    OutputDebugStringA(IsDebuggerPresent() ? "[hello-service] debugger attached\n"
                                           : "[hello-service] no debugger, continuing\n");
    return TRUE;
}

static void WINAPI ServiceMain(DWORD argc, LPSTR *argv)
{
    UNREFERENCED_PARAMETER(argc);
    UNREFERENCED_PARAMETER(argv);

    g_statusHandle = RegisterServiceCtrlHandlerA("hello-service", ServiceCtrlHandler);
    if (g_statusHandle == NULL)
    {
        return;
    }

    g_stopEvent = CreateEventA(NULL, TRUE, FALSE, NULL);

    if (!WaitForDebugger(60000))
    {
        g_status.dwCurrentState = SERVICE_STOPPED;
        g_status.dwControlsAccepted = 0;
        g_status.dwCheckPoint = 0;
        SetServiceStatus(g_statusHandle, &g_status);
        return;
    }

    g_status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_status.dwControlsAccepted = SERVICE_ACCEPT_STOP;
    g_status.dwCurrentState = SERVICE_RUNNING;
    g_status.dwCheckPoint = 0;
    g_status.dwWaitHint = 0;
    SetServiceStatus(g_statusHandle, &g_status);
    OutputDebugStringA("[hello-service] started\n");

    HeartbeatLoop();

    OutputDebugStringA("[hello-service] stopped\n");
    g_status.dwCurrentState = SERVICE_STOPPED;
    SetServiceStatus(g_statusHandle, &g_status);
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--console") == 0)
    {
        printf("[hello-service] console mode - Ctrl+C to exit\n");
        HeartbeatLoop();
        return 0;
    }

    SERVICE_TABLE_ENTRYA table[] = {{(LPSTR) "hello-service", ServiceMain}, {NULL, NULL}};
    if (!StartServiceCtrlDispatcherA(table))
    {
        fprintf(stderr,
                "StartServiceCtrlDispatcher failed (%lu). Run under the SCM (sc start hello-service) "
                "or use --console to run as a plain process.\n",
                GetLastError());
        return 1;
    }
    return 0;
}
