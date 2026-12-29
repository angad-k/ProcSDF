#pragma once
#include<string>
#include<iostream>

// The console of a browser has its own colors.
#ifdef __EMSCRIPTEN__
#define YELLOW_ANSI ""
#define WHITE_ANSI ""
#define RED_ANSI ""
#else
#define YELLOW_ANSI "\033[93m"
#define WHITE_ANSI "\033[0m"
#define RED_ANSI "\033[91m"
#endif

namespace logger
{
	inline void log(const std::string& p_message)
	{
		std::cout << p_message << std::endl;
	}
	inline void logWarning(const std::string& p_message)
	{
		std::cerr << YELLOW_ANSI << "WARNING: " << p_message << WHITE_ANSI << std::endl;
	}
	inline void logError(const std::string& p_message)
	{
		std::cerr << RED_ANSI << "ERROR: " << p_message << WHITE_ANSI << std::endl;
	}
}

/// Following macros were picked up from the below repository and modified according to requirements
/// https://github.com/sdslabs/Rootex
#define PRINT(m_Msg)                                      \
	{                                                     \
		std::string msg = std::string(__FUNCTION__) + ": " + m_Msg; \
		::logger::log(msg);                                 \
	}

#define WARN(m_Msg)                                                                                                 \
	{                                                                                                               \
		std::string msg = std::string(__FILE__) + ":" + std::to_string(__LINE__) + ":" + std::string(__FUNCTION__) + ": " + m_Msg; \
		::logger::logWarning(msg);                                                                                    \
	}

#define ERR(m_Msg)                                                                                                  \
	{                                                                                                               \
		std::string msg = std::string(__FILE__) + ":" + std::to_string(__LINE__) + ":" + std::string(__FUNCTION__) + ": " + m_Msg; \
		::logger::logError(msg);                                                                                      \
	}
