package one;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Base64;
import java.util.concurrent.TimeUnit;

public final class Injector {
    private Injector() {}

    public static long inject(byte[] dllBytes) throws IOException, InterruptedException {
        if (dllBytes == null || dllBytes.length < 64 || dllBytes[0] != 'M' || dllBytes[1] != 'Z') {
            throw new IOException("Invalid client DLL.");
        }
        Path tmp = Files.createTempFile("onestep-", ".tmp");
        tmp.toFile().deleteOnExit();
        Files.write(tmp, dllBytes);
        try {
            return inject(tmp);
        } catch (IOException | InterruptedException e) {
            Files.deleteIfExists(tmp);
            throw e;
        }
    }

    public static long inject(Path dllPath) throws IOException, InterruptedException {
        Path abs = dllPath.toAbsolutePath().normalize();
        if (!Files.isRegularFile(abs)) {
            throw new IOException("Client DLL not found: " + abs.getFileName());
        }
        String escapedPath = abs.toString().replace("'", "''");
        String script = buildScript(escapedPath);
        String encoded = Base64.getEncoder().encodeToString(script.getBytes(StandardCharsets.UTF_16LE));

        ProcessBuilder pb = new ProcessBuilder(
            "powershell.exe",
            "-NoProfile",
            "-NonInteractive",
            "-ExecutionPolicy", "Bypass",
            "-EncodedCommand", encoded
        );
        pb.redirectErrorStream(true);
        Process p = pb.start();
        String output = new String(p.getInputStream().readAllBytes(), StandardCharsets.UTF_8).trim();
        if (!p.waitFor(20, TimeUnit.SECONDS)) {
            p.destroyForcibly();
            throw new IOException("Injection timed out.");
        }
        if (p.exitValue() != 0) {
            throw new IOException(output.isEmpty() ? "Injection failed (exit " + p.exitValue() + ")." : output);
        }
        try {
            return Long.parseLong(output);
        } catch (NumberFormatException e) {
            throw new IOException(output.isEmpty() ? "Unexpected injector output." : output);
        }
    }

    static String buildScript(String escapedDllPath) {
        return "$ErrorActionPreference = 'Stop'\n"
            + "$ProgressPreference = 'SilentlyContinue'\n"
            + "$proc = Get-Process -ErrorAction SilentlyContinue | Where-Object { "
            + "($_.ProcessName -eq 'javaw' -or $_.ProcessName -eq 'java') -and "
            + "$_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like '*Minecraft*' } | Select-Object -First 1\n"
            + "if (-not $proc) {\n"
            + "  Write-Output 'Open Minecraft client not found.'\n"
            + "  exit 2\n"
            + "}\n"
            + "$code = @'\n"
            + "using System;\n"
            + "using System.Runtime.InteropServices;\n"
            + "using System.Text;\n"
            + "public static class NativeInjector {\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr OpenProcess(uint access, bool inherit, int pid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr VirtualAllocEx(IntPtr proc, IntPtr addr, UIntPtr size, uint type, uint prot);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool VirtualFreeEx(IntPtr proc, IntPtr addr, UIntPtr size, uint type);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool WriteProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr written);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Unicode, SetLastError = true)] public static extern IntPtr GetModuleHandle(string name);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Ansi, SetLastError = true)] public static extern IntPtr GetProcAddress(IntPtr mod, string name);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr CreateRemoteThread(IntPtr proc, IntPtr attr, UIntPtr stack, IntPtr start, IntPtr param, uint flags, out uint tid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern uint WaitForSingleObject(IntPtr handle, uint ms);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool GetExitCodeThread(IntPtr handle, out uint code);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool CloseHandle(IntPtr handle);\n"
            + "  public static int Inject(int pid, string dllPath) {\n"
            + "    IntPtr hProc = OpenProcess(0x043A, false, pid);\n"
            + "    if (hProc == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "    IntPtr mem = IntPtr.Zero;\n"
            + "    IntPtr hThread = IntPtr.Zero;\n"
            + "    try {\n"
            + "      byte[] bytes = Encoding.Unicode.GetBytes(dllPath + \"\\0\");\n"
            + "      mem = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)bytes.Length, 0x3000, 0x04);\n"
            + "      if (mem == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "      UIntPtr written;\n"
            + "      if (!WriteProcessMemory(hProc, mem, bytes, (UIntPtr)bytes.Length, out written)) return Marshal.GetLastWin32Error();\n"
            + "      IntPtr k32 = GetModuleHandle(\"kernel32.dll\");\n"
            + "      IntPtr loadLib = GetProcAddress(k32, \"LoadLibraryW\");\n"
            + "      if (loadLib == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "      uint tid;\n"
            + "      hThread = CreateRemoteThread(hProc, IntPtr.Zero, UIntPtr.Zero, loadLib, mem, 0, out tid);\n"
            + "      if (hThread == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "      if (WaitForSingleObject(hThread, 10000) != 0) return 1460;\n"
            + "      uint exitCode;\n"
            + "      if (!GetExitCodeThread(hThread, out exitCode) || exitCode == 0) return 1114;\n"
            + "      return 0;\n"
            + "    } finally {\n"
            + "      if (hThread != IntPtr.Zero) CloseHandle(hThread);\n"
            + "      if (mem != IntPtr.Zero) VirtualFreeEx(hProc, mem, UIntPtr.Zero, 0x8000);\n"
            + "      CloseHandle(hProc);\n"
            + "    }\n"
            + "  }\n"
            + "}\n"
            + "'@\n"
            + "Add-Type -TypeDefinition $code -Language CSharp\n"
            + "$err = [NativeInjector]::Inject($proc.Id, '" + escapedDllPath + "')\n"
            + "if ($err -ne 0) {\n"
            + "  Write-Output (\"Injection failed (Win32 error $err).\")\n"
            + "  exit 1\n"
            + "}\n"
            + "Write-Output $proc.Id\n";
    }
}
