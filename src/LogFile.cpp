#include "LogFile.h"

#include <chrono>
#include <format>
#include <string>
#include <utility>

using namespace std::literals;

// Windows' own calls, declared here as in Memory.cpp, since the tests have no library.
extern "C" {
__declspec(dllimport) void* __stdcall CreateFileW(const wchar_t*, unsigned long, unsigned long, void*, unsigned long, unsigned long, void*);
__declspec(dllimport) int __stdcall   WriteFile(void*, const void*, unsigned long, unsigned long*, void*);
__declspec(dllimport) int __stdcall   CloseHandle(void*);
__declspec(dllimport) void __stdcall  GetLocalTime(void*);
}

namespace LogFile
{
	constinit Counts g_counts;

	namespace
	{
		using Clock = std::chrono::steady_clock;

		// Set as it's opened, before there's a line, and only read after.
		constinit void*            g_file = nullptr;
		constinit std::string_view g_name;
		constinit Room             g_room;

		constexpr unsigned long kAppend = 0x00000004;  // FILE_APPEND_DATA: what's written goes to the file's end, wherever that is by then
		constexpr unsigned long kSynchronize = 0x00100000;
		constexpr unsigned long kGenericWrite = 0x40000000;
		constexpr unsigned long kOthersMay = 0x00000003;  // read it, and write to it
		constexpr unsigned long kAnew = 2;                // CREATE_ALWAYS
		constexpr unsigned long kAsItIs = 4;              // OPEN_ALWAYS

		// The time as Windows gives it: a SYSTEMTIME.
		struct Time
		{
			std::uint16_t year, month, weekday, day, hour, minute, second, thousandth;
		};

		[[nodiscard]] void* OpenFor(const std::filesystem::path& a_path, unsigned long a_what, unsigned long a_how)
		{
			void* const file = CreateFileW(a_path.c_str(), a_what, kOthersMay, nullptr, a_how, 0x80, nullptr);
			return file == reinterpret_cast<void*>(~std::uintptr_t{ 0 }) ? nullptr : file;
		}

		// A line, in one piece. False if it isn't all there.
		bool Put(std::string_view a_line)
		{
			Time now{};
			GetLocalTime(&now);
			const auto    text = std::format("[{:04}-{:02}-{:02} {:02}:{:02}:{:02}.{:03}] [{}] [info] {}\r\n", now.year, now.month, now.day, now.hour, now.minute, now.second, now.thousandth, g_name, a_line);
			unsigned long written = 0;
			return WriteFile(g_file, text.data(), static_cast<unsigned long>(text.size()), &written, nullptr) != 0 && written == text.size();
		}
	}

	bool Open(const std::filesystem::path& a_path, std::string_view a_name, const Room& a_room) noexcept
	{
		try {
			if (g_file) {
				CloseHandle(std::exchange(g_file, nullptr));
			}
			void* const empty = OpenFor(a_path, kGenericWrite, kAnew);
			if (!empty) {
				return false;
			}
			CloseHandle(empty);
			g_name = a_name;
			g_room = a_room;
			g_counts.lines = g_counts.inMinute = g_counts.leftOut = g_counts.lost = 0;
			g_counts.minute = 0;
			g_counts.full = false;
			g_file = OpenFor(a_path, kAppend | kSynchronize, kAsItIs);
			return g_file != nullptr;
		} catch (...) {
			return false;
		}
	}

	bool Write(std::string_view a_line, bool a_always) noexcept
	{
		if (!g_file) {
			return false;
		}
		try {
			auto&      counts = g_counts;
			const auto now = Clock::now().time_since_epoch().count();
			if (auto began = counts.minute.load(); now - began >= Clock::duration{ 1min }.count() && counts.minute.compare_exchange_strong(began, now)) {
				counts.inMinute = 0;
				if (const auto left = counts.leftOut.exchange(0); left != 0 && counts.lines + 2 < g_room.session) {
					++counts.lines;
					Put(std::format("log: {} lines left out of that minute", left));
				}
			}
			if (!a_always && counts.lines + 1 >= g_room.session) {
				if (counts.full.exchange(true) || counts.lines >= g_room.session) {
					return false;
				}
				Put(std::format("log: this is line {}, the last a session holds{}", ++counts.lines, g_room.end));
				return true;
			}
			if (!a_always && counts.inMinute >= (a_line.contains(g_room.words) ? g_room.minute : g_room.minute - g_room.kept)) {
				++counts.leftOut;
				return false;
			}
			++counts.inMinute;
			++counts.lines;
			if (!Put(a_line)) {
				++counts.lost;
			} else if (const auto lost = counts.lost.exchange(0); lost != 0) {
				Put(std::format("log: {} lines before that one couldn't be written", lost));
			}
		} catch (...) {
		}
		return false;
	}
}
