#pragma once
#include <Windows.h>
#include <filesystem>
#include <string>
#include <utility>
#include <shobjidl.h>
#include <commdlg.h>
#include <shellapi.h>

class WindowsInterface {
public:
    static std::pair<bool, std::string> openFile();
    // Where the app can keep things between two runs.
    static std::filesystem::path getDataFolder();
    static void openLink(const std::string& p_address);
    static std::pair<bool, std::string> saveFile(const std::string& p_suggestedName, const std::string& p_extension);
};
