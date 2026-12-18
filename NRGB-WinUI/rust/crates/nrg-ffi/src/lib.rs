use std::ffi::{CStr, CString};
use std::os::raw::c_char;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::path::Path;
use std::ptr;

use nrg_core::{is_safe_filename, json_escape, CancelToken, NrgErrorCode};
use nrg_rgb_engine::{
    diffused_tube_frame_to_json, render_diffused_tube_frame,
    inspect_asus_b850m_e_wifi, EffectDirection, EffectParams, OperationAuthRequest,
    RgbCapabilityState, RgbColor, RgbEffectScheduler, RgbOperationCategory, SafeRgbOperationGateway,
    ALL_EFFECTS, MANUFACTURER_ADAPTERS,
};
use nrg_driver_intelligence::{
    build_inventory_snapshot, build_redacted_diagnostics, official_sources_to_json,
    summarize_inventory_for_hardware, DriverCatalogEntry, DriverCenterCoordinator,
    DriverSignatureStatus,
};
use nrg_driver_matching::match_driver;
use nrg_hardware::{
    discover_hardware_inventory, inventory_to_json, manufacturer_profiles_to_json,
    registry_to_json, CapabilityStatus, DeviceCategory, HardwareDeviceRecord,
};
use nrg_security::{evaluate_install_policy, is_official_https_url};
use nrg_transport::{
    offline_verification_to_json, validate_download_request, validate_zip_local_entries,
    verify_offline_package,
};

pub const NRG_FFI_ABI_VERSION: u32 = 1;
pub const NRG_V18_CAPABILITIES: u32 = 0x0001_0008;

#[repr(C)]
pub struct NrgMatchInput {
    pub device_id: *const c_char,
    pub device_name: *const c_char,
    pub manufacturer: *const c_char,
    pub category: i32,
    pub hardware_id: *const c_char,
    pub compatible_ids_csv: *const c_char,
    pub device_instance_id: *const c_char,
    pub device_inf_name: *const c_char,
    pub provider_name: *const c_char,
    pub is_microsoft_generic: i32,
    pub installed_version: *const c_char,
    pub package_entry_id: *const c_char,
    pub package_manufacturer: *const c_char,
    pub package_exact_model: *const c_char,
    pub package_hardware_revision: *const c_char,
    pub package_hwids_csv: *const c_char,
    pub package_inf_name: *const c_char,
    pub package_version: *const c_char,
    pub package_architecture: *const c_char,
    pub package_official_url: *const c_char,
    pub package_signature_status: i32,
    pub package_source_status: *const c_char,
    pub motherboard_model: *const c_char,
    pub motherboard_revision: *const c_char,
    pub windows_arch: *const c_char,
}

#[repr(C)]
pub struct NrgMatchOutput {
    pub matched: i32,
    pub confidence_score: f64,
    pub basis: i32,
    pub status: i32,
    pub reason: *mut c_char,
}

unsafe fn cstr_opt(ptr: *const c_char) -> Result<String, NrgErrorCode> {
    if ptr.is_null() {
        return Ok(String::new());
    }
    CStr::from_ptr(ptr)
        .to_str()
        .map(|s| s.to_owned())
        .map_err(|_| NrgErrorCode::Utf8Error)
}

fn to_owned_cstr(s: &str) -> *mut c_char {
    CString::new(s.replace('\0', " "))
        .unwrap_or_else(|_| CString::new("{}").expect("static cstr"))
        .into_raw()
}

fn split_csv(s: &str) -> Vec<String> {
    s.split(',')
        .map(str::trim)
        .filter(|x| !x.is_empty())
        .map(str::to_owned)
        .collect()
}

fn map_category(code: i32) -> DeviceCategory {
    match code {
        0 => DeviceCategory::MotherboardChipset,
        1 => DeviceCategory::Gpu,
        2 => DeviceCategory::Network,
        3 => DeviceCategory::Audio,
        4 => DeviceCategory::Storage,
        5 => DeviceCategory::UsbController,
        6 => DeviceCategory::MemoryController,
        7 => DeviceCategory::LightingController,
        _ => DeviceCategory::Other,
    }
}

fn map_sig(code: i32) -> DriverSignatureStatus {
    match code {
        0 => DriverSignatureStatus::ValidSigned,
        1 => DriverSignatureStatus::Unsigned,
        2 => DriverSignatureStatus::TamperedOrInvalid,
        _ => DriverSignatureStatus::Unknown,
    }
}

#[no_mangle]
pub extern "C" fn nrg_abi_version() -> u32 {
    NRG_FFI_ABI_VERSION
}

#[no_mangle]
pub extern "C" fn nrg_v18_capabilities() -> u32 {
    NRG_V18_CAPABILITIES
}

#[no_mangle]
pub extern "C" fn nrg_install_allowed() -> i32 {
    i32::from(evaluate_install_policy().allowed)
}

/// # Safety
/// `url` must be a valid NUL-terminated UTF-8 C string or null.
#[no_mangle]
pub unsafe extern "C" fn nrg_is_official_https_url(url: *const c_char) -> i32 {
    catch_unwind(|| {
        if url.is_null() {
            return 0;
        }
        match CStr::from_ptr(url).to_str() {
            Ok(s) => i32::from(is_official_https_url(s)),
            Err(_) => 0,
        }
    })
    .unwrap_or(0)
}

/// # Safety
/// `name` must be a valid NUL-terminated UTF-8 C string or null.
#[no_mangle]
pub unsafe extern "C" fn nrg_is_safe_filename(name: *const c_char) -> i32 {
    catch_unwind(|| {
        if name.is_null() {
            return 0;
        }
        match CStr::from_ptr(name).to_str() {
            Ok(s) => i32::from(is_safe_filename(s)),
            Err(_) => 0,
        }
    })
    .unwrap_or(0)
}

#[no_mangle]
pub extern "C" fn nrg_cancel_token_create() -> *mut CancelToken {
    Box::into_raw(Box::new(CancelToken::new()))
}

/// # Safety
/// `token` must have been created by `nrg_cancel_token_create` and not yet freed.
#[no_mangle]
pub unsafe extern "C" fn nrg_cancel_token_cancel(token: *mut CancelToken) {
    if !token.is_null() {
        (*token).cancel();
    }
}

/// # Safety
/// `token` must have been created by `nrg_cancel_token_create` and not yet freed.
#[no_mangle]
pub unsafe extern "C" fn nrg_cancel_token_is_cancelled(token: *const CancelToken) -> i32 {
    if token.is_null() {
        return 0;
    }
    i32::from((*token).is_cancelled())
}

/// # Safety
/// `token` must have been created by `nrg_cancel_token_create` and freed at most once.
#[no_mangle]
pub unsafe extern "C" fn nrg_cancel_token_free(token: *mut CancelToken) {
    if !token.is_null() {
        drop(Box::from_raw(token));
    }
}

/// # Safety
/// `ptr` must have been allocated by an `nrg_*` FFI call and freed at most once.
#[no_mangle]
pub unsafe extern "C" fn nrg_free_cstr(ptr: *mut c_char) {
    if !ptr.is_null() {
        drop(CString::from_raw(ptr));
    }
}

/// # Safety
/// `out_json` must be a valid non-null pointer. Caller frees `*out_json` via `nrg_free_cstr`.
#[no_mangle]
pub unsafe extern "C" fn nrg_discover_hardware_json(
    token: *const CancelToken,
    out_json: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = ptr::null_mut();
        let tok = if token.is_null() {
            CancelToken::new()
        } else {
            (*token).clone()
        };
        match discover_hardware_inventory(&tok) {
            Ok(inv) => {
                *out_json = to_owned_cstr(&inventory_to_json(&inv));
                NrgErrorCode::Ok as i32
            }
            Err(err) => err as i32,
        }
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `out_json` must be a valid non-null pointer. Caller frees `*out_json` via `nrg_free_cstr`.
#[no_mangle]
pub unsafe extern "C" fn nrg_scan_driver_inventory_json(
    token: *const CancelToken,
    out_json: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = ptr::null_mut();
        let tok = if token.is_null() {
            CancelToken::new()
        } else {
            (*token).clone()
        };
        match discover_hardware_inventory(&tok).and_then(|inv| summarize_inventory_for_hardware(&inv, &tok)) {
            Ok(json) => {
                *out_json = to_owned_cstr(&json);
                NrgErrorCode::Ok as i32
            }
            Err(err) => err as i32,
        }
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `out_json` must be a valid non-null pointer. Caller frees `*out_json` via `nrg_free_cstr`.
#[no_mangle]
pub unsafe extern "C" fn nrg_discover_sources_json(out_json: *mut *mut c_char) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = to_owned_cstr(&official_sources_to_json());
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `url`, `filename`, and `out_reason` must be valid pointers (`out_reason` non-null).
#[no_mangle]
pub unsafe extern "C" fn nrg_validate_download_request(
    url: *const c_char,
    filename: *const c_char,
    expected_bytes: i64,
    out_reason: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_reason.is_null() || url.is_null() || filename.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        let Ok(u) = cstr_opt(url) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let Ok(f) = cstr_opt(filename) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let bytes = if expected_bytes < 0 {
            None
        } else {
            Some(expected_bytes as u64)
        };
        let res = validate_download_request(&u, &f, bytes);
        *out_reason = to_owned_cstr(res.reason);
        res.error as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `package_path` and `out_json` must be valid non-null pointers.
#[no_mangle]
pub unsafe extern "C" fn nrg_verify_offline_package_json(
    package_path: *const c_char,
    expected_sha256: *const c_char,
    out_json: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() || package_path.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = ptr::null_mut();
        let Ok(path_str) = cstr_opt(package_path) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let Ok(sha_str) = cstr_opt(expected_sha256) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let sha_opt = (!sha_str.trim().is_empty()).then_some(sha_str.as_str());
        let v = verify_offline_package(Path::new(&path_str), sha_opt);
        *out_json = to_owned_cstr(&offline_verification_to_json(&v));
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `input` and `out` must be valid aligned pointers for the duration of the call.
/// Callers must free `out.reason` with `nrg_free_match_output`.
#[no_mangle]
pub unsafe extern "C" fn nrg_match_driver(
    input: *const NrgMatchInput,
    out: *mut NrgMatchOutput,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if input.is_null() || out.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }

        let inp = &*input;
        let parse = || -> Result<_, NrgErrorCode> {
            let dev = HardwareDeviceRecord {
                device_id: cstr_opt(inp.device_id)?,
                device_name: cstr_opt(inp.device_name)?,
                manufacturer: cstr_opt(inp.manufacturer)?,
                category: map_category(inp.category),
                hardware_id: cstr_opt(inp.hardware_id)?,
                compatible_ids: split_csv(&cstr_opt(inp.compatible_ids_csv)?),
                device_instance_id: cstr_opt(inp.device_instance_id)?,
                inf_name: cstr_opt(inp.device_inf_name)?,
                provider_name: cstr_opt(inp.provider_name)?,
                is_microsoft_generic: inp.is_microsoft_generic != 0,
                installed_version: cstr_opt(inp.installed_version)?,
                driver_date: String::new(),
                problem_code: 0,
                status_text: "Unknown".into(),
                capability_status: CapabilityStatus::NotVerified,
            };
            let cat = map_category(inp.category);
            let pkg = DriverCatalogEntry {
                entry_id: cstr_opt(inp.package_entry_id)?,
                manufacturer: cstr_opt(inp.package_manufacturer)?,
                exact_model: cstr_opt(inp.package_exact_model)?,
                hardware_revision: cstr_opt(inp.package_hardware_revision)?,
                hardware_identifiers: split_csv(&cstr_opt(inp.package_hwids_csv)?),
                inf_name: cstr_opt(inp.package_inf_name)?,
                category: cat,
                package_version: cstr_opt(inp.package_version)?,
                architecture: cstr_opt(inp.package_architecture)?,
                official_source_url: cstr_opt(inp.package_official_url)?,
                signature_status: map_sig(inp.package_signature_status),
                source_verification_status: cstr_opt(inp.package_source_status)?,
            };
            let mb_model = cstr_opt(inp.motherboard_model)?;
            let mb_rev = cstr_opt(inp.motherboard_revision)?;
            let arch = cstr_opt(inp.windows_arch)?;
            Ok(match_driver(
                &dev,
                &pkg,
                (!mb_model.is_empty()).then_some(mb_model.as_str()),
                (!mb_rev.is_empty()).then_some(mb_rev.as_str()),
                if arch.is_empty() { "x64" } else { arch.as_str() },
            ))
        };

        match parse() {
            Ok(ev) => {
                *out = NrgMatchOutput {
                    matched: i32::from(ev.matched),
                    confidence_score: ev.confidence_score,
                    basis: ev.basis as i32,
                    status: ev.status as i32,
                    reason: to_owned_cstr(&ev.reason),
                };
                NrgErrorCode::Ok as i32
            }
            Err(err) => {
                *out = NrgMatchOutput {
                    matched: 0,
                    confidence_score: 0.0,
                    basis: 0,
                    status: 4,
                    reason: ptr::null_mut(),
                };
                err as i32
            }
        }
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `out` must point to a `NrgMatchOutput` populated by `nrg_match_driver`.
#[no_mangle]
pub unsafe extern "C" fn nrg_free_match_output(out: *mut NrgMatchOutput) {
    if out.is_null() {
        return;
    }
    let reason = (*out).reason;
    if !reason.is_null() {
        drop(CString::from_raw(reason));
        (*out).reason = ptr::null_mut();
    }
}


pub const NRG_V19_CAPABILITIES: u32 = 0x0001_0009;

#[no_mangle]
pub extern "C" fn nrg_v19_capabilities() -> u32 {
    NRG_V19_CAPABILITIES
}

/// # Safety
/// `out_json` must be a valid non-null pointer. Caller frees `*out_json` via `nrg_free_cstr`.
#[no_mangle]
pub unsafe extern "C" fn nrg_rgb_list_effects_json(out_json: *mut *mut c_char) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        let items: Vec<String> = ALL_EFFECTS
            .iter()
            .map(|e| {
                format!(
                    "{{\"id\":\"{}\",\"name\":\"{}\",\"extended\":{}}}",
                    json_escape(e.id),
                    json_escape(e.display_name),
                    e.is_extended
                )
            })
            .collect();
        *out_json = to_owned_cstr(&format!("[{}]", items.join(",")));
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// Preview-only RGB effect calculation; never triggers hardware writes.
/// # Safety
/// `effect_id` and `out_json` must be valid pointers (`out_json` non-null).
#[no_mangle]
pub unsafe extern "C" fn nrg_rgb_preview_effect_json(
    effect_id: *const c_char,
    r: u8,
    g: u8,
    b: u8,
    brightness: u8,
    speed: u8,
    direction: i32,
    phase_ms: u64,
    led_count: u16,
    out_json: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() || effect_id.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = ptr::null_mut();
        let Ok(eff_id) = cstr_opt(effect_id) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let dir = match direction {
            1 => EffectDirection::Reverse,
            2 => EffectDirection::CenterOut,
            _ => EffectDirection::Forward,
        };
        let params = EffectParams {
            effect_id: eff_id,
            primary: RgbColor::new(r, g, b),
            secondary: RgbColor::new(56, 189, 248),
            brightness,
            speed,
            direction: dir,
            phase_ms,
            led_count: led_count as usize,
        };
        let res = RgbEffectScheduler::preview(&params);
        let hexes: Vec<String> = res
            .preview_colors
            .iter()
            .map(|c| format!("\"#{:02X}{:02X}{:02X}\"", c.r, c.g, c.b))
            .collect();
        let payload = format!(
            "{{\"accepted\":{},\"stage\":{},\"colors\":[{}],\"message\":\"{}\"}}",
            res.accepted,
            res.stage as i32,
            hexes.join(","),
            json_escape(&res.message)
        );
        *out_json = to_owned_cstr(&payload);
        if res.accepted {
            NrgErrorCode::Ok as i32
        } else {
            NrgErrorCode::InvalidArgument as i32
        }
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `motherboard_model` and `out_json` must be valid pointers (`out_json` non-null).
#[no_mangle]
pub unsafe extern "C" fn nrg_rgb_inspect_asus_b850m_e_wifi_json(
    motherboard_model: *const c_char,
    controller_verified: i32,
    out_json: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        let Ok(model) = cstr_opt(motherboard_model) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let cap = inspect_asus_b850m_e_wifi(&model, controller_verified != 0);
        let payload = format!(
            "{{\"deviceId\":\"{}\",\"state\":{},\"writeSupported\":{},\"note\":\"{}\"}}",
            json_escape(&cap.device_id),
            cap.state as i32,
            cap.write_supported,
            json_escape(&cap.limitation_note)
        );
        *out_json = to_owned_cstr(&payload);
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `out_json` must be a valid non-null pointer.
#[no_mangle]
pub unsafe extern "C" fn nrg_rgb_list_adapters_json(out_json: *mut *mut c_char) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        let items: Vec<String> = MANUFACTURER_ADAPTERS
            .iter()
            .map(|a| {
                format!(
                    "{{\"id\":\"{}\",\"brand\":\"{}\",\"evidence\":\"{}\"}}",
                    json_escape(a.adapter_id),
                    json_escape(a.brand),
                    json_escape(a.verification_evidence)
                )
            })
            .collect();
        *out_json = to_owned_cstr(&format!("[{}]", items.join(",")));
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}


pub const NRG_V20_CAPABILITIES: u32 = 0x0002_0000;
static DRIVER_CENTER_COORD: std::sync::OnceLock<DriverCenterCoordinator> = std::sync::OnceLock::new();

#[no_mangle]
pub extern "C" fn nrg_v20_capabilities() -> u32 {
    NRG_V20_CAPABILITIES
}

/// # Safety
/// `out_json` must be a valid non-null pointer.
#[no_mangle]
pub unsafe extern "C" fn nrg_driver_center_status_json(out_json: *mut *mut c_char) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        let coord = DRIVER_CENTER_COORD.get_or_init(DriverCenterCoordinator::default);
        *out_json = to_owned_cstr(&coord.status_json());
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `out_json` must be a valid non-null pointer.
#[no_mangle]
pub unsafe extern "C" fn nrg_diagnostics_report_json(
    token: *const CancelToken,
    out_json: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = ptr::null_mut();
        let tok = if token.is_null() {
            CancelToken::new()
        } else {
            (*token).clone()
        };
        let inv = match discover_hardware_inventory(&tok) {
            Ok(i) => i,
            Err(e) => return e as i32,
        };
        let snap = match build_inventory_snapshot(&inv.devices, &tok) {
            Ok(s) => s,
            Err(e) => return e as i32,
        };
        *out_json = to_owned_cstr(&build_redacted_diagnostics(&inv, &snap));
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `zip_path` and `out_json` must be valid pointers (`out_json` non-null).
#[no_mangle]
pub unsafe extern "C" fn nrg_validate_zip_file_json(
    zip_path: *const c_char,
    out_json: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() || zip_path.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = ptr::null_mut();
        let Ok(path_s) = cstr_opt(zip_path) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let Ok(bytes) = std::fs::read(Path::new(&path_s)) else {
            *out_json = to_owned_cstr("{\"ok\":false,\"reason\":\"Unable to read archive file.\"}");
            return NrgErrorCode::IoError as i32;
        };
        match validate_zip_local_entries(&bytes) {
            Ok(count) => {
                *out_json = to_owned_cstr(&format!("{{\"ok\":true,\"entries\":{count}}}"));
                NrgErrorCode::Ok as i32
            }
            Err(reason) => {
                *out_json = to_owned_cstr(&format!("{{\"ok\":false,\"reason\":\"{}\"}}", json_escape(reason)));
                NrgErrorCode::PathTraversalBlocked as i32
            }
        }
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

pub const NRG_V22_CAPABILITIES: u32 = 0x0001_0022;

#[no_mangle]
pub extern "C" fn nrg_v22_capabilities() -> u32 {
    NRG_V22_CAPABILITIES
}

/// # Safety
/// `out_json` must be a valid non-null pointer.
#[no_mangle]
pub unsafe extern "C" fn nrg_hardware_capability_registry_json(out_json: *mut *mut c_char) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = to_owned_cstr(&registry_to_json());
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `out_json` must be a valid non-null pointer.
#[no_mangle]
pub unsafe extern "C" fn nrg_manufacturer_profiles_json(out_json: *mut *mut c_char) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = to_owned_cstr(&manufacturer_profiles_to_json());
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `device_id` and `out_json` must be valid pointers (`out_json` non-null).
#[no_mangle]
pub unsafe extern "C" fn nrg_authorize_rgb_operation_json(
    device_id: *const c_char,
    capability_state_code: i32,
    operation_code: i32,
    protocol_verified: i32,
    owner_approved: i32,
    out_json: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() || device_id.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = ptr::null_mut();
        let Ok(dev_id) = cstr_opt(device_id) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let Some(op) = RgbOperationCategory::from_code(operation_code) else {
            *out_json = to_owned_cstr("{\"authorized\":false,\"gateFailed\":\"InvalidOperation\",\"reason\":\"Unknown RGB operation code.\"}");
            return NrgErrorCode::InvalidArgument as i32;
        };
        let state = match capability_state_code {
            0 => RgbCapabilityState::Verified,
            1 => RgbCapabilityState::Compatible,
            2 => RgbCapabilityState::DetectedOnly,
            3 => RgbCapabilityState::Unsupported,
            4 => RgbCapabilityState::Experimental,
            5 => RgbCapabilityState::PendingCapture,
            6 => RgbCapabilityState::NotVerified,
            _ => RgbCapabilityState::Blocked,
        };
        let req = OperationAuthRequest {
            device_id: dev_id,
            identity_verified: false, // legacy ABI carries no identity evidence; fail closed
            capability_state: state,
            supported_operations: vec![
                RgbOperationCategory::Discover,
                RgbOperationCategory::Inspect,
                RgbOperationCategory::Preview,
            ],
            protocol_verified: protocol_verified != 0,
            operation: op,
            is_unsafe_target: false,
            conflict_guard_clear: false,
            session_exclusive_valid: false,
            owner_approved: owner_approved != 0,
            cancelled: false,
            timed_out: false,
        };
        let dec = SafeRgbOperationGateway::authorize(&req);
        let gate = dec.gate_failed.unwrap_or("None");
        *out_json = to_owned_cstr(&format!(
            "{{\"authorized\":{},\"gateFailed\":\"{}\",\"reason\":\"{}\"}}",
            dec.authorized,
            gate,
            json_escape(&dec.reason)
        ));
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// Full-evidence authorization (ABI v1 extension): unlike the legacy
/// entry above, every gate input is carried explicitly so the real
/// Apply path can be authorized by SafeRgbOperationGateway with
/// actual detect evidence. No gate is hardcoded here.
/// supported_ops_mask: bit N set = RgbOperationCategory code N verified.
/// # Safety
/// `device_id` and `out_json` must be valid pointers (`out_json` non-null).
#[no_mangle]
pub unsafe extern "C" fn nrg_authorize_rgb_operation_v2_json(
    device_id: *const c_char,
    capability_state_code: i32,
    operation_code: i32,
    supported_ops_mask: i32,
    identity_verified: i32,
    protocol_verified: i32,
    is_unsafe_target: i32,
    conflict_guard_clear: i32,
    session_exclusive_valid: i32,
    owner_approved: i32,
    cancelled: i32,
    timed_out: i32,
    out_json: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() || device_id.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = ptr::null_mut();
        let Ok(dev_id) = cstr_opt(device_id) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let Some(op) = RgbOperationCategory::from_code(operation_code) else {
            *out_json = to_owned_cstr("{\"authorized\":false,\"gateFailed\":\"InvalidOperation\",\"reason\":\"Unknown RGB operation code.\"}");
            return NrgErrorCode::InvalidArgument as i32;
        };
        let state = match capability_state_code {
            0 => RgbCapabilityState::Verified,
            1 => RgbCapabilityState::Compatible,
            2 => RgbCapabilityState::DetectedOnly,
            3 => RgbCapabilityState::Unsupported,
            4 => RgbCapabilityState::Experimental,
            5 => RgbCapabilityState::PendingCapture,
            6 => RgbCapabilityState::NotVerified,
            _ => RgbCapabilityState::Blocked,
        };
        let supported: Vec<RgbOperationCategory> = (0..=8)
            .filter(|c| supported_ops_mask & (1 << c) != 0)
            .filter_map(RgbOperationCategory::from_code)
            .collect();
        let req = OperationAuthRequest {
            device_id: dev_id,
            identity_verified: identity_verified != 0,
            capability_state: state,
            supported_operations: supported,
            protocol_verified: protocol_verified != 0,
            operation: op,
            is_unsafe_target: is_unsafe_target != 0,
            conflict_guard_clear: conflict_guard_clear != 0,
            session_exclusive_valid: session_exclusive_valid != 0,
            owner_approved: owner_approved != 0,
            cancelled: cancelled != 0,
            timed_out: timed_out != 0,
        };
        let dec = SafeRgbOperationGateway::authorize(&req);
        let gate = dec.gate_failed.unwrap_or("None");
        *out_json = to_owned_cstr(&format!(
            "{{\"authorized\":{},\"gateFailed\":\"{}\",\"reason\":\"{}\"}}",
            dec.authorized,
            gate,
            json_escape(&dec.reason)
        ));
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}

/// # Safety
/// `effect_id`, `primary_hex`, and `out_json` must be valid pointers (`out_json` non-null).
#[no_mangle]
pub unsafe extern "C" fn nrg_render_diffused_tube_preview_json(
    effect_id: *const c_char,
    primary_hex: *const c_char,
    phase: f32,
    time_secs: f32,
    brightness_pct: i32,
    power_on: i32,
    out_json: *mut *mut c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if out_json.is_null() || effect_id.is_null() || primary_hex.is_null() {
            return NrgErrorCode::NullPointer as i32;
        }
        *out_json = ptr::null_mut();
        let Ok(eff) = cstr_opt(effect_id) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let Ok(hex) = cstr_opt(primary_hex) else {
            return NrgErrorCode::Utf8Error as i32;
        };
        let b = brightness_pct.clamp(0, 100) as u8;
        let frame = render_diffused_tube_frame(&eff, &hex, phase, time_secs, b, power_on != 0);
        *out_json = to_owned_cstr(&diffused_tube_frame_to_json(&frame));
        NrgErrorCode::Ok as i32
    }))
    .unwrap_or(NrgErrorCode::PanicCaught as i32)
}
