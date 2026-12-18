namespace NrgbWinUI.Services;

/// <summary>How one queued operation ended.</summary>
public enum OperationOutcome
{
    /// <summary>The operation ran to completion (its own result
    /// still decides success; running is not success).</summary>
    Ran,
    /// <summary>Cancelled while queued: zero writes, nothing sent.</summary>
    CancelledBeforeStart,
    /// <summary>Queue was full: refused explicitly, never queued
    /// silently and never dropped without the caller knowing.</summary>
    QueueFull
}

/// <summary>
/// The single serial queue for every state-changing operation
/// (detect, apply, restore/deselect, profile apply). One owner
/// at a time, in arrival order, bounded pending count.
///
/// Cancellation contract (honest limitation): cancelling while
/// queued is a clean zero-write cancel. Once an operation has
/// started, its cancellation token is deliberately NOT passed
/// into the hardware command: a sent command is awaited and its
/// real answer recorded, because abandoning it would desync
/// requested/confirmed truth and a late reply could be mistaken
/// for the next command's answer. A started write is therefore
/// never "cancelled" in the UI sense and never repeated; the
/// engine client stops its own child on timeout/cancel-after-send
/// and reports the result as uncertain.
///
/// The lock is released on every path (success, failure,
/// exception, cancellation) via finally; a throwing operation
/// cannot wedge the queue.
/// </summary>
public sealed class OperationQueue
{
    /// <summary>Bounded pending operations; more is refused.</summary>
    public const int MaxPending = 8;

    private readonly SemaphoreSlim _gate = new(1, 1);
    private int _pending;
    private string? _currentLabel;

    public int PendingCount => Volatile.Read(ref _pending);
    public string? CurrentLabel => Volatile.Read(ref _currentLabel);
    public bool IsBusy => CurrentLabel is not null || PendingCount > 0;

    public async Task<OperationOutcome> RunAsync(
        string label, Func<Task> operation,
        CancellationToken cancellationToken = default)
    {
        if (Interlocked.Increment(ref _pending) > MaxPending + 1)
        {
            Interlocked.Decrement(ref _pending);
            DiagnosticsLog.Write(LogSeverity.Warning, "queue",
                $"{label} refused: operation queue full");
            return OperationOutcome.QueueFull;
        }
        try
        {
            try
            {
                await _gate.WaitAsync(cancellationToken);
            }
            catch (OperationCanceledException)
            {
                DiagnosticsLog.Write(LogSeverity.Info, "queue",
                    $"{label} cancelled while queued; nothing sent");
                return OperationOutcome.CancelledBeforeStart;
            }
            try
            {
                Volatile.Write(ref _currentLabel, label);
                await operation();
                return OperationOutcome.Ran;
            }
            finally
            {
                Volatile.Write(ref _currentLabel, null);
                _gate.Release();
            }
        }
        finally
        {
            Interlocked.Decrement(ref _pending);
        }
    }
}
