# NRGB C# <-> Rust FFI Contract (`nrg_ffi.dll`, ABI v1)

## ABI Stability & Ownership Rules
- Calling convention: `extern "C"` (`CallingConvention.Cdecl` in C#).
- Strings passed from C# to Rust: NUL-terminated UTF-8 (`Marshal.StringToCoTaskMemUTF8`), freed by C# in `finally` via `Marshal.ZeroFreeCoTaskMemUTF8`.
- Strings returned from Rust in `NrgMatchOutput.reason`: allocated with `CString::into_raw()`, freed deterministically via `nrg_free_match_output(ref output)`.
- Null pointers never dereferenced: `nrg_match_driver` returns `NrgErrorCode::NullPointer` (`2`).
- ABI version check: `nrg_abi_version()` must return `1` and `nrg_install_allowed()` must return `0` before `RustCoreBridge` uses native calls.

## Exported Symbols
- `uint32_t nrg_abi_version(void)`
- `int32_t nrg_install_allowed(void)`
- `int32_t nrg_is_official_https_url(const char* url)`
- `int32_t nrg_is_safe_filename(const char* name)`
- `CancelToken* nrg_cancel_token_create(void)`
- `void nrg_cancel_token_cancel(CancelToken* token)`
- `int32_t nrg_cancel_token_is_cancelled(const CancelToken* token)`
- `void nrg_cancel_token_free(CancelToken* token)`
- `int32_t nrg_match_driver(const NrgMatchInput* input, NrgMatchOutput* out)`
- `void nrg_free_match_output(NrgMatchOutput* out)`

## V1.8 FFI Additions (Panic-Safe `catch_unwind`)
- `uint32_t nrg_v18_capabilities(void)`
- `void nrg_free_cstr(char* ptr)`
- `int32_t nrg_discover_hardware_json(const CancelToken* token, char** out_json)`
- `int32_t nrg_scan_driver_inventory_json(const CancelToken* token, char** out_json)`
- `int32_t nrg_discover_sources_json(char** out_json)`
- `int32_t nrg_validate_download_request(const char* url, const char* filename, int64_t expected_bytes, char** out_reason)`
- `int32_t nrg_verify_offline_package_json(const char* path, const char* expected_sha256, char** out_json)`

## V1.9 RGB FFI Additions
- `uint32_t nrg_v19_capabilities(void)`
- `int32_t nrg_rgb_list_effects_json(char** out_json)`
- `int32_t nrg_rgb_preview_effect_json(const char* effect_id, uint8_t r, uint8_t g, uint8_t b, uint8_t brightness, uint8_t speed, int32_t direction, uint64_t phase_ms, uint16_t led_count, char** out_json)`
- `int32_t nrg_rgb_inspect_asus_b850m_e_wifi_json(const char* motherboard_model, int32_t controller_verified, char** out_json)`
- `int32_t nrg_rgb_list_adapters_json(char** out_json)`

## V2.0 FFI Additions
- `uint32_t nrg_v20_capabilities(void)`
- `int32_t nrg_driver_center_status_json(char** out_json)`
- `int32_t nrg_diagnostics_report_json(const CancelToken* token, char** out_json)`
- `int32_t nrg_validate_zip_file_json(const char* zip_path, char** out_json)`
