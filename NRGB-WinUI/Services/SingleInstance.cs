namespace NrgbWinUI.Services;

/// <summary>
/// Single-instance contract (P2, service level). A second
/// launch must not start a second engine channel or fight the
/// first instance for the controller: it signals the running
/// instance to show itself and exits. The shell hook is one
/// call at launch (flagged in the P1-P5 report; App.xaml.cs is
/// outside this slice):
///
///   if (!SingleInstance.TryAcquire(() => window.Activate()))
///       { /* second instance: signal sent, exit */ }
///
/// Per-user named objects only (Local\), no elevation, no
/// network listener. Handles are released on Dispose/process
/// exit; a crashed instance releases the mutex by OS rule, and
/// an abandoned mutex is treated as acquired (the previous
/// owner is gone), never as a reason to run two instances.
/// </summary>
public static class SingleInstance
{
    private const string MutexName = @"Local\NRGB-WinUI-SingleInstance";
    private const string SignalName = @"Local\NRGB-WinUI-Activate";

    private static Mutex? _mutex;
    private static EventWaitHandle? _signal;
    private static RegisteredWaitHandle? _wait;

    /// <summary>True when this process is the instance.</summary>
    public static bool IsPrimary => _mutex is not null;

    /// <summary>
    /// Try to become the primary instance. When another
    /// instance already runs, signal it and return false; the
    /// caller exits without starting the engine or any timer.
    /// <paramref name="onActivateRequested"/> runs on a
    /// thread-pool thread when a later launch signals; the
    /// shell marshals to its UI thread inside the callback.
    /// </summary>
    public static bool TryAcquire(Action? onActivateRequested = null)
    {
        if (_mutex is not null) return true;
        var mutex = new Mutex(initiallyOwned: false, MutexName);
        bool acquired;
        try
        {
            acquired = mutex.WaitOne(TimeSpan.Zero);
        }
        catch (AbandonedMutexException)
        {
            // Previous owner died holding it: we own it now.
            acquired = true;
        }
        if (!acquired)
        {
            mutex.Dispose();
            try
            {
                using var signal = EventWaitHandle.OpenExisting(
                    SignalName);
                signal.Set();
            }
            catch
            {
                // Primary is starting/exiting; exiting anyway is
                // still correct — two instances never run.
            }
            return false;
        }
        _mutex = mutex;
        if (onActivateRequested is not null)
        {
            _signal = new EventWaitHandle(false,
                EventResetMode.AutoReset, SignalName);
            _wait = ThreadPool.RegisterWaitForSingleObject(
                _signal,
                (_, _) =>
                {
                    try { onActivateRequested(); }
                    catch { /* activation must never crash us */ }
                },
                state: null, Timeout.Infinite, executeOnlyOnce: false);
        }
        return true;
    }

    /// <summary>Release ownership (clean shutdown). Idempotent.</summary>
    public static void Release()
    {
        try { _wait?.Unregister(null); } catch { /* exiting */ }
        _wait = null;
        try { _signal?.Dispose(); } catch { /* exiting */ }
        _signal = null;
        try { _mutex?.ReleaseMutex(); } catch { /* not owner */ }
        try { _mutex?.Dispose(); } catch { /* exiting */ }
        _mutex = null;
    }
}
