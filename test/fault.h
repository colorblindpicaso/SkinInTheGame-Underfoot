#pragma once
// Tells the reader's filter of a fault that never happened, the way Windows would (the start of an
// EXCEPTION_RECORD, behind a pointer), and returns the code it kept, or 0 if it left the fault alone.
// Made up like this, since a page that has lost its guard for good can't be had on demand. a_at and
// a_bytes are what was being touched, and a_numbers how many of the two last words Windows filled in.
inline unsigned long TellOfFault(std::uint32_t a_code, std::uint64_t a_touched, std::uint64_t a_at = 0, std::size_t a_bytes = 0, std::uint32_t a_numbers = 2)
{
	struct Record { std::uint32_t code, flags; const void* next; const void* where; std::uint32_t count; std::uint64_t kind, touched; };
	const Record      record{ a_code, 0, nullptr, nullptr, a_numbers, 0, a_touched };
	const void* const first = &record;
	unsigned long     kept = 0;
	return Memory::Filter(&first, kept, a_at, a_bytes) == 1 ? kept : 0;
}
