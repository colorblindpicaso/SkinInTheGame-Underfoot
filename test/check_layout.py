#!/usr/bin/env python3
"""Checks the offsets in Guard.h, Materials.h, Globals.h, Order.h, Underfoot.h and Worn.h against the library's own annotations ("member;  // 148").

The build asserts the same offsets with the compiler; this catches a slip before a build is spent on it. Neither can
say whether the library's numbers are this game's. For that, the guard proves itself on the game's own records, and
every list of forms is judged by the classes in it.
Usage: check_layout.py <the library's include folder> <the src folder>"""
import re, sys

lib, src = sys.argv[1:3]
ours = {}
for name in ("Guard.h", "Materials.h", "Globals.h", "Order.h", "Underfoot.h", "Worn.h"):
    space = name[:-2]
    for m in re.finditer(r"constexpr std::(?:size_t|uint32_t)\s+(k\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+);", open(f"{src}/{name}", encoding="utf-8").read()):
        ours[f"{space}.{m[1]}"] = int(m[2], 0)
B, H = "RE/Bethesda/", "RE/Havok/"
C = B + "bhkCharacterController.h"
WANT = [  # ours, header, class, member (or a class it's made of), what to add to the annotation
    ("Underfoot.kPosition", B + "TESObjectREFRs.h", "TESObjectREFR", "data", 0x10), ("Underfoot.kCell", B + "TESObjectREFRs.h", "TESObjectREFR", "parentCell", 0), ("Globals.kFlags", B + "TESForms.h", "TESForm", "formFlags", 0), ("Guard.kBase", B + "TESObjectREFRs.h", "TESObjectREFR", "data", 0x20), ("Guard.kRace", B + "Actor.h", "Actor", "race", 0),
    ("Underfoot.kProcess", B + "Actor.h", "Actor", "currentProcess", 0), ("Underfoot.kMiddleHigh", B + "Actor.h", "AIProcess", "middleHigh", 0), ("Underfoot.kController", B + "Actor.h", "MiddleHighProcessData", "charController", 0),
    ("Underfoot.kFirst", C, "bhkCharacterController", "surfaceInfo", 0), ("Underfoot.kSupport", C, "bhkCharacterController", "surfaceInfo", 0x01), ("Underfoot.kMotion", C, "bhkCharacterController", "context", 0x20), ("Underfoot.kMotionCount", C, "bhkCharacterController", "context", 0x50),
    ("Underfoot.kWaterHeight", C, "bhkCharacterController", "waterHeight", 0), ("Underfoot.kFallStart", C, "bhkCharacterController", "fallStartHeight", 0), ("Underfoot.kFallTime", C, "bhkCharacterController", "fallTime", 0), ("Underfoot.kContacts", C, "bhkCharacterController", "supportCount", 0),
    ("Underfoot.kMaterial", C, "bhkCharacterController", "supportMaterial", 0), ("Underfoot.kLayer", C, "bhkCharacterController", "supportLayer", 0), ("Underfoot.kEnd", C, "bhkCharacterController", "stepHeight", 0),
    ("Materials.kFormID", B + "TESForms.h", "TESForm", "formID", 0), ("Guard.kFormID", B + "TESForms.h", "TESForm", "formID", 0), ("Materials.kParent", B + "TESForms.h", "BGSMaterialType", "parentType", 0), ("Materials.kName", B + "TESForms.h", "BGSMaterialType", "materialName", 0), ("Materials.kNumber", B + "TESForms.h", "BGSMaterialType", "materialID", 0),
    ("Materials.kLayerNumber", B + "TESForms.h", "BGSCollisionLayer", "collisionIdx", 0), ("Materials.kLayerName", B + "TESForms.h", "BGSCollisionLayer", "name", 0), ("Globals.kName", B + "TESForms.h", "TESGlobal", "formEditorID", 0), ("Globals.kNameLength", B + "TESForms.h", "TESGlobal", "formEditorID", 0x08), ("Globals.kValue", B + "TESForms.h", "TESGlobal", "value", 0),
    ("Guard.kBaseRace", B + "FormComponents.h", "TESRaceForm", "formRace", 0x1B0), ("Guard.kBaseKeywords", B + "TESBoundAnimObjects.h", "TESActorBase", "BGSKeywordForm", 0x10), ("Guard.kRaceKeywords", B + "TESRace.h", "TESRace", "BGSKeywordForm", 0x10), ("Guard.kRaceFlags", B + "TESRace.h", "TESRace", "data", 0x20),
    ("Materials.kForms", B + "TESDataHandler.h", "TESDataHandler", "formArrays[std::to_underlying(ENUM_FORM_ID::kTotal)]", 0), ("Guard.kFormArrays", B + "TESDataHandler.h", "TESDataHandler", "formArrays[std::to_underlying(ENUM_FORM_ID::kTotal)]", 0), ("Materials.kFiles", B + "TESDataHandler.h", "TESDataHandler", "compiledFileCollection", 0),
    ("Materials.kFileName", B + "TESFile.h", "TESFile", "filename[REX::W32::MAX_PATH]", 0), ("Materials.kFileIndex", B + "TESFile.h", "TESFile", "compileIndex", 0),
    ("Order.kFormID", B + "TESForms.h", "TESForm", "formID", 0), ("Order.kForms", B + "TESDataHandler.h", "TESDataHandler", "formArrays[std::to_underlying(ENUM_FORM_ID::kTotal)]", 0), ("Order.kFiles", B + "TESDataHandler.h", "TESDataHandler", "compiledFileCollection", 0), ("Order.kLightFiles", B + "TESDataHandler.h", "TESDataHandler", "compiledFileCollection", 0x18),
    ("Order.kFileName", B + "TESFile.h", "TESFile", "filename[REX::W32::MAX_PATH]", 0), ("Order.kFileIndex", B + "TESFile.h", "TESFile", "compileIndex", 0), ("Order.kLightIndex", B + "TESFile.h", "TESFile", "smallFileCompileIndex", 0),
    ("Worn.kBiped", B + "Actor.h", "Actor", "biped", 0), ("Worn.kRaceSkin", B + "TESRace.h", "TESRace", "BGSSkinForm", 0x08), ("Worn.kBaseSkin", B + "TESBoundAnimObjects.h", "TESActorBase", "BGSSkinForm", 0x08),
    ("Worn.kSlots", B + "TESObjectREFRs.h", "BipedAnim", "object[std::to_underlying(BIPED_OBJECT::kTotal)]", 0), ("Worn.kSlotForm", B + "TESObjectREFRs.h", "BIPOBJECT", "parent", 0), ("Worn.kSlotCopy", B + "TESObjectREFRs.h", "BGSObjectInstance", "instanceData", 0), ("Worn.kSlotModel", B + "TESObjectREFRs.h", "BIPOBJECT", "part", 0),
    ("Worn.kFormID", B + "TESForms.h", "TESForm", "formID", 0), ("Worn.kName", B + "TESBoundObjects.h", "TESObjectARMO", "TESFullName", 0x08), ("Worn.kArmorKeywords", B + "TESBoundObjects.h", "TESObjectARMO", "BGSKeywordForm", 0x10), ("Worn.kCopyKeywords", B + "TESBoundObjects.h", "TESObjectARMO", "keywords", 0),
    ("Worn.kKeywords", B + "FormComponents.h", "BGSKeywordForm", "keywords", 0), ("Worn.kModelPath", B + "FormComponents.h", "TESModel", "model", 0),
]
bad = 0
for name, header, owner, member, plus in WANT:
    text = open(f"{lib}/{header}", encoding="utf-8").read()
    start = re.search(rf"^\t*(?:class|struct)(?:\s+alignas\(\w+\))?(?:\s+__declspec\(novtable\))?\s+{owner}\b(?!\s*;)", text, re.M)
    found = re.search(rf"\b{re.escape(member)}(?:\{{[^}}]*\}})?[;,]?\s*(?://|/\*)\s*([0-9A-F]+)\b", text[start.end():]) if start else None
    says = int(found[1], 16) + plus if found else None
    if ours.get(name) != says:
        bad += 1
        print(f"  FAIL  {name}: ours {ours.get(name)}, the library's {owner}::{member} {says}")
print(f"{len(WANT) - bad} of {len(WANT)} offsets agree with the library's annotations")
kinds = dict(re.findall(r"\b(k\w+),?\s*//\s*([0-9A-F]{2})\s", open(f"{lib}/{B}TESForms.h", encoding="utf-8").read()))
for name, kind in (("Guard.kRaceKind", "kRACE"), ("Materials.kMaterialKind", "kMATT"), ("Materials.kLayerKind", "kCOLL"), ("Globals.kKind", "kGLOB"), ("Order.kArmorKind", "kARMO"), ("Order.kKeywordKind", "kKYWD")):
    if ours[name] != int(kinds[kind], 16):
        bad += 1
        print(f"  FAIL  {name}: ours {ours[name]}, the library's {kind} {kinds[kind]}")
known = {w[0] for w in WANT} | {"Guard.kRaceKind", "Materials.kMaterialKind", "Materials.kLayerKind", "Globals.kKind", "Order.kArmorKind", "Order.kKeywordKind"}
print("not annotated there, so asserted by the build alone:", ", ".join(sorted(set(ours) - known)))
sys.exit(bad != 0)
