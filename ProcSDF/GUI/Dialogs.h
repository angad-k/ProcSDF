#pragma once

// The dialogs that belong to nothing in particular.
namespace Dialogs
{
	enum class Kind
	{
		NONE,
		EXAMPLES,
		EXPORT_PICTURE,
		SHORTCUTS,
		ABOUT
	};
	void open(Kind p_kind);
	// Call it once per frame, outside of all other windows and menus.
	void draw();
}
