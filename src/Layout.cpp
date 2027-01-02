// Checks the offsets that Guard.h, Materials.h, Globals.h, Order.h, Underfoot.h and Worn.h read the game's
// memory by against the library's own classes, so that a slip or a changed layout stops the build and not the
// game.
//
// It is compiled with every build and linked into nothing (CMakeLists.txt). The library's class
// headers hold a few addresses that are looked up the moment Windows loads a file with them in it.
// With them in the plugin, the library would open the address database before the plugin's first
// line ran, and end the game if it couldn't. So no file of the plugin's includes those headers.

#include "PCH.h"

#include "RE/Fallout.h"

#include "Globals.h"
#include "Guard.h"
#include "Materials.h"
#include "Order.h"
#include "Underfoot.h"
#include "Worn.h"

namespace
{
	namespace At = Underfoot::At;
	static_assert(offsetof(RE::TESObjectREFR, data) + offsetof(RE::OBJ_REFR, location) == At::kPosition);
	static_assert(offsetof(RE::TESObjectREFR, parentCell) == At::kCell);
	static_assert(offsetof(RE::TESObjectCELL, worldSpace) == At::kCellWorld);
	static_assert(offsetof(RE::TESObjectREFR, data) + offsetof(RE::OBJ_REFR, objectReference) == Guard::At::kBase);
	static_assert(offsetof(RE::Actor, race) == Guard::At::kRace);
	static_assert(offsetof(RE::Actor, currentProcess) == At::kProcess);
	static_assert(offsetof(RE::AIProcess, middleHigh) == At::kMiddleHigh);
	static_assert(offsetof(RE::MiddleHighProcessData, charController) == At::kController && sizeof(RE::NiPointer<RE::bhkCharacterController>) == sizeof(void*));

	using Controller = RE::bhkCharacterController;
	static_assert(offsetof(Controller, surfaceInfo) == At::kFirst);
	static_assert(offsetof(Controller, surfaceInfo) + offsetof(RE::hknpCharacterSurfaceInfo, supportedState) == At::kSupport && sizeof(RE::hknpCharacterSurfaceInfo::supportedState) == 1);
	static_assert(offsetof(Controller, context) + offsetof(RE::hknpCharacterContext, currentState) == At::kMotion);
	static_assert(offsetof(Controller, context) + offsetof(RE::hknpCharacterContext, numUpdatesInCurrentState) == At::kMotionCount);
	static_assert(offsetof(Controller, waterHeight) == At::kWaterHeight);
	static_assert(offsetof(Controller, fallStartHeight) == At::kFallStart);
	static_assert(offsetof(Controller, fallTime) == At::kFallTime);
	static_assert(offsetof(Controller, supportCount) == At::kContacts);
	static_assert(offsetof(Controller, supportMaterial) == At::kMaterial);
	static_assert(offsetof(Controller, supportLayer) == At::kLayer && offsetof(Controller, supportLayer) + sizeof(Controller::supportLayer) == At::kEnd);
	static_assert(sizeof(RE::hknpCharacterContext::currentState) == 4 && sizeof(RE::hknpCharacterContext::numUpdatesInCurrentState) == 4 && sizeof(Controller::waterHeight) == 4 && sizeof(Controller::fallStartHeight) == 4);
	static_assert(sizeof(Controller::fallTime) == 4 && sizeof(Controller::supportCount) == 4 && sizeof(Controller::supportMaterial) == 4 && sizeof(Controller::supportLayer) == 4);
	using MotionType = RE::hknpCharacterState::hknpCharacterStateType;
	static_assert(std::to_underlying(MotionType::kOnGround) == std::to_underlying(Ground::Motion::kOnGround) && std::to_underlying(MotionType::kJumping) == std::to_underlying(Ground::Motion::kJumping) &&
				  std::to_underlying(MotionType::kInAir) == std::to_underlying(Ground::Motion::kInAir) && std::to_underlying(MotionType::kClimbing) == std::to_underlying(Ground::Motion::kClimbing) &&
				  std::to_underlying(MotionType::kFlying) == std::to_underlying(Ground::Motion::kFlying) && std::to_underlying(MotionType::kSwimming) == std::to_underlying(Ground::Motion::kSwimming) &&
				  std::to_underlying(MotionType::kFloating) == std::to_underlying(Ground::Motion::kFloating));
	static_assert(std::to_underlying(RE::hknpCharacterSurfaceInfo::SupportedState::kUnsupported) == 0 && std::to_underlying(RE::hknpCharacterSurfaceInfo::SupportedState::kSliding) == 1 && std::to_underlying(RE::hknpCharacterSurfaceInfo::SupportedState::kSupported) == 2);

	static_assert(offsetof(RE::TESForm, formID) == Materials::At::kFormID && Guard::At::kFormID == Materials::At::kFormID);
	static_assert(offsetof(RE::TESNPC, formRace) == Guard::At::kBaseRace);
	static_assert(offsetof(RE::TESNPC, keywords) == Guard::At::kBaseKeywords && offsetof(RE::TESNPC, numKeywords) == Guard::At::kBaseKeywords + 8);
	static_assert(offsetof(RE::TESRace, keywords) == Guard::At::kRaceKeywords && offsetof(RE::TESRace, numKeywords) == Guard::At::kRaceKeywords + 8);
	static_assert(offsetof(RE::TESRace, data) + offsetof(RE::RACE_DATA, flags) == Guard::At::kRaceFlags);
	static_assert(offsetof(RE::BGSMaterialType, parentType) == Materials::At::kParent);
	static_assert(offsetof(RE::BGSMaterialType, materialName) == Materials::At::kName);
	static_assert(offsetof(RE::BGSMaterialType, materialID) == Materials::At::kNumber);
	static_assert(offsetof(RE::BGSCollisionLayer, collisionIdx) == Materials::At::kLayerNumber);
	static_assert(offsetof(RE::BGSCollisionLayer, name) == Materials::At::kLayerName);
	static_assert(offsetof(RE::TESGlobal, formEditorID) == Globals::At::kName && sizeof(RE::BSStringT<char>) == 0x10);
	static_assert(offsetof(RE::TESGlobal, value) == Globals::At::kValue);
	static_assert(offsetof(RE::TESForm, formFlags) == Globals::At::kFlags && sizeof(RE::TESForm::formFlags) == 4 && sizeof(RE::TESForm::formID) == 4 && sizeof(RE::TESGlobal::value) == 4);

	static_assert(offsetof(RE::TESDataHandler, formArrays) == Materials::At::kForms && sizeof(RE::BSTArray<RE::TESForm*>) == Materials::At::kArrayBytes);
	static_assert(Guard::At::kFormArrays == Materials::At::kForms && Guard::At::kFormArrayBytes == Materials::At::kArrayBytes && Guard::At::kFormArraySize == Materials::At::kArraySize);
	static_assert(std::to_underlying(RE::ENUM_FORM_ID::kRACE) == Guard::At::kRaceKind && std::to_underlying(RE::ENUM_FORM_ID::kMATT) == Materials::At::kMaterialKind);
	static_assert(std::to_underlying(RE::ENUM_FORM_ID::kCOLL) == Materials::At::kLayerKind && std::to_underlying(RE::ENUM_FORM_ID::kGLOB) == Globals::At::kKind);
	static_assert(offsetof(RE::TESDataHandler, compiledFileCollection) + offsetof(RE::TESFileCollection, files) == Materials::At::kFiles);
	static_assert(offsetof(RE::TESFile, filename) == Materials::At::kFileName && sizeof(RE::TESFile::filename) == Materials::At::kFileNameBytes);
	static_assert(offsetof(RE::TESFile, compileIndex) == Materials::At::kFileIndex && sizeof(RE::TESFile::compileIndex) == 1);
	static_assert(sizeof(RE::BSStringPool::Entry) == 0x18);  // Memory.cpp and Worn.cpp read a name's text after it

	// The load order, and everything there is to wear
	static_assert(offsetof(RE::TESForm, formID) == Order::At::kFormID && Order::At::kForms == Materials::At::kForms && Order::At::kArrayBytes == Materials::At::kArrayBytes && Order::At::kArraySize == Materials::At::kArraySize);
	static_assert(std::to_underlying(RE::ENUM_FORM_ID::kARMO) == Order::At::kArmorKind && std::to_underlying(RE::ENUM_FORM_ID::kKYWD) == Order::At::kKeywordKind);
	static_assert(offsetof(RE::TESDataHandler, compiledFileCollection) + offsetof(RE::TESFileCollection, files) == Order::At::kFiles);
	static_assert(offsetof(RE::TESDataHandler, compiledFileCollection) + offsetof(RE::TESFileCollection, smallFiles) == Order::At::kLightFiles);
	static_assert(offsetof(RE::TESFile, filename) == Order::At::kFileName && sizeof(RE::TESFile::filename) == Order::At::kFileNameBytes);
	static_assert(offsetof(RE::TESFile, compileIndex) == Order::At::kFileIndex && offsetof(RE::TESFile, smallFileCompileIndex) == Order::At::kLightIndex);

	// What she has on
	static_assert(offsetof(RE::Actor, biped) == Worn::At::kBiped);
	static_assert(offsetof(RE::TESRace, formSkin) == Worn::At::kRaceSkin && offsetof(RE::TESNPC, formSkin) == Worn::At::kBaseSkin);
	static_assert(offsetof(RE::BipedAnim, object) == Worn::At::kSlots && sizeof(RE::BIPOBJECT) == Worn::At::kSlotSize);
	static_assert(std::to_underlying(RE::BIPED_OBJECT::kEditorCount) == Worn::kSlotCount);
	static_assert(offsetof(RE::BIPOBJECT, parent) + offsetof(RE::BGSObjectInstance, object) == Worn::At::kSlotForm);
	static_assert(offsetof(RE::BIPOBJECT, parent) + offsetof(RE::BGSObjectInstance, instanceData) == Worn::At::kSlotCopy && sizeof(RE::BSTSmartPointer<RE::TBO_InstanceData>) == sizeof(void*));
	static_assert(offsetof(RE::BIPOBJECT, part) == Worn::At::kSlotModel && std::is_same_v<decltype(RE::BIPOBJECT::part), RE::TESModel*>);
	static_assert(offsetof(RE::TESModel, model) == Worn::At::kModelPath && sizeof(RE::BSFixedString) == sizeof(void*));
	static_assert(offsetof(RE::TESForm, formID) == Worn::At::kFormID && offsetof(RE::TESObjectARMO, fullName) == Worn::At::kName);
	static_assert(offsetof(RE::TESObjectARMO, keywords) == Worn::At::kArmorKeywords && offsetof(RE::TESObjectARMO, numKeywords) == Worn::At::kArmorKeywords + 8);
	static_assert(offsetof(RE::TESObjectARMO::InstanceData, keywords) == Worn::At::kCopyKeywords);
	static_assert(offsetof(RE::BGSKeywordForm, keywords) == Worn::At::kKeywords && offsetof(RE::BGSKeywordForm, numKeywords) == Worn::At::kKeywords + 8);
}
