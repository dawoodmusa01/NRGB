use std::ffi::{CStr, CString};
use std::mem::MaybeUninit;
use std::ptr;
use std::thread;

use nrg_ffi::{
    nrg_abi_version, nrg_cancel_token_cancel, nrg_cancel_token_create, nrg_cancel_token_free,
    nrg_cancel_token_is_cancelled, nrg_discover_sources_json, nrg_free_cstr,
    nrg_free_match_output, nrg_install_allowed, nrg_is_official_https_url, nrg_is_safe_filename,
    nrg_match_driver, nrg_v18_capabilities, nrg_validate_download_request, NrgMatchInput,
    NrgMatchOutput, nrg_authorize_rgb_operation_json, nrg_hardware_capability_registry_json, nrg_manufacturer_profiles_json, nrg_v22_capabilities, NRG_FFI_ABI_VERSION, NRG_V18_CAPABILITIES, NRG_V22_CAPABILITIES,
};

#[test]
fn ffi_abi_and_security_lock() {
    assert_eq!(nrg_abi_version(), NRG_FFI_ABI_VERSION);
    assert_eq!(nrg_v18_capabilities(), NRG_V18_CAPABILITIES);
    assert_eq!(nrg_install_allowed(), 0);
}

#[test]
fn ffi_null_pointer_safety() {
    unsafe {
        assert_eq!(nrg_is_official_https_url(ptr::null()), 0);
        assert_eq!(nrg_is_safe_filename(ptr::null()), 0);
        assert_ne!(nrg_discover_sources_json(ptr::null_mut()), 0);
        let mut out = MaybeUninit::<NrgMatchOutput>::zeroed().assume_init();
        assert_ne!(nrg_match_driver(ptr::null(), &mut out), 0);
        nrg_free_match_output(ptr::null_mut());
        nrg_free_cstr(ptr::null_mut());
    }
}

#[test]
fn ffi_sources_and_download_validation() {
    unsafe {
        let mut json_ptr = ptr::null_mut();
        assert_eq!(nrg_discover_sources_json(&mut json_ptr), 0);
        assert!(!json_ptr.is_null());
        let json = CStr::from_ptr(json_ptr).to_str().unwrap();
        assert!(json.contains("ASUS") && json.contains("NVIDIA"));
        nrg_free_cstr(json_ptr);

        let url = CString::new("https://www.asus.com/support/pkg.zip").unwrap();
        let file = CString::new("../bad.zip").unwrap();
        let mut reason = ptr::null_mut();
        let rc = nrg_validate_download_request(url.as_ptr(), file.as_ptr(), 1024, &mut reason);
        assert_ne!(rc, 0);
        assert!(!reason.is_null());
        nrg_free_cstr(reason);
    }
}

#[test]
fn ffi_match_roundtrip_and_free() {
    let c = |s: &str| CString::new(s).unwrap();
    let dev_id = c("dev-1");
    let dev_name = c("ASUS Aura LED");
    let mfg = c("ASUS");
    let hwid = c(r"USB\VID_0B05&PID_19AF");
    let empty = c("");
    let inf = c("oem10.inf");
    let prov = c("ASUSTeK");
    let ver_old = c("1.0.0.1");
    let pkg_id = c("asus-aura");
    let model = c("TUF GAMING B850M-E WIFI");
    let any = c("Any");
    let ver_new = c("1.0.0.5");
    let arch = c("x64");
    let url = c("https://www.asus.com/support/");
    let verified = c("VERIFIED");

    let input = NrgMatchInput {
        device_id: dev_id.as_ptr(),
        device_name: dev_name.as_ptr(),
        manufacturer: mfg.as_ptr(),
        category: 7,
        hardware_id: hwid.as_ptr(),
        compatible_ids_csv: empty.as_ptr(),
        device_instance_id: hwid.as_ptr(),
        device_inf_name: inf.as_ptr(),
        provider_name: prov.as_ptr(),
        is_microsoft_generic: 0,
        installed_version: ver_old.as_ptr(),
        package_entry_id: pkg_id.as_ptr(),
        package_manufacturer: mfg.as_ptr(),
        package_exact_model: model.as_ptr(),
        package_hardware_revision: any.as_ptr(),
        package_hwids_csv: hwid.as_ptr(),
        package_inf_name: inf.as_ptr(),
        package_version: ver_new.as_ptr(),
        package_architecture: arch.as_ptr(),
        package_official_url: url.as_ptr(),
        package_signature_status: 0,
        package_source_status: verified.as_ptr(),
        motherboard_model: model.as_ptr(),
        motherboard_revision: empty.as_ptr(),
        windows_arch: arch.as_ptr(),
    };

    unsafe {
        let mut out = MaybeUninit::<NrgMatchOutput>::zeroed().assume_init();
        let rc = nrg_match_driver(&input, &mut out);
        assert_eq!(rc, 0);
        assert_eq!(out.matched, 1);
        assert_eq!(out.basis, 2);
        assert_eq!(out.status, 1);
        assert!(!out.reason.is_null());
        nrg_free_match_output(&mut out);
        assert!(out.reason.is_null());
    }
}

#[test]
fn ffi_cancel_token_concurrent_safe() {
    let tok = nrg_cancel_token_create() as usize;
    let handle = thread::spawn(move || unsafe {
        nrg_cancel_token_cancel(tok as *mut _);
    });
    handle.join().unwrap();
    unsafe {
        assert_eq!(nrg_cancel_token_is_cancelled(tok as *const _), 1);
        nrg_cancel_token_free(tok as *mut _);
    }
}


#[test]
fn ffi_v22_registry_and_gateway() {
    assert_eq!(nrg_v22_capabilities(), NRG_V22_CAPABILITIES);
    unsafe {
        let mut reg_ptr = ptr::null_mut();
        assert_eq!(nrg_hardware_capability_registry_json(&mut reg_ptr), 0);
        let reg = CStr::from_ptr(reg_ptr).to_str().unwrap();
        assert!(reg.contains("TUF GAMING B850M-E WIFI"));
        assert!(reg.contains("PENDING CAPTURE"));
        nrg_free_cstr(reg_ptr);

        let mut mfr_ptr = ptr::null_mut();
        assert_eq!(nrg_manufacturer_profiles_json(&mut mfr_ptr), 0);
        let mfr = CStr::from_ptr(mfr_ptr).to_str().unwrap();
        assert!(mfr.contains("ASUS") && mfr.contains("TeamGroup"));
        nrg_free_cstr(mfr_ptr);

        let dev = CString::new("asus-b850m-e").unwrap();
        let mut auth_ptr = ptr::null_mut();
        // SetColor (4) on PendingCapture (5) must be denied
        assert_eq!(nrg_authorize_rgb_operation_json(dev.as_ptr(), 5, 4, 0, 1, &mut auth_ptr), 0);
        let auth = CStr::from_ptr(auth_ptr).to_str().unwrap();
        assert!(auth.contains("\"authorized\":false"));
        nrg_free_cstr(auth_ptr);
    }
}
