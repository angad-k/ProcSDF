#pragma once
#include <functional>
#include <string>
#include <vector>

namespace file_extension {
	const std::string PNG = ".png";
	const std::string PROCSDF = ".procsdf";
	const std::string GLSL = ".glsl";
	const std::string STL = ".stl";
	const std::string GLB = ".glb";
}

// Everything the Windows app and the browser do differently goes through here.
// Windows is implemented in os.cpp, the browser in WebInterface.cpp.
class OS {
public:
	typedef std::function<void(const std::string& p_fileName, const std::string& p_fileContent)> FileCallback;

	// Asks the user for a file and hands its content to the callback. On Windows that happens
	// before this returns. In the browser it happens later, or never if they cancel.
	static void openFile(const std::string& p_extension, FileCallback p_onOpened);

	// Asks where to save on Windows. In the browser the file is downloaded.
	static bool saveFile(const std::string& p_suggestedName, const std::string& p_extension, const std::vector<unsigned char>& p_content);
	static bool saveFile(const std::string& p_suggestedName, const std::string& p_extension, const std::string& p_content);

	// Hands a packed scene (see ShareLink) to the user as a link.
	static void shareScene(const std::string& p_packedScene);

	// Opens a page in a new tab, or in the browser that people normally use.
	static void openLink(const std::string& p_address);

	// Puts a picture of the site into the texture that is bound, for instance examples/blobs.jpg. Until it has arrived this
	// returns false, so ask again in the next frame. The pictures aren't part of the Windows app.
	static bool loadPicture(const std::string& p_path);

	// Called once, when there is a first picture or an error to show.
	static void onReady();

	// Keeps a text for the next time that someone opens the app, if there is a place for it.
	static void remember(const std::string& p_name, const std::string& p_text);
	// Empty when nothing is kept under this name.
	static std::string recall(const std::string& p_name);

	// Whether the page is about to open a scene from a link.
	static bool isSceneComing();

	static std::string getFileName(const std::string& p_filePath);
	static std::string withExtension(const std::string& p_filePath, const std::string& p_extension);
};
