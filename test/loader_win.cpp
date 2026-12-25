// What the tests need of Windows: loading the plugin's own DLL, whether this program carries a version
// as the game's file does, the folder the plugin writes its log under, memory that can be written and
// run, and a page that's guarded or can't be written. Kept apart, since Windows' own headers define a
// good many words of ours.
#include <windows.h>
#include <initguid.h>
#include <knownfolders.h>
#include <shlobj.h>

#include <cstddef>
#include <filesystem>

void  MakeWritable(void* a_at, std::size_t a_size) { DWORD was = 0; VirtualProtect(a_at, a_size, PAGE_EXECUTE_READWRITE, &was); }
// A page of its own, how it's protected, and that changed: 0 for a page to read and write, 1 to read, 2 with a guard on it.
void* TakePage() { return VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); }
int   PageIs(const void* a_page) { MEMORY_BASIC_INFORMATION its{}; VirtualQuery(a_page, &its, sizeof(its)); return its.Protect == PAGE_READWRITE ? 0 : its.Protect == PAGE_READONLY ? 1 : its.Protect == (PAGE_READWRITE | PAGE_GUARD) ? 2 : 3; }
void  MakePage(void* a_page, int a_how) { DWORD was = 0; VirtualProtect(a_page, 4096, a_how == 0 ? PAGE_READWRITE : a_how == 1 ? PAGE_READONLY : PAGE_READWRITE | PAGE_GUARD, &was); }
void* LoadPlugin(const wchar_t* a_path) { return LoadLibraryW(a_path); }
void* InPlugin(void* a_plugin, const char* a_name) { return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(a_plugin), a_name)); }
void  UnloadPlugin(void* a_plugin) { FreeLibrary(static_cast<HMODULE>(a_plugin)); }
bool  HasFileVersion() { return FindResourceW(nullptr, MAKEINTRESOURCEW(1), reinterpret_cast<const wchar_t*>(16)) != nullptr; }
std::filesystem::path Documents()
{
	wchar_t*              at = nullptr;
	std::filesystem::path path;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &at))) {
		path = at;
	}
	CoTaskMemFree(at);
	return path;
}
