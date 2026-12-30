#pragma once
#include <Windows.h>
#include <string>
#include <utility>
#include <shobjidl.h>
#include <commdlg.h>
#include <shellapi.h>

class WindowsInterface {
public:
    static std::pair<bool, std::string> openFile();
    static std::pair<bool, std::string> saveFile(const std::string& p_suggestedName, const std::string& p_extension);
    static void openLink(const std::string& p_address);
};
