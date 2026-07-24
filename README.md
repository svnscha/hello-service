# hello-service

The smallest real Windows service, wired up for one-key debugging with
[dap-dbgeng](https://github.com/svnscha/dap-dbgeng). Press F5 in VS Code and the
extension builds, deploys, starts the service, and attaches as the process
spawns - a breakpoint in `ServiceMain` hits with no manual steps. Two
configurations: one against a test box, one against this machine.

## What it does

`hello-service.exe` registers with the SCM, waits in `ServiceMain` until a
debugger attaches (up to a minute, so it still starts without one), then reports
RUNNING and emits an `OutputDebugString` heartbeat every 3 seconds until
stopped. That wait is what makes breakpoints there reliable: the SCM starts the
process, so a debugger attaching afterwards would otherwise always be too late.

Run it with `--console` to get the same loop as a plain program, no SCM
involved.

## One-time target setup

The test box needs SSH (key auth, admin user, PowerShell as default shell).
`dbgsrv` does not need to be installed there: the `Ensure-ProcessServer.ps1`
hook copies the debugger from this machine to `~\.dap-dbgeng\tools` on the
target the first time (about 33 MB) and starts the process server from it.

Register the service once. The path does not have to exist yet - the first F5
deploys the binary over it:

```cmd
sc.exe create hello-service binPath= C:\hello-service.exe
```

Tear down with `sc.exe stop hello-service` and `sc.exe delete hello-service`.

## Debug

Open the folder in VS Code (with the dap-dbgeng extension installed) and pick a
configuration. Either way, set breakpoints in `ServiceMain` or `HeartbeatLoop`
in `src/hello_service.c` and press F5 - the service waits for the debugger, so
they hit reliably.

**Debug Service (Remote)** builds, deploys the exe to the test box, starts the
service, and attaches by process name as it spawns. Adjust the host name and
`connectionString` in `.vscode/launch.json` to your box.

**Debug Service (Local)** debugs the service on this machine. The attach goes
through a **local** `dbgsrv`, which is what keeps VS Code unelevated: a service
runs as LocalSystem in session 0, so *something* has to be elevated to attach to
it, and letting that be dbgsrv is nicer than restarting the editor as
administrator. Register the service once, from an elevated prompt, against a
path your normal session can write to (the deploy hook replaces the file there,
so it must not be a location that needs elevation):

```powershell
$exe = "$env:LOCALAPPDATA\hello-service\hello-service.exe"
New-Item -ItemType Directory -Force (Split-Path $exe) | Out-Null
sc.exe create hello-service binPath= $exe
```

Then start a process server **from an elevated prompt**, once per boot:

```cmd
dbgsrv -t tcp:port=5006
```

The `beforeSession` hook starts one automatically if none is running, and says
so when it is not elevated (fine for debugging your own processes, not for a
service).

Starting the service needs those rights too. Either run VS Code elevated after
all, or grant your own account control of this one service, once, from an
**elevated** PowerShell:

```powershell
$service = 'hello-service'
$raw   = sc.exe sdshow $service 2>&1
$sddl  = (($raw | Where-Object { $_ -match '^\s*D:' }) -join '').Trim()
if (-not $sddl) { throw "cannot read the descriptor of '$service' - is it registered? $($raw -join ' ')" }
$ace   = "(A;;CCLCSWRPWPDTLOCRRC;;;$(([Security.Principal.WindowsIdentity]::GetCurrent()).User.Value))"
$new   = if ($sddl -match '^(D:.*?)(S:.*)$') { $Matches[1] + $ace + $Matches[2] } else { $sddl + $ace }
sc.exe sdset $service $new
```

That appends one allow-ACE for your user (start, stop, query) to the service's
existing security descriptor - so register the service first, or `sdshow`
returns nothing and `sdset` fails with "FAILED 87". Starting and stopping it
then works without elevation, and with an elevated dbgsrv already running, so
does F5.

Nothing here creates services for you: the deploy step replaces a registered
service's binary and fails if there is no such service, on purpose. Registering
one needs administrator rights anyway, so it stays a deliberate one-time step.

Both need the **Debugging Tools for Windows** (the Windows SDK or WDK feature);
`dbgengPath` is left unset so the adapter finds them. The Store version of
WinDbg does not work for the remote configuration: it does not allow loading its
own `dbghelp.dll`, which the engine needs for process-server connections.

## Build without VS Code

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug
```
