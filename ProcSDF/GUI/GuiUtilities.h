#pragma once
#include <string>
#include "ImGUI/imgui.h"

namespace GUI_Utilities {
	inline void horizontalSeperator(unsigned int p_width)
	{
		// since we are using underscore, we move the cursor a 
		// little up so that the distance doesn't seem weird.
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 10);
		ImGui::TextUnformatted(std::string(p_width, '_').c_str());
	}

	inline void appendToSameLineIfApplicable(float p_spaceNeeded)
	{
		ImGui::SameLine();
		if (ImGui::GetContentRegionAvail().x <= p_spaceNeeded)
		{
			ImGui::NewLine();
		}
	}
	// source : https://stackoverflow.com/a/3943023/20832970
	inline bool isWhiteContrasting(const float* color)
	{
		return !((color[0] * 0.299 * 255 + color[1] * 0.587 * 255 + color[2] * 0.114 * 255) > 186);
	}
}
