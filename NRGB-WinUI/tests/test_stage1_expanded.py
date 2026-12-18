"""Stage 1 expanded modules: catalogue, components, effects,
macros, profiles, lifecycle. Static contract checks plus real
catalogue data checks (counts, honest statuses, no VERIFIED
catalogue entry)."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="ignore")


class TestStage1Expanded(unittest.TestCase):
    def test_device_target_catalogue_data(self):
        doc = json.loads(read("backend/device-target-catalogue.json"))
        self.assertEqual(doc["schema"],
                         "nrgb-device-target-catalogue")
        targets = doc["targets"]
        self.assertEqual(len(targets), 500)
        self.assertEqual(doc["count"], 500)
        statuses = {t["status"] for t in targets}
        self.assertNotIn("VERIFIED", statuses)
        self.assertTrue(statuses <= {
            "DETECTED ONLY", "PENDING CAPTURE", "BLOCKED"})
        brands = {t["brand"] for t in targets}
        self.assertEqual(len(brands), 70)
        self.assertEqual(
            sum(1 for t in targets if t["vid"]), 462)
        self.assertEqual(
            sum(1 for t in targets if t["pid"]), 325)
        for t in targets:
            if t["category"] in ("ram", "gpu"):
                self.assertEqual(t["status"], "BLOCKED", t)
            # No copied material fields.
            self.assertEqual(set(t), {"brand", "name", "category",
                "vid", "pid", "transportHint", "status"})

    def test_component_target_catalogue_data(self):
        doc = json.loads(
            read("backend/component-target-catalogue.json"))
        items = doc["components"]
        self.assertEqual(len(items), 209)
        self.assertTrue(all(
            i["status"] == "DETECTED ONLY" for i in items))
        kinds = {i["kind"] for i in items}
        self.assertIn("fan", kinds)
        self.assertIn("strip", kinds)

    def test_component_layout_model(self):
        code = read("Models/ComponentLayout.cs")
        for symbol in ["ComponentDefinition", "ComponentKind",
                       "ComponentGeometry", "GeneratePositions",
                       "Ring", "Linear", "Grid"]:
            self.assertIn(symbol, code, symbol)
        self.assertIn("never VERIFIED", code)

    def test_effect_model(self):
        code = read("Models/EffectModel.cs")
        for symbol in ["LocalEffectRegistry", "EffectParameters",
                       "LocalEffectEngine", "rainbow-wave",
                       "breathing", "gradient", "comet"]:
            self.assertIn(symbol, code, symbol)
        self.assertNotIn("ApplyAsync", code)

    def test_macro_model_lighting_only(self):
        code = read("Models/MacroModel.cs")
        for symbol in ["MacroDefinition", "MacroTriggerKind",
                       "MacroActionKind", "MacroPlanner",
                       "TriggerRuntimeVerified"]:
            self.assertIn(symbol, code, symbol)
        for banned in ["KillProcess", "RunApplication",
                       "PressKey", "PasteText"]:
            self.assertNotIn(banned, code, banned)

    def test_profile_schema(self):
        code = read("Models/ProfileSchema.cs")
        for symbol in ["NrgbProfileDocument", "SchemaVersion",
                       "UnrestorablePlacements", "TryParse"]:
            self.assertIn(symbol, code, symbol)

    def test_lifecycle_manager(self):
        code = read("Services/PluginLifecycleManager.cs")
        for symbol in ["PluginLifecycleManager", "InitializeAll",
                       "RenderAll", "ShutdownAll",
                       "PluginLifecycleState"]:
            self.assertIn(symbol, code, symbol)

    def test_catalogue_loader_honest(self):
        code = read("Services/DeviceTargetCatalogue.cs")
        for symbol in ["DeviceTargetCatalogue", "MatchUsbId",
                       "LoadError", "never authorises"]:
            self.assertIn(symbol, code, symbol)

    def test_csproj_ships_catalogues(self):
        csproj = read("NRGB.WinUI.csproj")
        self.assertIn("device-target-catalogue.json", csproj)
        self.assertIn("component-target-catalogue.json", csproj)

    def test_no_other_software_material(self):
        # Code carries no other software's name/branding. The
        # catalogue JSON holds factual device identity names only
        # (a product name may mention its own ecosystem), so it is
        # checked for source-product material, not device names.
        blob = ""
        for rel in ["Models/ComponentLayout.cs",
                    "Models/EffectModel.cs",
                    "Models/MacroModel.cs",
                    "Models/ProfileSchema.cs",
                    "Services/DeviceTargetCatalogue.cs",
                    "Services/PluginLifecycleManager.cs"]:
            blob += read(rel).lower()
        for name in ["signalrgb", "openrgb", "icue",
                     "mystic light", "rgb fusion", "polychrome",
                     "aura sync", "whirlwind"]:
            self.assertNotIn(name, blob, name)
        catalogue = (read("backend/device-target-catalogue.json") +
                     read("backend/component-target-catalogue.json")
                     ).lower()
        for name in ["signalrgb", "openrgb", "whirlwind", "http"]:
            self.assertNotIn(name, catalogue, name)


if __name__ == "__main__":
    unittest.main()
