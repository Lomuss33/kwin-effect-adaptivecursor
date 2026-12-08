#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

"""Append-only KConfig/KCM ABI checks for Adaptive Cursor v0.2.3."""

import json
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET


KCFG_NS = {"k": "http://www.kde.org/standards/kcfg/1.0"}


def combo_items(ui_root: ET.Element, object_name: str) -> list[str]:
    widget = next(
        (node for node in ui_root.iter("widget") if node.get("name") == object_name),
        None,
    )
    assert widget is not None, f"missing UI widget {object_name}"
    result: list[str] = []
    for item in widget.findall("item"):
        text = item.find("./property[@name='text']/string")
        assert text is not None and text.text is not None, f"unlabeled item in {object_name}"
        result.append(text.text)
    return result


def main() -> int:
    source_dir = Path(sys.argv[1])
    kcfg_root = ET.parse(source_dir / "adaptivecursorconfig.kcfg").getroot()
    ui_root = ET.parse(source_dir / "kcm" / "adaptivecursor_config.ui").getroot()
    kcm_source = (source_dir / "kcm" / "adaptivecursor_config.cpp").read_text(encoding="utf-8")

    group = kcfg_root.find("k:group", KCFG_NS)
    assert group is not None and group.get("name") == "Effect-adaptivecursor"
    entries = {entry.get("name"): entry for entry in group.findall("k:entry", KCFG_NS)}

    def value(entry_name: str, child: str) -> str:
        node = entries[entry_name].find(f"k:{child}", KCFG_NS)
        assert node is not None and node.text is not None
        return node.text.strip()

    # Existing values are persisted ABI and may not be renumbered.
    assert value("RenderMode", "max") == "4"
    assert value("RenderMode", "default") == "4"
    assert value("Preset", "max") == "6"
    assert value("Preset", "default") == "2"
    assert value("OutlineStyle", "max") == "7"
    assert value("OutlineStyle", "default") == "0"
    assert entries["OutlineWidth"].get("type") == "Double"
    assert value("OutlineWidth", "default") == "1.00"
    assert value("OutlineWidth", "min") == "0.00"
    assert value("OutlineWidth", "max") == "8.00"

    outline_width_widget = next(
        node for node in ui_root.iter("widget") if node.get("name") == "kcfg_OutlineWidth"
    )
    assert outline_width_widget.get("class") == "QDoubleSpinBox"
    step = outline_width_widget.find("./property[@name='singleStep']/double")
    assert step is not None and step.text == "0.25"

    # Missing new keys preserve v0.2.1 behavior. Ultimate is explicit rather
    # than a silent upgrade-time migration of an existing configuration.
    assert value("GeometryMode", "default") == "0"
    assert value("GeometryMode", "max") == "1"
    assert value("DecisionGranularity", "default") == "0"
    assert value("DecisionGranularity", "max") == "3"
    assert value("DecisionHysteresis", "default") == "0.00"

    # Geometry is used only for cursor shape. Background reference selection
    # has its own unambiguous key.
    assert list(entries).count("GeometryMode") == 1
    assert "DecisionGranularity" in entries
    for required in (
        "RegionalRadius",
        "DecisionHysteresis",
        "AutomaticComplexityThreshold",
    ):
        assert required in entries

    assert combo_items(ui_root, "kcfg_Preset") == [
        "Windows Inverted",
        "Maximum Contrast",
        "Adaptive — Recommended",
        "Minimal",
        "Custom",
        "Ultimate Adaptive",
        "Smart Contrast (preferred)",
    ]
    assert combo_items(ui_root, "kcfg_GeometryMode") == [
        "Native semantic geometry",
        "Minimal geometric arrow when safe",
    ]
    assert combo_items(ui_root, "kcfg_OutlineStyle") == [
        "Adaptive black/white",
        "Black",
        "White",
        "Dual white/black",
        "None",
        "Opposite interior polarity",
        "Exact RGB complement of interior",
        "Local Adaptive B/W (split perimeter)",
    ]
    assert combo_items(ui_root, "kcfg_DecisionGranularity") == [
        "Per Pixel",
        "Regional",
        "Whole Cursor",
        "Intelligent Automatic",
    ]
    preview = next(
        (node for node in ui_root.iter("widget") if node.get("name") == "appearancePreview"),
        None,
    )
    assert preview is not None and preview.get("class") == "AdaptiveCursorPreview"
    for required_widget in (
        "scrollArea",
        "supportWarningFrame",
        "effectDisabledFrame",
        "enableEffectButton",
        "smartContrastButton",
        "compactRecommendedButton",
        "exactInversionButton",
        "restoreNativeButton",
        "modeStatusLabel",
        "outlineWidthSlider",
        "configureCursorThemeButton",
        "advancedToggleButton",
        "advancedContainer",
    ):
        found = next(
            (node for node in ui_root.iter("widget") if node.get("name") == required_widget),
            None,
        )
        assert found is not None, f"missing KCM UI widget {required_widget}"
    assert "void AdaptiveCursorConfigModule::updatePreview()" in kcm_source
    for preview_field in (
        "kcfg_GeometryMode->currentIndex()",
        "kcfg_RenderMode->currentIndex()",
        "kcfg_OutlineStyle->currentIndex()",
        "kcfg_OutlineWidth->value()",
        "kcfg_DecisionGranularity->currentIndex()",
        "kcfg_MinimumContrast->value()",
        "kcfg_InversionStrength->value()",
    ):
        assert preview_field in kcm_source, f"preview is not wired to {preview_field}"

    # Presets 0,1,2,3,5,6 are named; Custom remains 4. Every named preset
    # sets every output-affecting field to avoid stale hidden configuration.
    assert "constexpr int CustomPreset = 4;" in kcm_source
    assert "case 5: // Ultimate Adaptive" in kcm_source
    assert "case 6: // Smart Contrast" in kcm_source
    preset_fields = (
        "kcfg_GeometryMode->setCurrentIndex",
        "kcfg_RenderMode->setCurrentIndex",
        "kcfg_OutlineStyle->setCurrentIndex",
        "kcfg_OutlineWidth->setValue",
        "kcfg_DecisionGranularity->setCurrentIndex",
        "kcfg_MinimumContrast->setValue",
        "kcfg_TransitionSoftness->setValue",
        "kcfg_InversionStrength->setValue",
        "kcfg_AdaptiveThreshold->setValue",
        "kcfg_AdaptiveSoftness->setValue",
        "kcfg_RegionalRadius->setValue",
        "kcfg_DecisionHysteresis->setValue",
        "kcfg_AutomaticComplexityThreshold->setValue",
    )
    for field in preset_fields:
        count = kcm_source.count(field)
        assert count == 6, f"all six named presets must set {field}; found {count}"

    # Preferred Ultimate contract: Minimal + Hybrid + Opposite + one logical
    # pixel + Automatic + 4.5:1 + exact inversion strength.
    ultimate = kcm_source.split("case 5: // Ultimate Adaptive", 1)[1].split("break;", 1)[0]
    for statement in (
        "kcfg_GeometryMode->setCurrentIndex(1)",
        "kcfg_RenderMode->setCurrentIndex(4)",
        "kcfg_OutlineStyle->setCurrentIndex(5)",
        "kcfg_OutlineWidth->setValue(1)",
        "kcfg_DecisionGranularity->setCurrentIndex(3)",
        "kcfg_MinimumContrast->setValue(4.5)",
        "kcfg_InversionStrength->setValue(1.0)",
    ):
        assert statement in ultimate, f"Ultimate is missing {statement}"

    # Preferred v0.2.3 contract: exact inversion is independent from a locally
    # split, nearest-filtered Regional black/white perimeter.
    smart = kcm_source.split("case 6: // Smart Contrast", 1)[1].split("break;", 1)[0]
    for statement in (
        "kcfg_GeometryMode->setCurrentIndex(1)",
        "kcfg_RenderMode->setCurrentIndex(1)",
        "kcfg_OutlineStyle->setCurrentIndex(7)",
        "kcfg_OutlineWidth->setValue(1)",
        "kcfg_DecisionGranularity->setCurrentIndex(1)",
        "kcfg_RegionalRadius->setValue(3.0)",
        "kcfg_DecisionHysteresis->setValue(0.02)",
        "kcfg_InversionStrength->setValue(1.0)",
    ):
        assert statement in smart, f"Smart Contrast is missing {statement}"

    cmake_text = (source_dir.parent / "CMakeLists.txt").read_text(encoding="utf-8")
    cmake_match = re.search(
        r"project\(\s*kwin-effect-adaptivecursor\s+VERSION\s+([0-9.]+)",
        cmake_text,
    )
    assert cmake_match is not None, "missing project VERSION in CMakeLists.txt"
    metadata = json.loads((source_dir / "metadata.json").read_text(encoding="utf-8"))
    assert metadata["KPlugin"]["Version"] == cmake_match.group(1), (
        f"src/metadata.json Version {metadata['KPlugin']['Version']!r} "
        f"does not match CMakeLists.txt {cmake_match.group(1)!r}"
    )

    print("adaptive cursor configuration ABI checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
