// COORD debug tool: watch / set L:vars over SimConnect.
// lvwatch.exe <seconds> NAME [NAME...]   prints all values once, then every change (1 Hz)
// lvwatch.exe set NAME VALUE             writes one L:var and exits
// lvwatch.exe event NAME [VALUE]          sends one key event (e.g. ZULU_HOURS_SET 11) and exits
using System; using System.Runtime.InteropServices; using System.Threading;
static class SC {
  const string D = "SimConnect.dll";
  [DllImport(D, CharSet = CharSet.Ansi)] public static extern int SimConnect_Open(out IntPtr h, string n, IntPtr w, uint m, IntPtr e, uint c);
  [DllImport(D)] public static extern int SimConnect_Close(IntPtr h);
  [DllImport(D, CharSet = CharSet.Ansi)] public static extern int SimConnect_AddToDataDefinition(IntPtr h, uint d, string n, string u, int t, float eps, uint id);
  [DllImport(D)] public static extern int SimConnect_RequestDataOnSimObject(IntPtr h, uint r, uint d, uint o, int p, uint f, uint a, uint b, uint c);
  [DllImport(D)] public static extern int SimConnect_SetDataOnSimObject(IntPtr h, uint d, uint o, uint f, uint n, uint s, IntPtr p);
  [DllImport(D, CharSet = CharSet.Ansi)] public static extern int SimConnect_MapClientEventToSimEvent(IntPtr h, uint e, string n);
  [DllImport(D)] public static extern int SimConnect_TransmitClientEvent(IntPtr h, uint o, uint e, uint d, uint g, uint f);
  [DllImport(D)] public static extern int SimConnect_GetNextDispatch(IntPtr h, out IntPtr p, out uint s);
}
class P {
  static int Main(string[] a) {
    IntPtr h; if (SC.SimConnect_Open(out h, "lvwatch", IntPtr.Zero, 0, IntPtr.Zero, 0) != 0) { Console.WriteLine("no sim"); return 1; }
    if (a[0] == "event") {
      SC.SimConnect_MapClientEventToSimEvent(h, 1, a[1]);
      uint v = a.Length > 2 ? (uint)int.Parse(a[2]) : 0u;
      int r = SC.SimConnect_TransmitClientEvent(h, 0, 1, v, 1 /*HIGHEST*/, 16 /*GROUPID_IS_PRIORITY*/); Thread.Sleep(300); Console.WriteLine("event " + a[1] + " " + v + " hr=" + r); SC.SimConnect_Close(h); return 0;
    }
    if (a[0] == "set") {
      SC.SimConnect_AddToDataDefinition(h, 9, "L:" + a[1], "number", 4, 0, 0);
      IntPtr p = Marshal.AllocHGlobal(8); Marshal.Copy(BitConverter.GetBytes(double.Parse(a[2], System.Globalization.CultureInfo.InvariantCulture)), 0, p, 8);
      int r = SC.SimConnect_SetDataOnSimObject(h, 9, 0, 0, 0, 8, p); Thread.Sleep(300); Console.WriteLine("set " + a[1] + "=" + a[2] + " hr=" + r); SC.SimConnect_Close(h); return 0;
    }
    if (a[0] == "seta") {   // seta "SIMVAR NAME" UNIT VALUE  (A: simvar, e.g. seta "CAMERA STATE" number 3)
      SC.SimConnect_AddToDataDefinition(h, 9, a[1], a[2], 4, 0, 0);
      IntPtr p = Marshal.AllocHGlobal(8); Marshal.Copy(BitConverter.GetBytes(double.Parse(a[3], System.Globalization.CultureInfo.InvariantCulture)), 0, p, 8);
      int r = SC.SimConnect_SetDataOnSimObject(h, 9, 0, 0, 0, 8, p); Thread.Sleep(300); Console.WriteLine("seta " + a[1] + "=" + a[3] + " hr=" + r); SC.SimConnect_Close(h); return 0;
    }
    int secs = int.Parse(a[0]); int n = a.Length - 1;
    // names with "A:" are simvars (unit number), everything else an L:var
    for (int i = 0; i < n; i++) SC.SimConnect_AddToDataDefinition(h, 1, a[i + 1].StartsWith("A:") ? a[i + 1].Substring(2) : "L:" + a[i + 1], "number", 4, 0, (uint)i);
    SC.SimConnect_RequestDataOnSimObject(h, 1, 1, 0, 3 /*SIM_FRAME*/, 0, 0, 6, 0);
    var last = new double[n]; for (int i = 0; i < n; i++) last[i] = double.NaN;
    var end = DateTime.Now.AddSeconds(secs);
    while (DateTime.Now < end) {
      IntPtr p; uint s;
      while (SC.SimConnect_GetNextDispatch(h, out p, out s) == 0) {
        uint id = (uint)Marshal.ReadInt32(p, 8);
        if (id == 8) { // SIMOBJECT_DATA: header 40 bytes then doubles
          for (int i = 0; i < n; i++) { double v = BitConverter.Int64BitsToDouble(Marshal.ReadInt64(p, 40 + 8 * i));
            if (!v.Equals(last[i])) { Console.WriteLine(DateTime.Now.ToString("HH:mm:ss.fff") + " " + a[i + 1] + " = " + v); last[i] = v; } }
        } else if (id == 3) Console.WriteLine("quit"); else if (id == 1) Console.WriteLine("exception " + Marshal.ReadInt32(p, 12));
      }
      Thread.Sleep(50);
    }
    SC.SimConnect_Close(h); return 0;
  }
}
