#include "core/log.hpp"

#ifdef __wasm__

#include <cstdio>

namespace dg4 {
namespace log {

namespace {
std::string g_wasm_log_path;
LogLevel g_wasm_min_level = LogLevel::Info;

const char* WasmLevelName(LogLevel level) {
	switch (level) {
	case LogLevel::Debug: return "DEBUG";
	case LogLevel::Info:  return "INFO ";
	case LogLevel::Warn:  return "WARN ";
	case LogLevel::Error: return "ERROR";
	case LogLevel::Fatal: return "FATAL";
	}
	return "INFO ";
}
} // namespace

bool Init(const std::string& file_path, LogLevel min_level) {
	g_wasm_log_path = file_path;
	g_wasm_min_level = min_level;
	return true;
}
void Shutdown() { std::fflush(stdout); }
void Flush() { std::fflush(stdout); }
void InstallCrashHandlers() {}
void SetMinLevel(LogLevel level) { g_wasm_min_level = level; }
const std::string& LogFilePath() { return g_wasm_log_path; }
void Write(LogLevel level, const char* tag, const std::string& message) {
	if (static_cast<int>(level) < static_cast<int>(g_wasm_min_level)) return;
	std::fprintf(stdout, "[%s] [%s] %s\n", WasmLevelName(level), tag ? tag : "APP", message.c_str());
	std::fflush(stdout);
}

} // namespace log
} // namespace dg4

#else

#include <chrono>
#include <csignal>
#include <cstdio>
#include <ctime>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace dg4 {
namespace log {

namespace {

struct LoggerState {
	std::mutex mtx;
	std::ofstream file;
	std::string file_path;
	LogLevel min_level = LogLevel::Debug;
	std::chrono::steady_clock::time_point start_time = std::chrono::steady_clock::now();
};

LoggerState& State() {
	static LoggerState s;
	return s;
}

const char* LevelName(LogLevel level) {
	switch (level) {
	case LogLevel::Debug: return "DEBUG";
	case LogLevel::Info:  return "INFO ";
	case LogLevel::Warn:  return "WARN ";
	case LogLevel::Error: return "ERROR";
	case LogLevel::Fatal: return "FATAL";
	}
	return "INFO ";
}

std::string FormatTimestamp(std::chrono::steady_clock::time_point start_time) {
	const auto now_sys = std::chrono::system_clock::now();
	const auto now_steady = std::chrono::steady_clock::now();
	const double elapsed = std::chrono::duration<double>(now_steady - start_time).count();

	const std::time_t tt = std::chrono::system_clock::to_time_t(now_sys);
	const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now_sys.time_since_epoch()).count() % 1000;

	std::tm local_tm{};
#if defined(_WIN32)
	localtime_s(&local_tm, &tt);
#else
	localtime_r(&tt, &local_tm);
#endif

	char buf[64];
	std::snprintf(buf, sizeof(buf), "[%04d-%02d-%02d %02d:%02d:%02d.%03d] [+%7.3fs]",
		local_tm.tm_year + 1900, local_tm.tm_mon + 1, local_tm.tm_mday,
		local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec,
		static_cast<int>(ms), elapsed);
	return std::string(buf);
}

void TerminateHandler() {
	std::string msg = "std::terminate called";
	if (auto eptr = std::current_exception()) {
		try {
			std::rethrow_exception(eptr);
		} catch (const std::exception& e) {
			msg += std::string(" with uncaught std::exception: ") + e.what();
		} catch (...) {
			msg += " with unknown uncaught exception";
		}
	}
	Write(LogLevel::Fatal, "CRASH", msg);
	Flush();
	std::abort();
}

#if defined(_WIN32)
LONG WINAPI Win32UnhandledExceptionFilter(EXCEPTION_POINTERS* info) {
	char buf[160];
	if (info && info->ExceptionRecord) {
		std::snprintf(buf, sizeof(buf),
			"Unhandled Win32 SEH exception code=0x%08lX at address=%p",
			static_cast<unsigned long>(info->ExceptionRecord->ExceptionCode),
			info->ExceptionRecord->ExceptionAddress);
	} else {
		std::snprintf(buf, sizeof(buf), "Unhandled Win32 SEH exception (no record)");
	}
	Write(LogLevel::Fatal, "CRASH", buf);
	Flush();
	return EXCEPTION_CONTINUE_SEARCH;
}
#else
void PosixSignalHandler(int sig) {
	const char* name = "UNKNOWN";
	switch (sig) {
	case SIGSEGV: name = "SIGSEGV"; break;
	case SIGABRT: name = "SIGABRT"; break;
	case SIGFPE:  name = "SIGFPE"; break;
	case SIGILL:  name = "SIGILL"; break;
	default: break;
	}
	Write(LogLevel::Fatal, "CRASH", std::string("Received fatal signal ") + name);
	Flush();
	std::signal(sig, SIG_DFL);
	std::raise(sig);
}
#endif

} // namespace

bool Init(const std::string& file_path, LogLevel min_level) {
#if defined(_WIN32)
	// Disable Win32 Console QuickEdit mode so clicking the console window never freezes stdout/game loop
	HANDLE h_in = GetStdHandle(STD_INPUT_HANDLE);
	if (h_in != INVALID_HANDLE_VALUE && h_in != nullptr) {
		DWORD mode = 0;
		if (GetConsoleMode(h_in, &mode)) {
			SetConsoleMode(h_in, (mode & ~ENABLE_QUICK_EDIT_MODE) | ENABLE_EXTENDED_FLAGS);
		}
	}
#endif
	auto& s = State();
	std::lock_guard<std::mutex> lock(s.mtx);
	s.start_time = std::chrono::steady_clock::now();
	s.min_level = min_level;
	s.file_path = file_path;
	if (s.file.is_open()) s.file.close();
	if (!file_path.empty()) {
		s.file.open(file_path, std::ios::out | std::ios::trunc);
		return s.file.is_open();
	}
	return true;
}

void Shutdown() {
	auto& s = State();
	std::lock_guard<std::mutex> lock(s.mtx);
	if (s.file.is_open()) {
		s.file.flush();
		s.file.close();
	}
}

void Flush() {
	auto& s = State();
	std::lock_guard<std::mutex> lock(s.mtx);
	if (s.file.is_open()) s.file.flush();
	std::cout.flush();
	std::cerr.flush();
}

void InstallCrashHandlers() {
	std::set_terminate(TerminateHandler);
#if defined(_WIN32)
	SetUnhandledExceptionFilter(Win32UnhandledExceptionFilter);
#else
	std::signal(SIGSEGV, PosixSignalHandler);
	std::signal(SIGABRT, PosixSignalHandler);
	std::signal(SIGFPE,  PosixSignalHandler);
	std::signal(SIGILL,  PosixSignalHandler);
#endif
}

void SetMinLevel(LogLevel level) {
	auto& s = State();
	std::lock_guard<std::mutex> lock(s.mtx);
	s.min_level = level;
}

const std::string& LogFilePath() {
	return State().file_path;
}

void Write(LogLevel level, const char* tag, const std::string& message) {
	auto& s = State();
	std::lock_guard<std::mutex> lock(s.mtx);
	if (static_cast<int>(level) < static_cast<int>(s.min_level)) return;

	const std::string line = FormatTimestamp(s.start_time) + " [" + LevelName(level) + "] [" +
		(tag ? tag : "APP") + "] " + message + "\n";

	if (level >= LogLevel::Warn) {
		std::cerr << line;
		std::cerr.flush();
	} else {
		std::cout << line;
	}

	if (s.file.is_open()) {
		s.file << line;
		s.file.flush();
	}

#if defined(_WIN32)
	OutputDebugStringA(line.c_str());
#endif
}

} // namespace log
} // namespace dg4

#endif // !__wasm__
