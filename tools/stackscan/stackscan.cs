// Tu-154M MSFS port diagnostics (01/12): read-only stack scan of a frozen process.
// For every thread: RIP + every qword on its stack (from RSP up to 1 MB) that points into one of the named modules.
//   stackscan.exe <pid> <moduleSubstring>[,<moduleSubstring>...] [maxPerThread]
// Output lines: T<tid> RIP <module>+<rva> | T<tid> [<depth>] <module>+<rva>
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;

static class StackScan {
  [DllImport("kernel32")] static extern IntPtr OpenProcess(uint a, bool i, int pid);
  [DllImport("kernel32")] static extern IntPtr OpenThread(uint a, bool i, int tid);
  [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);
  [DllImport("kernel32")] static extern uint SuspendThread(IntPtr h);
  [DllImport("kernel32")] static extern uint ResumeThread(IntPtr h);
  [DllImport("kernel32")] static extern bool GetThreadContext(IntPtr h, IntPtr ctx);
  [DllImport("kernel32")] static extern bool ReadProcessMemory(IntPtr p, IntPtr a, byte[] b, int n, out IntPtr r);

  static void Main(string[] a) {
    int pid = int.Parse(a[0]);
    string[] subs = a[1].Split(',');
    int maxPer = a.Length > 2 ? int.Parse(a[2]) : 60;
    var p = Process.GetProcessById(pid);
    var mods = new List<Tuple<string, long, long>>();
    foreach (ProcessModule m in p.Modules) {
      foreach (var s in subs) if (m.ModuleName.IndexOf(s, StringComparison.OrdinalIgnoreCase) >= 0) {
        mods.Add(Tuple.Create(m.ModuleName, m.BaseAddress.ToInt64(), (long)m.ModuleMemorySize)); break; }
    }
    foreach (var m in mods) Console.WriteLine("MOD " + m.Item1 + " " + m.Item2.ToString("X") + " " + m.Item3);
    IntPtr hp = OpenProcess(0x0010 | 0x0400, false, pid);   // VM_READ | QUERY_INFORMATION
    IntPtr ctx = Marshal.AllocHGlobal(1232 + 16);
    IntPtr ctxA = new IntPtr((ctx.ToInt64() + 15) & ~15L);
    foreach (ProcessThread t in p.Threads) {
      IntPtr ht = OpenThread(0x0008 | 0x0002, false, t.Id);   // GET_CONTEXT | SUSPEND_RESUME
      if (ht == IntPtr.Zero) continue;
      for (int i = 0; i < 1232; i++) Marshal.WriteByte(ctxA, i, 0);
      Marshal.WriteInt32(ctxA, 0x30, 0x100001 | 0x100002);   // CONTEXT_CONTROL | CONTEXT_INTEGER
      SuspendThread(ht);
      bool ok = GetThreadContext(ht, ctxA);
      ResumeThread(ht);
      CloseHandle(ht);
      if (!ok) continue;
      long rsp = Marshal.ReadInt64(ctxA, 0x98), rip = Marshal.ReadInt64(ctxA, 0xF8);
      var hits = new List<string>();
      string ripS = Where(mods, rip);
      byte[] buf = new byte[4096];
      long addr = rsp & ~4095L;
      int depth = 0;
      for (int page = 0; page < 256 && hits.Count < maxPer; page++, addr += 4096) {
        IntPtr rd;
        if (!ReadProcessMemory(hp, new IntPtr(addr), buf, 4096, out rd)) break;
        for (int o = 0; o < 4096 && hits.Count < maxPer; o += 8) {
          if (addr + o < rsp) continue;
          long v = BitConverter.ToInt64(buf, o);
          string w = Where(mods, v);
          if (w != null) hits.Add("[" + (depth++) + "] " + w);
        }
      }
      if (hits.Count == 0 && ripS == null) continue;
      Console.WriteLine("T" + t.Id + " state " + t.ThreadState + (t.ThreadState == ThreadState.Wait ? "/" + t.WaitReason : "") +
        " cpu " + t.TotalProcessorTime.TotalSeconds.ToString("F1") + " RIP " + (ripS ?? rip.ToString("X")));
      foreach (var h in hits) Console.WriteLine("  " + h);
    }
  }
  static string Where(List<Tuple<string, long, long>> mods, long v) {
    foreach (var m in mods) if (v >= m.Item2 && v < m.Item2 + m.Item3) return m.Item1 + "+" + (v - m.Item2).ToString("X");
    return null;
  }
}
