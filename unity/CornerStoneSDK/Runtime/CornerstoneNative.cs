// Copyright 2025 souleid
using System;
using System.Runtime.InteropServices;
using System.Text;

namespace Cornerstone.Native
{
  // P/Invoke surface of unity/cornerstone_c_api.h.
  internal static class CS
  {
#if UNITY_IOS && !UNITY_EDITOR
    private const string Dll = "__Internal";
#else
    private const string Dll = "CornerStoneSDK";
#endif

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    public delegate void ProgressCallback(ulong id, double progress,
                                          IntPtr user);

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    public delegate void CompleteCallback(ulong id, int result, IntPtr user);

    // Runs on a native worker thread.
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    public delegate int WorkFunction(IntPtr user);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern int CSInitialize(uint workerCount);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern void CSShutdown();

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern int CSIsInitialized();

    // Strings go over as null-terminated UTF-8 bytes. The default string
    // marshaling uses the ANSI code page on Windows and breaks non-ASCII
    // paths. The SDK copies them before the call returns.
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern int CSRequestDownload(byte[] url, byte[] savePath,
                                               ProgressCallback onProgress,
                                               CompleteCallback onComplete,
                                               IntPtr user, out ulong id);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern int CSRequestWork(WorkFunction work,
                                           CompleteCallback onComplete,
                                           IntPtr user, out ulong id);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern int CSCancel(ulong id);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern void CSCancelAll();

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern uint CSRunCallbacks();

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl,
      EntryPoint = "CSResultToString")]
    private static extern IntPtr CSResultToStringNative(int result);

    public static byte[] Utf8(string s)
    {
      var bytes = Encoding.UTF8.GetBytes(s ?? string.Empty);
      Array.Resize(ref bytes, bytes.Length + 1);  // null terminator
      return bytes;
    }

    public static string ResultToString(int result)
    {
      var p = CSResultToStringNative(result);
      return p == IntPtr.Zero ? string.Empty : Marshal.PtrToStringAnsi(p);
    }
  }
}
