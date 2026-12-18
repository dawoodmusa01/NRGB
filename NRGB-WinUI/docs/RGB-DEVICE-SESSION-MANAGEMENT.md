# RGB Device Session Management (V2.2)

Implemented in `rust/crates/nrg-rgb-engine/src/scheduler.rs`.

## Session & Queue Guarantees
- **Bounded Queue**: `MAX_QUEUED_RGB_OPS = 64` preserved (`RgbOperationQueue::enqueue`).
- **Duplicate Prevention**: `RgbOperationQueue::enqueue_dedup` prevents redundant identical operations from flooding the queue.
- **Disconnect & Health**: `RgbDeviceManager::mark_disconnected` clears active effects and `RgbDeviceHealthMonitor::check_session` halts execution on disconnected sessions without stale handles or silent transport fallback.
- **Cancellation**: `RgbCancellationManager` issues lock-free `CancelToken`s per operation.
