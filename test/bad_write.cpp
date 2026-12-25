// Writes to a file that go wrong: every call to Windows' own WriteFile that this program or the plugin's DLL makes can be
// led through here first. So a line of the plugin's log can break off in the middle, with a bad address, as it would if a page
// of code couldn't be read from the disk just then; or take its time; or find the disk full.
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace
{
	decltype(&WriteFile)       g_real = nullptr;  // Windows' own, by its address, since the slots lead here
	std::atomic<unsigned long> g_writes{ 0 };
	unsigned long              g_bad = 0;
	std::string                g_line;  // a line with this in it breaks off, once,
	bool                       g_broke = false;
	std::string                g_slow;  // one with this in it takes three seconds,
	std::string                g_full;  // and there's no room on the disk for one with this

	BOOL WINAPI Ours(HANDLE a_file, LPCVOID a_from, DWORD a_count, LPDWORD a_written, LPOVERLAPPED a_later)
	{
		const std::string_view text(static_cast<const char*>(a_from), a_count);
		const bool             bad = !g_line.empty() && text.find(g_line) != std::string_view::npos;
		if (bad) {
			g_line.clear();
			g_broke = true;
		}
		if (++g_writes == g_bad || bad) {
			*reinterpret_cast<volatile int*>(0x10) = 1;  // nowhere
		}
		if (!g_slow.empty() && text.find(g_slow) != std::string_view::npos) {
			Sleep(3000);
		}
		if (!g_full.empty() && text.find(g_full) != std::string_view::npos) {
			SetLastError(ERROR_DISK_FULL);
			return FALSE;
		}
		return g_real(a_file, a_from, a_count, a_written, a_later);
	}

	void Turn(HMODULE a_module)  // to this, whatever its table of imports has for WriteFile
	{
		const auto  base = reinterpret_cast<std::uint8_t*>(a_module);
		const auto  headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
		const auto& imports = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
		if (imports.VirtualAddress == 0) {
			return;
		}
		for (auto from = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + imports.VirtualAddress); from->Name != 0; ++from) {
			if (from->OriginalFirstThunk == 0) {
				continue;  // no names are left to go by
			}
			auto name = reinterpret_cast<const IMAGE_THUNK_DATA*>(base + from->OriginalFirstThunk);
			auto slot = reinterpret_cast<IMAGE_THUNK_DATA*>(base + from->FirstThunk);
			for (; name->u1.AddressOfData != 0; ++name, ++slot) {
				if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal) || std::strcmp(reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + name->u1.AddressOfData)->Name, "WriteFile") != 0) {
					continue;
				}
				DWORD was = 0;
				VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &was);
				slot->u1.Function = reinterpret_cast<ULONGLONG>(&Ours);
				VirtualProtect(slot, sizeof(*slot), was, &was);
			}
		}
	}
}

// From now on, for this program itself, or for a DLL that's loaded.
void WatchWrites(void* a_module)
{
	g_real = reinterpret_cast<decltype(g_real)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "WriteFile")));
	if (g_real) {
		Turn(a_module ? static_cast<HMODULE>(a_module) : GetModuleHandleW(nullptr));
	}
}

// How many there have been, and the one that's to go wrong, counted from the first of all; 0 for none.
unsigned long Writes() { return g_writes; }
void          BreakWrite(unsigned long a_which) { g_bad = a_which; }

// The line that's to break off, and whether it has. And those that are to be slow, or not to be written at all; or none.
void BreakLine(const std::string& a_text) { g_line = a_text; g_broke = false; }
bool LineBroke() { return g_broke; }
void SlowLine(const std::string& a_text) { g_slow = a_text; }
void NoRoomFor(const std::string& a_text) { g_full = a_text; }

// Whether this isn't Windows, but Wine: there, two threads that write to a file's end at once may write over each other.
bool OnWine() { return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr; }
