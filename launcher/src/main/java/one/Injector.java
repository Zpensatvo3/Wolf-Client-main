package one;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Base64;
import java.util.concurrent.TimeUnit;

public final class Injector {
    private Injector() {}

    public static long inject(Path dllPath) throws IOException, InterruptedException {
        Path abs = dllPath.toAbsolutePath().normalize();
        if (!Files.isRegularFile(abs)) {
            throw new IOException("Client DLL not found: " + abs.getFileName());
        }
        return inject(Files.readAllBytes(abs));
    }

    public static long inject(byte[] dllBytes) throws IOException, InterruptedException {
        if (dllBytes == null || dllBytes.length < 64 || dllBytes[0] != 'M' || dllBytes[1] != 'Z') {
            throw new IOException("Invalid client DLL.");
        }
        String script = buildMemoryScript();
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
        byte[] b64 = Base64.getEncoder().encode(dllBytes);
        try (OutputStream os = p.getOutputStream()) {
            os.write(b64);
        }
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

    static String buildMemoryScript() {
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
            + "using System.Text;\n"
            + "public static class NativeInjector {\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr OpenProcess(uint access, bool inherit, int pid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr VirtualAllocEx(IntPtr proc, IntPtr addr, UIntPtr size, uint type, uint prot);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool WriteProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr written);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Ansi, SetLastError = true)] public static extern IntPtr LoadLibraryA(string name);\n"
            + "  [DllImport(\"kernel32.dll\", CharSet = CharSet.Ansi, SetLastError = true)] public static extern IntPtr GetProcAddress(IntPtr mod, string name);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern IntPtr CreateRemoteThread(IntPtr proc, IntPtr attr, UIntPtr stack, IntPtr start, IntPtr param, uint flags, out uint tid);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern uint WaitForSingleObject(IntPtr handle, uint ms);\n"
            + "  [DllImport(\"kernel32.dll\", SetLastError = true)] public static extern bool CloseHandle(IntPtr handle);\n"
            + "  static ushort U16(byte[] b, int o) { return BitConverter.ToUInt16(b, o); }\n"
            + "  static uint U32(byte[] b, int o) { return BitConverter.ToUInt32(b, o); }\n"
            + "  static ulong U64(byte[] b, int o) { return BitConverter.ToUInt64(b, o); }\n"
            + "  static string Str(byte[] b, int o) {\n"
            + "    int e = o; while (e < b.Length && b[e] != 0) e++;\n"
            + "    return Encoding.ASCII.GetString(b, o, e - o);\n"
            + "  }\n"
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
            + "    uint relocRva = U32(raw, opt + 152);\n"
            + "    uint relocSize = U32(raw, opt + 156);\n"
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
            + "      long delta = (long)(ulong)remote.ToInt64() - (long)imageBase;\n"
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
            + "      if (importRva != 0) {\n"
            + "        int desc = (int)importRva;\n"
            + "        while (U32(img, desc + 12) != 0) {\n"
            + "          string dllName = Str(img, (int)U32(img, desc + 12));\n"
            + "          IntPtr hMod = LoadLibraryA(dllName);\n"
            + "          if (hMod == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "          int oft = (int)(U32(img, desc) != 0 ? U32(img, desc) : U32(img, desc + 16));\n"
            + "          int ft = (int)U32(img, desc + 16);\n"
            + "          while (true) {\n"
            + "            ulong thunk = U64(img, oft);\n"
            + "            if (thunk == 0) break;\n"
            + "            IntPtr fn;\n"
            + "            if ((thunk & 0x8000000000000000UL) != 0) {\n"
            + "              fn = GetProcAddress(hMod, (string)null);\n"
            + "            } else {\n"
            + "              string fnName = Str(img, (int)thunk + 2);\n"
            + "              fn = GetProcAddress(hMod, fnName);\n"
            + "            }\n"
            + "            if (fn == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "            Array.Copy(BitConverter.GetBytes(fn.ToInt64()), 0, img, ft, 8);\n"
            + "            oft += 8; ft += 8;\n"
            + "          }\n"
            + "          desc += 20;\n"
            + "        }\n"
            + "      }\n"
            + "      UIntPtr written;\n"
            + "      if (!WriteProcessMemory(hProc, remote, img, (UIntPtr)img.Length, out written)) return Marshal.GetLastWin32Error();\n"
            + "      if (entryRva != 0) {\n"
            + "        ulong entryAddr = (ulong)remote.ToInt64() + entryRva;\n"
            + "        byte[] stub = new byte[34];\n"
            + "        stub[0] = 0x48; stub[1] = 0x83; stub[2] = 0xEC; stub[3] = 0x28;\n"
            + "        stub[4] = 0x48; stub[5] = 0xB9;\n"
            + "        Array.Copy(BitConverter.GetBytes((ulong)remote.ToInt64()), 0, stub, 6, 8);\n"
            + "        stub[14] = 0xBA; stub[15] = 0x01; stub[16] = 0x00; stub[17] = 0x00; stub[18] = 0x00;\n"
            + "        stub[19] = 0x4D; stub[20] = 0x31; stub[21] = 0xC0;\n"
            + "        stub[22] = 0x48; stub[23] = 0xB8;\n"
            + "        Array.Copy(BitConverter.GetBytes(entryAddr), 0, stub, 24, 8);\n"
            + "        stub[32] = 0xFF; stub[33] = 0xD0;\n"
            + "        byte[] fullStub = new byte[39];\n"
            + "        Array.Copy(stub, 0, fullStub, 0, 34);\n"
            + "        fullStub[34] = 0x48; fullStub[35] = 0x83; fullStub[36] = 0xC4; fullStub[37] = 0x28; fullStub[38] = 0xC3;\n"
            + "        IntPtr stubMem = VirtualAllocEx(hProc, IntPtr.Zero, (UIntPtr)fullStub.Length, 0x3000, 0x40);\n"
            + "        if (stubMem == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "        if (!WriteProcessMemory(hProc, stubMem, fullStub, (UIntPtr)fullStub.Length, out written)) return Marshal.GetLastWin32Error();\n"
            + "        uint tid;\n"
            + "        IntPtr hThread = CreateRemoteThread(hProc, IntPtr.Zero, UIntPtr.Zero, stubMem, IntPtr.Zero, 0, out tid);\n"
            + "        if (hThread == IntPtr.Zero) return Marshal.GetLastWin32Error();\n"
            + "        WaitForSingleObject(hThread, 10000);\n"
            + "        CloseHandle(hThread);\n"
            + "      }\n"
            + "      return 0;\n"
            + "    } finally {\n"
            + "      CloseHandle(hProc);\n"
            + "    }\n"
            + "  }\n"
            + "}\n"
            + "'@\n"
            + "Add-Type -TypeDefinition $code -Language CSharp\n"
            + "$bytes = [Convert]::FromBase64String($b64)\n"
            + "$err = [NativeInjector]::InjectBytes($proc.Id, $bytes)\n"
            + "if ($err -ne 0) {\n"
            + "  Write-Output (\"Injection failed (Win32 error $err).\")\n"
            + "  exit 1\n"
            + "}\n"
            + "Write-Output $proc.Id\n";
    }
}
