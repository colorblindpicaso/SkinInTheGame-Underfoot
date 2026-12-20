#pragma once

// The precompiled header: the library, the log's file sink, and the two Windows shell calls the
// library already declares for itself, so no Windows header is needed.
#include "F4SE/F4SE.h"
#include "RE/Fallout.h"
#include "REX/W32/OLE32.h"
#include "REX/W32/SHELL32.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <excpt.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace std::literals;

#define DLLEXPORT __declspec(dllexport)
