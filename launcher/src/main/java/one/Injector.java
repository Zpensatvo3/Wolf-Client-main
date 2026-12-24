package one;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.time.Instant;
import java.util.Base64;
import java.util.concurrent.TimeUnit;

public final class Injector {
    public enum Method { LOAD_LIBRARY, MANUAL_MAP }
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
        return inject(dllBytes, Method.LOAD_LIBRARY);
    }

    public static long inject(byte[] dllBytes, Method method) throws IOException, InterruptedException {
        if (dllBytes == null || dllBytes.length < 64 || dllBytes[0] != 'M' || dllBytes[1] != 'Z') {
            throw new IOException("Invalid client DLL.");
        }
        if (method == Method.MANUAL_MAP) {
            return injectManualMap(dllBytes);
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
        return runPowerShell(buildLoadLibraryScript(escapedPath), null);
    }

    private static long injectManualMap(byte[] dllBytes) throws IOException, InterruptedException {
        return runPowerShell(buildManualMapScript(), Base64.getEncoder().encode(dllBytes));
    }

    private static long runPowerShell(String script, byte[] stdinBytes) throws IOException, InterruptedException {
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
        if (stdinBytes != null) {
            try (OutputStream os = p.getOutputStream()) {
                os.write(stdinBytes);
            }
        }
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

    static String buildLoadLibraryScript(String escapedDllPath) {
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
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool ReadProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr read);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Unicode, SetLastError = true)] public static extern IntPtr GetModuleHandle(string name);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Ansi, SetLastError = true)] public static extern IntPtr GetProcAddress(IntPtr mod, string name);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr CreateRemoteThread(IntPtr proc, IntPtr attr, UIntPtr stack, IntPtr start, IntPtr param, uint flags, out uint tid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern uint WaitForSingleObject(IntPtr handle, uint ms);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool GetExitCodeThread(IntPtr handle, out uint code);\n"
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

    static String buildManualMapScript() {
        return "$ErrorActionPreference = 'Stop'\n"
            + "$ProgressPreference = 'SilentlyContinue'\n"
            + "$b64 = [Console]::In.ReadToEnd().Trim()\n"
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
            + "public static class ManualMapper {\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr OpenProcess(uint access, bool inherit, int pid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr VirtualAllocEx(IntPtr proc, IntPtr addr, UIntPtr size, uint type, uint prot);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool WriteProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr written);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool ReadProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr read);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Unicode, SetLastError = true)] public static extern IntPtr GetModuleHandle(string name);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Ansi, SetLastError = true)] public static extern IntPtr GetProcAddress(IntPtr mod, string name);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr CreateRemoteThread(IntPtr proc, IntPtr attr, UIntPtr stack, IntPtr start, IntPtr param, uint flags, out uint tid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern uint WaitForSingleObject(IntPtr handle, uint ms);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool GetExitCodeThread(IntPtr handle, out uint code);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool CloseHandle(IntPtr handle);\n"
            + "  static ushort U16(byte[] b, int o) { return BitConverter.ToUInt16(b, o); }\n"
            + "  static uint U32(byte[] b, int o) { return BitConverter.ToUInt32(b, o); }\n"
            + "  static ulong U64(byte[] b, int o) { return BitConverter.ToUInt64(b, o); }\n"
            + "  public static int InjectBytes(int pid, byte[] raw) {\n"
            + "    if (raw.Length < 64 || raw[0] != 0x4D || raw[1] != 0x5A) return 193;\n"
            + "    int pe = (int)U32(raw, 0x3C);\n"
            + "    if (pe + 0x18 > raw.Length || U32(raw, pe) != 0x4550) return 193;\n"
            + "    ushort numSections = U16(raw, pe + 6);\n"
            + "    ushort optSize = U16(raw, pe + 20);\n"
            + "    int opt = pe + 24;\n"
            + "    if (U16(raw, opt) != 0x20B) return 193;\n"
            + "    uint entryRva = U32(raw, opt + 16);\n"
            + "    ulong imageBase = U64(raw, opt + 24);\n"
            + "    uint sizeOfImage = U32(raw, opt + 56);\n"
            + "    uint sizeOfHeaders = U32(raw, opt + 60);\n"
            + "    uint importRva = U32(raw, opt + 120);\n"
            + "    uint excRva = U32(raw, opt + 136);\n"
            + "    uint excSize = U32(raw, opt + 140);\n"
            + "    uint relocRva = U32(raw, opt + 152);\n"
            + "    uint relocSize = U32(raw, opt + 156);\n"
            + "    uint tlsRva = U32(raw, opt + 184);\n"
            + "    IntPtr hProc = OpenProcess(0x043A, false, pid);\n"
            + "    if (hProc == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "    try {\n"
            + "      IntPtr remote = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)sizeOfImage, 0x3000, 0x40);\n"
            + "      if (remote == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "      byte[] img = new byte[sizeOfImage];\n"
            + "      Array.Copy(raw, 0, img, 0, (int)Math.Min(sizeOfHeaders, (uint)raw.Length));\n"
            + "      int secOff = opt + optSize;\n"
            + "      for (int i = 0; i < numSections; i++) {\n"
            + "        int s = secOff + i * 40;\n"
            + "        uint vAddr = U32(raw, s + 12);\n"
            + "        uint rSize = U32(raw, s + 16);\n"
            + "        uint rPtr = U32(raw, s + 20);\n"
            + "        if (rSize > 0 && rPtr + rSize <= raw.Length && vAddr + rSize <= sizeOfImage)\n"
            + "          Array.Copy(raw, (int)rPtr, img, (int)vAddr, (int)rSize);\n"
            + "      }\n"
            + "      long delta = remote.ToInt64() - (long)imageBase;\n"
            + "      if (delta != 0 && relocRva != 0 && relocSize > 0) {\n"
            + "        int pos = (int)relocRva;\n"
            + "        int end = pos + (int)relocSize;\n"
            + "        while (pos + 8 <= end) {\n"
            + "          uint page = U32(img, pos);\n"
            + "          uint blkSize = U32(img, pos + 4);\n"
            + "          if (blkSize < 8) break;\n"
            + "          int count = (int)(blkSize - 8) / 2;\n"
            + "          for (int i = 0; i < count; i++) {\n"
            + "            ushort entry = U16(img, pos + 8 + i * 2);\n"
            + "            if ((entry >> 12) == 10) {\n"
            + "              int patch = (int)(page + (uint)(entry & 0xFFF));\n"
            + "              long val = BitConverter.ToInt64(img, patch) + delta;\n"
            + "              Array.Copy(BitConverter.GetBytes(val), 0, img, patch, 8);\n"
            + "            }\n"
            + "          }\n"
            + "          pos += (int)blkSize;\n"
            + "        }\n"
            + "      }\n"
            + "      UIntPtr written;\n"
            + "      if (!WriteProcessMemory(hProc, remote, img, (UIntPtr)img.Length, out written)) return Marshal.GetLastWin32Error();\n"
            + "      IntPtr k32 = GetModuleHandle(\"kernel32.dll\");\n"
            + "      ulong pGetMod = (ulong)GetProcAddress(k32, \"GetModuleHandleA\").ToInt64();\n"
            + "      ulong pLoadLib = (ulong)GetProcAddress(k32, \"LoadLibraryA\").ToInt64();\n"
            + "      ulong pGetProc = (ulong)GetProcAddress(k32, \"GetProcAddress\").ToInt64();\n"
            + "      ulong pRtlAdd = (ulong)GetProcAddress(k32, \"RtlAddFunctionTable\").ToInt64();\n"
            + "      if (pGetMod == 0 || pLoadLib == 0 || pGetProc == 0) return Marshal.GetLastWin32Error();\n"
            + "      byte[] ctx = new byte[80];\n"
            + "      Array.Copy(BitConverter.GetBytes((ulong)remote.ToInt64()), 0, ctx, 0, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes(pLoadLib), 0, ctx, 8, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes(pGetProc), 0, ctx, 16, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes(pRtlAdd), 0, ctx, 24, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes((ulong)importRva), 0, ctx, 32, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes((ulong)excRva), 0, ctx, 40, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes((ulong)((excSize / 12) | ((ulong)entryRva << 32))), 0, ctx, 48, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes(pGetMod), 0, ctx, 56, 8);\n"
            + "      Array.Copy(BitConverter.GetBytes((ulong)tlsRva), 0, ctx, 64, 8);\n"
            + "      IntPtr ctxMem = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)ctx.Length, 0x3000, 0x04);\n"
            + "      if (ctxMem == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "      if (!WriteProcessMemory(hProc, ctxMem, ctx, (UIntPtr)ctx.Length, out written)) return Marshal.GetLastWin32Error();\n"
            + "      var b = new System.Collections.Generic.List<byte>();\n"
            + "      var lbl = new System.Collections.Generic.Dictionary<string, int>();\n"
            + "      var fix = new System.Collections.Generic.List<System.Tuple<int, string>>();\n"
            + "      Action<byte[]> E = xs => b.AddRange(xs);\n"
            + "      Action<string> L = s => lbl[s] = b.Count;\n"
            + "      Action<string> JZ = s => { E(new byte[]{ 0x0F, 0x84 }); fix.Add(Tuple.Create(b.Count, s)); E(new byte[4]); };\n"
            + "      Action<string> JMP = s => { b.Add(0xE9); fix.Add(Tuple.Create(b.Count, s)); E(new byte[4]); };\n"
            + "      E(new byte[]{ 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20 });\n"
            + "      E(new byte[]{ 0x48, 0x89, 0xCB, 0xC7, 0x43, 0x48, 0x01, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0x23, 0x48, 0x8B, 0x43, 0x20, 0x48, 0x85, 0xC0 });\n"
            + "      JZ(\"done_imp\");\n"
            + "      E(new byte[]{ 0xC7, 0x43, 0x48, 0x02, 0x00, 0x00, 0x00, 0x49, 0x01, 0xC4 });\n"
            + "      L(\"desc_loop\");\n"
            + "      E(new byte[]{ 0x41, 0x8B, 0x44, 0x24, 0x0C, 0x85, 0xC0 });\n"
            + "      JZ(\"done_imp\");\n"
            + "      E(new byte[]{ 0x89, 0xC1, 0x48, 0x03, 0x0B, 0xFF, 0x53, 0x38, 0x48, 0x85, 0xC0, 0x75, 0x0C });\n"
            + "      E(new byte[]{ 0x41, 0x8B, 0x4C, 0x24, 0x0C, 0x48, 0x03, 0x0B, 0xFF, 0x53, 0x08, 0x48, 0x85, 0xC0 });\n"
            + "      JZ(\"done_imp\");\n"
            + "      E(new byte[]{ 0x49, 0x89, 0xC5, 0x41, 0x8B, 0x34, 0x24, 0x41, 0x8B, 0x7C, 0x24, 0x10, 0x48, 0x85, 0xF6, 0x75, 0x03, 0x48, 0x89, 0xFE, 0x48, 0x03, 0x33, 0x48, 0x03, 0x3B });\n"
            + "      L(\"thunk_loop\");\n"
            + "      E(new byte[]{ 0x48, 0x8B, 0x16, 0x48, 0x85, 0xD2 });\n"
            + "      JZ(\"next_desc\");\n"
            + "      E(new byte[]{ 0x48, 0xB8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x48, 0x85, 0xD0 });\n"
            + "      JZ(\"by_name\");\n"
            + "      E(new byte[]{ 0x0F, 0xB7, 0xD2 });\n"
            + "      JMP(\"call_gp\");\n"
            + "      L(\"by_name\");\n"
            + "      E(new byte[]{ 0x48, 0x03, 0x13, 0x48, 0x83, 0xC2, 0x02 });\n"
            + "      L(\"call_gp\");\n"
            + "      E(new byte[]{ 0x4C, 0x89, 0xE9, 0xFF, 0x53, 0x10, 0x48, 0x89, 0x07, 0x48, 0x83, 0xC6, 0x08, 0x48, 0x83, 0xC7, 0x08 });\n"
            + "      JMP(\"thunk_loop\");\n"
            + "      L(\"next_desc\");\n"
            + "      E(new byte[]{ 0x49, 0x83, 0xC4, 0x14 });\n"
            + "      JMP(\"desc_loop\");\n"
            + "      L(\"done_imp\");\n"
            + "      E(new byte[]{ 0xC7, 0x43, 0x48, 0x03, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x4B, 0x28, 0x48, 0x85, 0xC9 });\n"
            + "      JZ(\"run_tls\");\n"
            + "      E(new byte[]{ 0x48, 0x8B, 0x43, 0x18, 0x48, 0x85, 0xC0 });\n"
            + "      JZ(\"run_tls\");\n"
            + "      E(new byte[]{ 0x48, 0x03, 0x0B, 0x8B, 0x53, 0x30, 0x4C, 0x8B, 0x03, 0xFF, 0xD0 });\n"
            + "      L(\"run_tls\");\n"
            + "      E(new byte[]{ 0xC7, 0x43, 0x48, 0x04, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x43, 0x40, 0x48, 0x85, 0xC0 });\n"
            + "      JZ(\"call_entry\");\n"
            + "      E(new byte[]{ 0x48, 0x03, 0x03, 0x48, 0x8B, 0x70, 0x18, 0x48, 0x85, 0xF6 });\n"
            + "      JZ(\"call_entry\");\n"
            + "      L(\"tls_loop\");\n"
            + "      E(new byte[]{ 0x48, 0x8B, 0x06, 0x48, 0x85, 0xC0 });\n"
            + "      JZ(\"call_entry\");\n"
            + "      E(new byte[]{ 0x48, 0x8B, 0x0B, 0xBA, 0x01, 0x00, 0x00, 0x00, 0x4D, 0x31, 0xC0, 0xFF, 0xD0, 0x48, 0x83, 0xC6, 0x08 });\n"
            + "      JMP(\"tls_loop\");\n"
            + "      L(\"call_entry\");\n"
            + "      E(new byte[]{ 0xC7, 0x43, 0x48, 0x05, 0x00, 0x00, 0x00, 0x8B, 0x43, 0x34, 0x85, 0xC0 });\n"
            + "      JZ(\"epilogue\");\n"
            + "      E(new byte[]{ 0x48, 0x03, 0x03, 0x48, 0x8B, 0x0B, 0xBA, 0x01, 0x00, 0x00, 0x00, 0x4D, 0x31, 0xC0, 0xFF, 0xD0 });\n"
            + "      L(\"epilogue\");\n"
            + "      E(new byte[]{ 0xC7, 0x43, 0x48, 0x06, 0x00, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x20, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5B, 0xC3 });\n"
            + "      foreach (var f in fix) {\n"
            + "        int d = lbl[f.Item2] - (f.Item1 + 4);\n"
            + "        byte[] db = BitConverter.GetBytes(d);\n"
            + "        b[f.Item1] = db[0]; b[f.Item1+1] = db[1]; b[f.Item1+2] = db[2]; b[f.Item1+3] = db[3];\n"
            + "      }\n"
            + "      byte[] stub = b.ToArray();\n"
            + "      IntPtr stubMem = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)stub.Length, 0x3000, 0x40);\n"
            + "      if (stubMem == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "      if (!WriteProcessMemory(hProc, stubMem, stub, (UIntPtr)stub.Length, out written)) return Marshal.GetLastWin32Error();\n"
            + "      uint tid;\n"
            + "      IntPtr hThread = CreateRemoteThread(hProc, IntPtr.Zero, UIntPtr.Zero, stubMem, ctxMem, 0, out tid);\n"
            + "      if (hThread == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "      WaitForSingleObject(hThread, 10000);\n"
            + "      uint exitCode = 0;\n"
            + "      GetExitCodeThread(hThread, out exitCode);\n"
            + "      byte[] outCtx = new byte[80]; UIntPtr nRead;\n"
            + "      ReadProcessMemory(hProc, ctxMem, outCtx, (UIntPtr)80, out nRead);\n"
            + "      uint stage = BitConverter.ToUInt32(outCtx, 72);\n"
            + "      Console.WriteLine(\"MM pid=\" + pid + \" base=0x\" + remote.ToInt64().ToString(\"X\") + \" stage=\" + stage + \" exit=0x\" + exitCode.ToString(\"X\"));\n"
            + "      CloseHandle(hThread);\n"
            + "      if (stage != 6) return (int)(stage * 1000 + (exitCode != 0 ? 999 : 0));\n"
            + "      return 0;\n"
            + "    } finally {\n"
            + "      CloseHandle(hProc);\n"
            + "    }\n"
            + "  }\n"
            + "}\n"
            + "'@\n"
            + "Add-Type -TypeDefinition $code -Language CSharp\n"
            + "$bytes = [Convert]::FromBase64String($b64)\n"
            + "$err = [ManualMapper]::InjectBytes($proc.Id, $bytes)\n"
            + "if ($err -ne 0) {\n"
            + "  Write-Output (\"Injection failed (Win32 error $err).\")\n"
            + "  exit 1\n"
            + "}\n"
            + "Write-Output $proc.Id\n";
    }
}
