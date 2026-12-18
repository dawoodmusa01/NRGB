using System.Text.Json.Serialization;
using NrgbWinUI.Models;
using NrgbWinUI.Pages;

namespace NrgbWinUI.Services;

/// <summary>
/// Source-generated JSON for every persisted document. This keeps
/// the on-disk shapes unchanged while removing reflection-based
/// serialization, so the trimmed publish can start and save/load
/// settings, profiles, colours and window state safely.
/// </summary>
[JsonSourceGenerationOptions(WriteIndented = true)]
[JsonSerializable(typeof(AppSettings))]
[JsonSerializable(typeof(SettingsStore.SavedLook))]
[JsonSerializable(typeof(WindowState))]
[JsonSerializable(typeof(Dictionary<string, LightingProfileDocument>))]
[JsonSerializable(typeof(LightingProfileDocument))]
[JsonSerializable(typeof(Dictionary<string, PageHelpers.ProfileLook>))]
[JsonSerializable(typeof(ColourStoreDocument))]
internal partial class NrgbJsonContext : JsonSerializerContext
{
}

/// <summary>Rust preview DTOs arrive with camelCase field names.</summary>
[JsonSourceGenerationOptions(PropertyNameCaseInsensitive = true)]
[JsonSerializable(typeof(RustCoreBridge.DiffusedTubeFrameDto))]
internal partial class RustJsonContext : JsonSerializerContext
{
}
