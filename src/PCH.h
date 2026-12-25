#pragma once

// The precompiled header: the library, what the library logs to, and the two Windows shell calls the library
// already declares for itself, so no Windows header is needed. The library's class headers, which
// RE/Fallout.h brings in, stay out of it: Layout.cpp says why.
#include "F4SE/F4SE.h"
#include "REX/W32/OLE32.h"
#include "REX/W32/SHELL32.h"

#include <spdlog/sinks/base_sink.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace std::literals;

#define DLLEXPORT __declspec(dllexport)
