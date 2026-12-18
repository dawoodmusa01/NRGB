use nrg_core::CancelToken;
use crate::capabilities::{RgbCapabilityResolver, RgbDeviceCapability};
use crate::effects::{EffectParams, RgbEffectExecutor};
use crate::transport::RgbHardwareTransport;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DeviceSyncOutcome {
    pub device_id: String,
    pub succeeded: bool,
    pub skipped_unsupported: bool,
    pub message: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CrossBrandSyncReport {
    pub overall_success: bool,
    pub succeeded_count: usize,
    pub failed_count: usize,
    pub skipped_count: usize,
    pub outcomes: Vec<DeviceSyncOutcome>,
}

pub struct RgbSyncCoordinator;

impl RgbSyncCoordinator {
    /// Coordinates cross-brand sync across a group of devices.
    /// - Unsupported/zero-write devices are skipped without blocking supported devices.
    /// - Never reports overall_success = true if any participating supported device failed.
    pub fn synchronize_group(
        devices: &[RgbDeviceCapability],
        params: &EffectParams,
        transport: &dyn RgbHardwareTransport,
        cancel: &CancelToken,
    ) -> CrossBrandSyncReport {
        let mut outcomes = Vec::with_capacity(devices.len());
        let mut succeeded = 0usize;
        let mut failed = 0usize;
        let mut skipped = 0usize;

        for dev in devices {
            if cancel.is_cancelled() {
                failed += 1;
                outcomes.push(DeviceSyncOutcome {
                    device_id: dev.device_id.clone(),
                    succeeded: false,
                    skipped_unsupported: false,
                    message: "Synchronization cancelled.".into(),
                });
                continue;
            }

            if let Err(reason) = RgbCapabilityResolver::can_write_hardware(dev) {
                skipped += 1;
                outcomes.push(DeviceSyncOutcome {
                    device_id: dev.device_id.clone(),
                    succeeded: false,
                    skipped_unsupported: true,
                    message: reason.into(),
                });
                continue;
            }

            let mut dev_params = params.clone();
            dev_params.led_count = (dev.led_count as usize).max(1);
            match RgbEffectExecutor::compute_frame(&dev_params) {
                Ok(frame) => match transport.write_frame(dev, &frame) {
                    Ok(()) => {
                        succeeded += 1;
                        outcomes.push(DeviceSyncOutcome {
                            device_id: dev.device_id.clone(),
                            succeeded: true,
                            skipped_unsupported: false,
                            message: format!(
                                "Synchronized {} ({} LEDs) via {}.",
                                dev.device_name,
                                frame.len(),
                                transport.transport_name()
                            ),
                        });
                    }
                    Err(err) => {
                        failed += 1;
                        outcomes.push(DeviceSyncOutcome {
                            device_id: dev.device_id.clone(),
                            succeeded: false,
                            skipped_unsupported: false,
                            message: err,
                        });
                    }
                },
                Err(err) => {
                    failed += 1;
                    outcomes.push(DeviceSyncOutcome {
                        device_id: dev.device_id.clone(),
                        succeeded: false,
                        skipped_unsupported: false,
                        message: err.into(),
                    });
                }
            }
        }

        CrossBrandSyncReport {
            overall_success: failed == 0 && succeeded > 0,
            succeeded_count: succeeded,
            failed_count: failed,
            skipped_count: skipped,
            outcomes,
        }
    }
}
