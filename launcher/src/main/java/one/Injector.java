package one;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.time.Instant;
import java.util.Base64;
import java.util.concurrent.TimeUnit;

public final class Injector {
    public enum Method { NT_LDR_LOAD, THREAD_HIJACK }

    private static final Path LOG = Path.of(
        System.getenv().getOrDefault("LOCALAPPDATA", System.getProperty("java.io.tmpdir")),
        "OneStep", "inject.log"
    );

    private Injector() {}

    private static void log(String msg) {
        try {
            Files.createDirectories(LOG.getParent());
            Files.writeString(LOG, Instant.now() + " " + msg + System.lineSeparator(),
                StandardOpenOption.CREATE, StandardOpenOption.APPEND);
        } catch (IOException ignored) {}
    }

    public static long inject(byte[] dllBytes) throws IOException, InterruptedException {
        return inject(dllBytes, Method.NT_LDR_LOAD);
    }

    public static long inject(byte[] dllBytes, Method method) throws IOException, InterruptedException {
        if (dllBytes == null || dllBytes.length < 64 || dllBytes[0] != 'M' || dllBytes[1] != 'Z') {
            throw new IOException("Invalid client DLL.");
        }
        Path tmp = Files.createTempFile("onestep-", ".tmp");
        tmp.toFile().deleteOnExit();
        Files.write(tmp, dllBytes);
        try {
            return inject(tmp, method);
        } catch (IOException | InterruptedException e) {
            Files.deleteIfExists(tmp);
            throw e;
        }
    }

    public static long inject(Path dllPath) throws IOException, InterruptedException {
        return inject(dllPath, Method.NT_LDR_LOAD);
    }

    public static long inject(Path dllPath, Method method) throws IOException, InterruptedException {
        Path abs = dllPath.toAbsolutePath().normalize();
        if (!Files.isRegularFile(abs)) {
            throw new IOException("Client DLL not found: " + abs.getFileName());
        }
        String escapedPath = abs.toString().replace("'", "''");
        String script = method == Method.THREAD_HIJACK
            ? buildHijackScript(escapedPath)
            : buildNtLdrScript(escapedPath);
        return runPowerShell(script);
    }

    private static long runPowerShell(String script) throws IOException, InterruptedException {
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
        if (!output.isEmpty()) log(output);
        if (!p.waitFor(20, TimeUnit.SECONDS)) {
            p.destroyForcibly();
            log("TIMEOUT");
            throw new IOException("Injection timed out.");
        }
        if (p.exitValue() != 0) {
            throw new IOException(output.isEmpty() ? "Injection failed (exit " + p.exitValue() + ")." : output.lines().reduce((a, b) -> b).orElse(output));
        }
        String last = output.lines().reduce((a, b) -> b).orElse("");
        try {
            return Long.parseLong(last);
        } catch (NumberFormatException e) {
            throw new IOException(output.isEmpty() ? "Unexpected injector output." : last);
        }
    }

    private static String findProcessHeader() {
        return "$ErrorActionPreference = 'Stop'\n"
            + "$ProgressPreference = 'SilentlyContinue'\n"
            + "$proc = Get-Process -ErrorAction SilentlyContinue | Where-Object { "
            + "($_.ProcessName -eq 'javaw' -or $_.ProcessName -eq 'java') -and "
            + "$_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like '*Minecraft*' } | Select-Object -First 1\n"
            + "if (-not $proc) {\n"
            + "  Write-Output 'Open Minecraft client not found.'\n"
            + "  exit 2\n"
            + "}\n";
    }

    static String buildNtLdrScript(String escapedDllPath) {
        return findProcessHeader()
            + "$code = @'\n"
            + "using System;\n"
            + "using System.Runtime.InteropServices;\n"
            + "using System.Text;\n"
            + "public static class NtLdrInjector {\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr OpenProcess(uint access, bool inherit, int pid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr VirtualAllocEx(IntPtr proc, IntPtr addr, UIntPtr size, uint type, uint prot);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool WriteProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr written);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool ReadProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr read);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Unicode, SetLastError = true)] public static extern IntPtr GetModuleHandle(string name);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Ansi, SetLastError = true)] public static extern IntPtr GetProcAddress(IntPtr mod, string name);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern uint WaitForSingleObject(IntPtr handle, uint ms);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool GetExitCodeThread(IntPtr handle, out uint code);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool CloseHandle(IntPtr handle);\n"
            + "  [DllImport(\"ntdll.dll\")] public static extern int NtCreateThreadEx(out IntPtr hThread, uint access, IntPtr objAttr, IntPtr hProc, IntPtr start, IntPtr param, uint flags, UIntPtr zeroBits, UIntPtr stackSize, UIntPtr maxStack, IntPtr attrList);\n"
            + "  public static int Inject(int pid, string dllPath) {\n"
            + "    IntPtr hProc = OpenProcess(0x043A, false, pid);\n"
            + "    if (hProc == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "    try {\n"
            + "      IntPtr ntdll = GetModuleHandle(\"ntdll.dll\");\n"
            + "      ulong pLdr = (ulong)GetProcAddress(ntdll, \"LdrLoadDll\").ToInt64();\n"
            + "      if (pLdr == 0) return Marshal.GetLastWin32Error();\n"
            + "      byte[] pathBytes = Encoding.Unicode.GetBytes(dllPath + \"\\0\");\n"
            + "      ushort byteLen = (ushort)(pathBytes.Length - 2);\n"
            + "      IntPtr remoteStr = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)pathBytes.Length, 0x3000, 0x04);\n"
            + "      if (remoteStr == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "      UIntPtr w;\n"
            + "      if (!WriteProcessMemory(hProc, remoteStr, pathBytes, (UIntPtr)pathBytes.Length, out w)) return Marshal.GetLastWin32Error();\n"
            + "      // ctx: [0..15]=UNICODE_STRING(len,maxlen,pad,buf), [16..23]=LdrLoadDll, [24..31]=outHMod\n"
            + "      byte[] ctx = new byte[32];\n"
            + "      Array.Copy(BitConverter.GetBytes(byteLen), 0, ctx, 0, 2);\n"
            + "      Array.Copy(BitConverter.GetBytes((ushort)pathBytes.Length), 0, ctx, 2, 2);\n"
            + "      Array.Copy(BitConverter.GetBytes((ulong)remoteStr.ToInt64()), 0, ctx, 8, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes(pLdr), 0, ctx, 16, 8);\n"
            + "      IntPtr ctxMem = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)32, 0x3000, 0x04);\n"
            + "      if (ctxMem == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "      if (!WriteProcessMemory(hProc, ctxMem, ctx, (UIntPtr)32, out w)) return Marshal.GetLastWin32Error();\n"
            + "      // stub(rcx=ctxMem): LdrLoadDll(NULL, NULL, &uniStr, &outHMod)\n"
            + "      byte[] stub = new byte[] {\n"
            + "        0x48, 0x83, 0xEC, 0x28,\n"
            + "        0x48, 0x89, 0xC8,\n"
            + "        0x4C, 0x8D, 0x48, 0x18,\n"
            + "        0x49, 0x89, 0xC0,\n"
            + "        0x31, 0xC9,\n"
            + "        0x31, 0xD2,\n"
            + "        0xFF, 0x50, 0x10,\n"
            + "        0x48, 0x83, 0xC4, 0x28,\n"
            + "        0xC3\n"
            + "      };\n"
            + "      IntPtr stubMem = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)stub.Length, 0x3000, 0x40);\n"
            + "      if (stubMem == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "      if (!WriteProcessMemory(hProc, stubMem, stub, (UIntPtr)stub.Length, out w)) return Marshal.GetLastWin32Error();\n"
            + "      IntPtr hThread;\n"
            + "      int nt = NtCreateThreadEx(out hThread, 0x1FFFFF, IntPtr.Zero, hProc, stubMem, ctxMem, 0, UIntPtr.Zero, UIntPtr.Zero, UIntPtr.Zero, IntPtr.Zero);\n"
            + "      if (nt != 0 || hThread == IntPtr.Zero) return nt != 0 ? nt : Marshal.GetLastWin32Error();\n"
            + "      WaitForSingleObject(hThread, 10000);\n"
            + "      uint exit = 0; GetExitCodeThread(hThread, out exit);\n"
            + "      byte[] outCtx = new byte[32]; UIntPtr r;\n"
            + "      ReadProcessMemory(hProc, ctxMem, outCtx, (UIntPtr)32, out r);\n"
            + "      ulong hMod = BitConverter.ToUInt64(outCtx, 24);\n"
            + "      Console.WriteLine(\"NT_LDR pid=\" + pid + \" hMod=0x\" + hMod.ToString(\"X\") + \" ntstatus=0x\" + exit.ToString(\"X\"));\n"
            + "      CloseHandle(hThread);\n"
            + "      return hMod == 0 ? (int)(exit != 0 ? exit : 1114) : 0;\n"
            + "    } finally { CloseHandle(hProc); }\n"
            + "  }\n"
            + "}\n"
            + "'@\n"
            + "Add-Type -TypeDefinition $code -Language CSharp\n"
            + "$err = [NtLdrInjector]::Inject($proc.Id, '" + escapedDllPath + "')\n"
            + "if ($err -ne 0) {\n"
            + "  Write-Output (\"Injection failed (0x\" + $err.ToString('X') + \").\")\n"
            + "  exit 1\n"
            + "}\n"
            + "Write-Output $proc.Id\n";
    }

    static String buildHijackScript(String escapedDllPath) {
        return findProcessHeader()
            + "$code = @'\n"
            + "using System;\n"
            + "using System.Runtime.InteropServices;\n"
            + "using System.Text;\n"
            + "using System.Threading;\n"
            + "public static class HijackInjector {\n"
            + "  [StructLayout(LayoutKind.Sequential)] struct THREADENTRY32 { public uint dwSize, cntUsage, th32ThreadID, th32OwnerProcessID; public int tpBasePri, tpDeltaPri; public uint dwFlags; }\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern IntPtr VirtualAllocEx(IntPtr proc, IntPtr addr, UIntPtr size, uint type, uint prot);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern bool WriteProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr written);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern bool ReadProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr read);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr GetModuleHandle(string name);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Ansi, SetLastError = true)] static extern IntPtr GetProcAddress(IntPtr mod, string name);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern IntPtr CreateToolhelp32Snapshot(uint flags, uint pid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern bool Thread32First(IntPtr snap, ref THREADENTRY32 te);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern bool Thread32Next(IntPtr snap, ref THREADENTRY32 te);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern IntPtr OpenThread(uint access, bool inherit, uint tid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern uint SuspendThread(IntPtr hThread);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern uint ResumeThread(IntPtr hThread);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern bool GetThreadContext(IntPtr hThread, IntPtr ctx);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern bool SetThreadContext(IntPtr hThread, IntPtr ctx);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] static extern bool CloseHandle(IntPtr handle);\n"
            + "  static uint FindThread(int pid) {\n"
            + "    IntPtr snap = CreateToolhelp32Snapshot(0x04, 0);\n"
            + "    if (snap == IntPtr.Zero || snap == (IntPtr)(-1)) return 0;\n"
            + "    try {\n"
            + "      THREADENTRY32 te = new THREADENTRY32(); te.dwSize = (uint)Marshal.SizeOf(typeof(THREADENTRY32));\n"
            + "      if (!Thread32First(snap, ref te)) return 0;\n"
            + "      do { if (te.th32OwnerProcessID == (uint)pid) return te.th32ThreadID; } while (Thread32Next(snap, ref te));\n"
            + "      return 0;\n"
            + "    } finally { CloseHandle(snap); }\n"
            + "  }\n"
            + "  public static int Inject(int pid, string dllPath) {\n"
            + "    uint tid = FindThread(pid);\n"
            + "    if (tid == 0) return 87;\n"
            + "    IntPtr hProc = OpenProcess(0x043A, false, pid);\n"
            + "    if (hProc == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "    IntPtr hThread = OpenThread(0x001A, false, tid);\n"
            + "    if (hThread == IntPtr.Zero) { CloseHandle(hProc); return Marshal.GetLastWin32Error(); }\n"
            + "    IntPtr tCtx = Marshal.AllocHGlobal(1232);\n"
            + "    try {\n"
            + "      for (int i = 0; i < 1232; i++) Marshal.WriteByte(tCtx, i, 0);\n"
            + "      Marshal.WriteInt32(tCtx, 48, 0x10001F);\n"
            + "      if (SuspendThread(hThread) == 0xFFFFFFFF) return Marshal.GetLastWin32Error();\n"
            + "      if (!GetThreadContext(hThread, tCtx)) { ResumeThread(hThread); return Marshal.GetLastWin32Error(); }\n"
            + "      ulong oldRip = (ulong)Marshal.ReadInt64(tCtx, 248);\n"
            + "      IntPtr ntdll = GetModuleHandle(\"ntdll.dll\");\n"
            + "      ulong pLdr = (ulong)GetProcAddress(ntdll, \"LdrLoadDll\").ToInt64();\n"
            + "      byte[] pathBytes = Encoding.Unicode.GetBytes(dllPath + \"\\0\");\n"
            + "      IntPtr remoteStr = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)pathBytes.Length, 0x3000, 0x04);\n"
            + "      UIntPtr w;\n"
            + "      WriteProcessMemory(hProc, remoteStr, pathBytes, (UIntPtr)pathBytes.Length, out w);\n"
            + "      // data block: [0..15]=UNICODE_STRING, [16..23]=pLdr, [24..31]=outHMod, [32..39]=done, [40..47]=oldRip\n"
            + "      byte[] data = new byte[48];\n"
            + "      Array.Copy(BitConverter.GetBytes((ushort)(pathBytes.Length - 2)), 0, data, 0, 2);\n"
            + "      Array.Copy(BitConverter.GetBytes((ushort)pathBytes.Length), 0, data, 2, 2);\n"
            + "      Array.Copy(BitConverter.GetBytes((ulong)remoteStr.ToInt64()), 0, data, 8, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes(pLdr), 0, data, 16, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes(oldRip), 0, data, 40, 8);\n"
            + "      IntPtr dataMem = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)48, 0x3000, 0x04);\n"
            + "      WriteProcessMemory(hProc, dataMem, data, (UIntPtr)48, out w);\n"
            + "      byte[] stub = new byte[] {\n"
            + "        0x9C, 0x50, 0x51, 0x52, 0x53, 0x55, 0x56, 0x57, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53,\n"
            + "        0x48, 0x89, 0xE5, 0x48, 0x83, 0xE4, 0xF0, 0x48, 0x83, 0xEC, 0x20,\n"
            + "        0x48, 0xB8, 0,0,0,0,0,0,0,0,\n"
            + "        0x4C, 0x8D, 0x48, 0x18,\n"
            + "        0x49, 0x89, 0xC0,\n"
            + "        0x31, 0xC9, 0x31, 0xD2,\n"
            + "        0xFF, 0x50, 0x10,\n"
            + "        0x48, 0xB8, 0,0,0,0,0,0,0,0,\n"
            + "        0xC7, 0x40, 0x20, 0x01, 0x00, 0x00, 0x00,\n"
            + "        0x48, 0x89, 0xEC,\n"
            + "        0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5F, 0x5E, 0x5D, 0x5B, 0x5A, 0x59, 0x58, 0x9D,\n"
            + "        0xFF, 0x25, 0x00, 0x00, 0x00, 0x00,\n"
            + "        0,0,0,0,0,0,0,0\n"
            + "      };\n"
            + "      Array.Copy(BitConverter.GetBytes((ulong)dataMem.ToInt64()), 0, stub, 29, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes((ulong)dataMem.ToInt64()), 0, stub, 53, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes(oldRip), 0, stub, stub.Length - 8, 8);\n"
            + "      IntPtr stubMem = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)stub.Length, 0x3000, 0x40);\n"
            + "      WriteProcessMemory(hProc, stubMem, stub, (UIntPtr)stub.Length, out w);\n"
            + "      Marshal.WriteInt64(tCtx, 248, stubMem.ToInt64());\n"
            + "      SetThreadContext(hThread, tCtx);\n"
            + "      ResumeThread(hThread);\n"
            + "      byte[] outData = new byte[48]; UIntPtr r;\n"
            + "      for (int i = 0; i < 100; i++) {\n"
            + "        Thread.Sleep(50);\n"
            + "        ReadProcessMemory(hProc, dataMem, outData, (UIntPtr)48, out r);\n"
            + "        if (BitConverter.ToUInt32(outData, 32) == 1) break;\n"
            + "      }\n"
            + "      ulong hMod = BitConverter.ToUInt64(outData, 24);\n"
            + "      Console.WriteLine(\"HIJACK pid=\" + pid + \" tid=\" + tid + \" hMod=0x\" + hMod.ToString(\"X\"));\n"
            + "      return hMod == 0 ? 1114 : 0;\n"
            + "    } finally { Marshal.FreeHGlobal(tCtx); CloseHandle(hThread); CloseHandle(hProc); }\n"
            + "  }\n"
            + "}\n"
            + "'@\n"
            + "Add-Type -TypeDefinition $code -Language CSharp\n"
            + "$err = [HijackInjector]::Inject($proc.Id, '" + escapedDllPath + "')\n"
            + "if ($err -ne 0) {\n"
            + "  Write-Output (\"Injection failed (0x\" + $err.ToString('X') + \").\")\n"
            + "  exit 1\n"
            + "}\n"
            + "Write-Output $proc.Id\n";
    }
}
