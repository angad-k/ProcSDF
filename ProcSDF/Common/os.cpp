#include "Common/os.h"

std::string OS::getFileName(const std::string& p_filePath)
{
	return p_filePath.substr(p_filePath.find_last_of("/\\") + 1);
}

std::string OS::withExtension(const std::string& p_filePath, const std::string& p_extension)
{
	const bool l_hasExtension = p_filePath.length() >= p_extension.length() &&
		p_filePath.compare(p_filePath.length() - p_extension.length(), p_extension.length(), p_extension) == 0;
	return l_hasExtension ? p_filePath : p_filePath + p_extension;
}

bool OS::saveFile(const std::string& p_suggestedName, const std::string& p_extension, const std::string& p_content)
{
	return saveFile(p_suggestedName, p_extension, std::vector<unsigned char>(p_content.begin(), p_content.end()));
}

#ifndef __EMSCRIPTEN__
#include <fstream>
#include <iterator>
#include "Common/WindowsInterface.h"
#include "Common/logger.h"
#include "GUI/GUI.h"

void OS::openFile(const std::string& p_extension, FileCallback p_onOpened)
{
	const std::pair<bool, std::string> l_picked = WindowsInterface::openFile();
	if (!l_picked.first)
	{
		return;
	}

	std::ifstream l_file(l_picked.second, std::ios::binary);
	if (!l_file)
	{
		GUI::getSingleton()->notify("That file couldn't be opened.", true);
		return;
	}
	p_onOpened(getFileName(l_picked.second),
		std::string((std::istreambuf_iterator<char>(l_file)), std::istreambuf_iterator<char>()));
}

bool OS::saveFile(const std::string& p_suggestedName, const std::string& p_extension, const std::vector<unsigned char>& p_content)
{
	const std::pair<bool, std::string> l_picked = WindowsInterface::saveFile(p_suggestedName, p_extension);
	if (!l_picked.first)
	{
		return false;
	}

	std::ofstream l_file(withExtension(l_picked.second, p_extension), std::ios::binary | std::ios::trunc);
	l_file.write((const char*)p_content.data(), p_content.size());
	l_file.close();
	if (!l_file)
	{
		GUI::getSingleton()->notify("The file couldn't be saved there.", true);
		return false;
	}
	return true;
}

void OS::shareScene(const std::string& p_packedScene)
{
	ImGui::SetClipboardText(("https://sdf.angadkambli.com/#s=" + p_packedScene).c_str());
	GUI::getSingleton()->notify("Link copied. It opens this scene in a browser.");
}

void OS::openLink(const std::string& p_address)
{
	WindowsInterface::openLink(p_address);
}

void OS::onReady() {}
#endif
