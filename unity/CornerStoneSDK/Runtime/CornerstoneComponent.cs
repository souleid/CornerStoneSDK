// Copyright 2025 souleid
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using UnityEngine;
using Cornerstone.Native;

namespace Cornerstone.Unity
{
  // Same values as cornerstone::Result.
  public enum CornerstoneResult
  {
    Ok = 0,
    Cancelled = 1,
    NotInitialized = 2,
    AlreadyInitialized = 3,
    InvalidArgument = 4,
    EnqueueFailed = 5,
    NotFound = 6,
    GenericError = 100,
    FileError = 101,
    NetworkError = 102,
  }

  // Layer2 for Unity. Owns the SDK lifetime and pumps the Layer1 callback
  // queue from Update(), so every callback below runs on the main thread and
  // may touch Unity objects. Call the public methods from the main thread.
  [DisallowMultipleComponent]
  public sealed class CornerstoneComponent : MonoBehaviour
  {
    [SerializeField, Tooltip("Native worker threads")]
    private uint workerCount = 2;

    public static CornerstoneComponent Instance { get; private set; }

    private sealed class Pending
    {
      public Action<ulong, float> OnProgress;
      public Action<ulong, CornerstoneResult> OnComplete;
      public Func<CornerstoneResult> Work;  // runs on a worker thread
      public GCHandle Handle;               // only for Work

      public void Release()
      {
        if (Handle.IsAllocated) Handle.Free();
      }
    }

    // Requests are looked up by id. Native code holds no reference to a
    // managed object, except the GCHandle of a running Work, which is freed
    // only after the native side is done with it.
    private readonly Dictionary<ulong, Pending> _pending =
      new Dictionary<ulong, Pending>();

    // Kept in static fields so the GC never collects a delegate that native
    // code still holds a pointer to.
    private static readonly CS.ProgressCallback s_progress = OnNativeProgress;
    private static readonly CS.CompleteCallback s_complete = OnNativeComplete;
    private static readonly CS.WorkFunction s_work = OnNativeWork;

    private bool _running;

    private void Awake()
    {
      if (Instance != null && Instance != this)
      {
        Destroy(gameObject);
        return;
      }
      Instance = this;
      DontDestroyOnLoad(gameObject);

      var r = (CornerstoneResult)CS.CSInitialize(workerCount);
      if (r == CornerstoneResult.AlreadyInitialized)
      {
        // Left over from an earlier play session (Editor without a domain
        // reload keeps the native plugin loaded).
        CS.CSShutdown();
        r = (CornerstoneResult)CS.CSInitialize(workerCount);
      }
      _running = r == CornerstoneResult.Ok;
      if (!_running)
      {
        Debug.LogError($"Cornerstone init failed: {CS.ResultToString((int)r)}");
      }
    }

    private void Update()
    {
      if (_running) CS.CSRunCallbacks();
    }

    private void OnDestroy()
    {
      if (Instance != this) return;
      ShutdownSdk();
      Instance = null;
    }

    private void ShutdownSdk()
    {
      if (!_running) return;
      _running = false;
      CS.CSShutdown();  // joins workers, so no Work is still running
      foreach (var p in _pending.Values) p.Release();
      _pending.Clear();
    }

    // ---------- Public API (main thread) ----------

    // Returns the task id, or 0 if the request was rejected.
    public ulong Download(string url, string savePath,
                          Action<ulong, float> onProgress,
                          Action<ulong, CornerstoneResult> onComplete)
    {
      if (!_running) return 0;
      var r = (CornerstoneResult)CS.CSRequestDownload(
        CS.Utf8(url), CS.Utf8(savePath),
        onProgress != null ? s_progress : null, s_complete,
        IntPtr.Zero, out var id);
      if (r != CornerstoneResult.Ok)
      {
        Debug.LogError($"Cornerstone download rejected: {CS.ResultToString((int)r)}");
        return 0;
      }
      // Safe to register after the call: callbacks only arrive in Update().
      _pending.Add(id, new Pending
      {
        OnProgress = onProgress,
        OnComplete = onComplete,
      });
      return id;
    }

    // Runs work on a native worker thread (no Unity API in there), then
    // reports its result on the main thread.
    public ulong Run(Func<CornerstoneResult> work,
                     Action<ulong, CornerstoneResult> onComplete)
    {
      if (work == null) throw new ArgumentNullException(nameof(work));
      if (!_running) return 0;

      var p = new Pending { Work = work, OnComplete = onComplete };
      p.Handle = GCHandle.Alloc(p);
      var r = (CornerstoneResult)CS.CSRequestWork(
        s_work, s_complete, GCHandle.ToIntPtr(p.Handle), out var id);
      if (r != CornerstoneResult.Ok)
      {
        p.Release();
        Debug.LogError($"Cornerstone work rejected: {CS.ResultToString((int)r)}");
        return 0;
      }
      _pending.Add(id, p);
      return id;
    }

    public CornerstoneResult Cancel(ulong id)
    {
      return _running ? (CornerstoneResult)CS.CSCancel(id)
                      : CornerstoneResult.NotInitialized;
    }

    public void CancelAll()
    {
      if (_running) CS.CSCancelAll();
    }

    // ---------- Native callbacks ----------
    // Progress and completion run inside CSRunCallbacks(), i.e. in Update().
    // Exceptions must not escape into native code.

    [AOT.MonoPInvokeCallback(typeof(CS.ProgressCallback))]
    private static void OnNativeProgress(ulong id, double progress,
                                         IntPtr user)
    {
      var self = Instance;
      if (self == null || !self._pending.TryGetValue(id, out var p)) return;
      try
      {
        p.OnProgress?.Invoke(id, (float)progress);
      }
      catch (Exception e)
      {
        Debug.LogException(e);
      }
    }

    [AOT.MonoPInvokeCallback(typeof(CS.CompleteCallback))]
    private static void OnNativeComplete(ulong id, int result, IntPtr user)
    {
      var self = Instance;
      if (self == null || !self._pending.TryGetValue(id, out var p)) return;
      self._pending.Remove(id);
      p.Release();
      try
      {
        p.OnComplete?.Invoke(id, (CornerstoneResult)result);
      }
      catch (Exception e)
      {
        Debug.LogException(e);
      }
    }

    [AOT.MonoPInvokeCallback(typeof(CS.WorkFunction))]
    private static int OnNativeWork(IntPtr user)
    {
      try
      {
        var p = (Pending)GCHandle.FromIntPtr(user).Target;
        return (int)p.Work();
      }
      catch (Exception)
      {
        return (int)CornerstoneResult.GenericError;
      }
    }
  }
}
