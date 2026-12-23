#pragma once

#include <sstream>
#include <string>

namespace dg4 {

enum class LogLevel : int {
	Debug = 0,
	Info = 1,
	Warn = 2,
	Error = 3,
	Fatal = 4,
};

namespace log {

// Opens the persistent log file (truncating previous run) and enables console + VS OutputDebugString logging.
bool Init(const std::string& file_path, LogLevel min_level = LogLevel::Debug);
void Shutdown();
void Flush();

// Installs std::set_terminate + OS crash handlers (SEH on Windows, signals on Linux) to flush logs on crash.
void InstallCrashHandlers();

void SetMinLevel(LogLevel level);
const std::string& LogFilePath();

void Write(LogLevel level, const char* tag, const std::string& message);

template <typename... Args>
inline void WriteF(LogLevel level, const char* tag, Args&&... args) {
	std::ostringstream oss;
	(oss << ... << args);
	Write(level, tag, oss.str());
}

} // namespace log

#define DG4_LOG_DEBUG(tag, ...) ::dg4::log::WriteF(::dg4::LogLevel::Debug, tag, __VA_ARGS__)
#define DG4_LOG_INFO(tag, ...)  ::dg4::log::WriteF(::dg4::LogLevel::Info,  tag, __VA_ARGS__)
#define DG4_LOG_WARN(tag, ...)  ::dg4::log::WriteF(::dg4::LogLevel::Warn,  tag, __VA_ARGS__)
#define DG4_LOG_ERROR(tag, ...) ::dg4::log::WriteF(::dg4::LogLevel::Error, tag, __VA_ARGS__)
#define DG4_LOG_FATAL(tag, ...) ::dg4::log::WriteF(::dg4::LogLevel::Fatal, tag, __VA_ARGS__)

} // namespace dg4
