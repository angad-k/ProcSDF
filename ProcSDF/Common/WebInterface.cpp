#ifdef __EMSCRIPTEN__
// The browser half of OS, and the functions that the page calls. The other side of all this is web/app.js.
#include <cstdlib>
#include <emscripten/emscripten.h>
#include <json/json.h>
#include "ImGUI/imgui_internal.h"
#include "Common/Examples.h"
#include "Common/History.h"
#include "Common/Music.h"
#include "Common/os.h"
#include "Common/ProjectSaver.h"
#include "Common/ShareLink.h"
#include "Common/Timeline.h"
#include "GUI/GUI.h"
#include "GUI/Inspector.h"
#include "GUI/ItemFinder.h"
#include "GUI/Theme.h"
#include "GUI/VideoDialog.h"
#include "Rendering/MeshExporter.h"
#include "Rendering/Renderer.h"
#include "Rendering/ShaderGenerator.h"
#include "Scene/Scene.h"
#include "Scene/Surprise.h"

EM_JS(void, askForFile, (const char* p_extension), {
	Module['askForFile'](UTF8ToString(p_extension));
});
EM_JS(void, downloadFile, (const char* p_name, const unsigned char* p_content, int p_size), {
	Module['downloadFile'](UTF8ToString(p_name), HEAPU8.slice(p_content, p_content + p_size));
});
EM_JS(void, showShareDialog, (const char* p_packedScene), {
	Module['showShareDialog'](UTF8ToString(p_packedScene));
});
EM_JS(void, openTab, (const char* p_address), {
	window.open(UTF8ToString(p_address), '_blank', 'noopener');
});
EM_JS(int, loadPicture, (const char* p_path), {
	const picture = Module['getPicture'](UTF8ToString(p_path));
	if (picture) {
		GLctx.texImage2D(GLctx.TEXTURE_2D, 0, GLctx.RGBA, GLctx.RGBA, GLctx.UNSIGNED_BYTE, picture);
		picture.close();
	}
	return picture ? 1 : 0;
});
EM_JS(void, hideLoadingScreen, (), {
	Module['hideLoadingScreen']();
});
EM_JS(void, storeText, (const char* p_name, const char* p_text), {
	Module['storeText'](UTF8ToString(p_name), UTF8ToString(p_text));
});
EM_JS(char*, loadText, (const char* p_name), {
	return stringToNewUTF8(Module['loadText'](UTF8ToString(p_name)));
});
EM_JS(int, hasLink, (), {
	return Module['hasLink']();
});
EM_JS(void, setWriting, (int p_isWriting, float p_x, float p_y, float p_height), {
	Module['setWriting'](p_isWriting !== 0, p_x, p_y, p_height);
});

static OS::FileCallback s_onOpened;

void OS::openFile(const std::string& p_extension, FileCallback p_onOpened)
{
	s_onOpened = p_onOpened;
	askForFile(p_extension.c_str());
}

bool OS::saveFile(const std::string& p_suggestedName, const std::string& p_extension, const std::vector<unsigned char>& p_content)
{
	downloadFile(withExtension(p_suggestedName, p_extension).c_str(), p_content.data(), (int)p_content.size());
	return true;
}

void OS::shareScene(const std::string& p_packedScene)
{
	showShareDialog(p_packedScene.c_str());
}

void OS::openLink(const std::string& p_address)
{
	openTab(p_address.c_str());
}

bool OS::loadPicture(const std::string& p_path)
{
	return ::loadPicture(p_path.c_str());
}

void OS::onReady()
{
	hideLoadingScreen();
	ImGui::GetIO().SetPlatformImeDataFn = [](ImGuiViewport*, ImGuiPlatformImeData* p_data) {
		setWriting(p_data->WantVisible, p_data->InputPos.x, p_data->InputPos.y, p_data->InputLineHeight);
	};
	History::getSingleton()->onReady();
}

void OS::remember(const std::string& p_name, const std::string& p_text)
{
	storeText(p_name.c_str(), p_text.c_str());
}

std::string OS::recall(const std::string& p_name)
{
	char* l_text = loadText(p_name.c_str());
	const std::string l_copy = l_text;
	std::free(l_text);
	return l_copy;
}

bool OS::isSceneComing()
{
	return hasLink();
}

static const char* toPage(const std::string& p_text)
{
	// The page copies it before it calls anything else.
	static std::string s_text;
	s_text = p_text;
	return s_text.c_str();
}

extern "C" {

// The file that openFile asked for.
EMSCRIPTEN_KEEPALIVE void procsdf_file_picked(const char* p_name, const char* p_content)
{
	GUI::getSingleton()->keepAwake();
	if (s_onOpened)
	{
		s_onOpened(p_name, p_content);
	}
}

// A file that someone dragged onto the page.
EMSCRIPTEN_KEEPALIVE void procsdf_file_dropped(const char* p_name, const char* p_content)
{
	GUI::getSingleton()->keepAwake();
	const std::string l_name = p_name;
	if (OS::withExtension(l_name, file_extension::GLSL) == l_name)
	{
		Inspector::openCode(l_name, p_content);
	}
	else
	{
		ProjectSaver::load(p_content);
	}
}

// Opens the scene in a link. Code that someone else wrote only runs when p_allowCode is set.
// Returns 0 when the link is broken, 1 when the scene is open and 2 when it needs p_allowCode.
EMSCRIPTEN_KEEPALIVE int procsdf_open_link(const char* p_packedScene, int p_allowCode)
{
	GUI::getSingleton()->keepAwake();
	const std::string l_scene = ShareLink::unpack(p_packedScene);
	if (l_scene.empty())
	{
		GUI::getSingleton()->notify("That link is broken. Maybe the end of it got lost.", true);
		return 0;
	}
	if (!p_allowCode && ProjectSaver::hasCustomCode(l_scene))
	{
		return 2;
	}
	return ProjectSaver::load(l_scene);
}

EMSCRIPTEN_KEEPALIVE const char* procsdf_pack()
{
	return toPage(ShareLink::pack(ProjectSaver::save(true)));
}

EMSCRIPTEN_KEEPALIVE const char* procsdf_save()
{
	return toPage(ProjectSaver::save());
}

// For when the page may be closed soon.
EMSCRIPTEN_KEEPALIVE void procsdf_autosave()
{
	History::getSingleton()->autosave();
}

// For when nothing came out of a link.
EMSCRIPTEN_KEEPALIVE void procsdf_open_start_scene()
{
	GUI::getSingleton()->keepAwake();
	History::getSingleton()->openStartScene();
}

EMSCRIPTEN_KEEPALIVE int procsdf_example_count()
{
	return (int)getExamples().size();
}

EMSCRIPTEN_KEEPALIVE const char* procsdf_example_name(int p_index)
{
	return getExamples().at(p_index).m_name;
}

EMSCRIPTEN_KEEPALIVE const char* procsdf_example_file(int p_index)
{
	return getExamples().at(p_index).m_file;
}

EMSCRIPTEN_KEEPALIVE int procsdf_open_example(int p_index)
{
	GUI::getSingleton()->keepAwake();
	return History::getSingleton()->openExample(p_index);
}

EMSCRIPTEN_KEEPALIVE void procsdf_surprise()
{
	GUI::getSingleton()->keepAwake();
	Surprise::makeScene();
}

// Phones only show the picture and have buttons and gestures of their own.
EMSCRIPTEN_KEEPALIVE void procsdf_set_scene_only(int p_isSceneOnly)
{
	GUI::getSingleton()->setSceneOnly(p_isSceneOnly);
	GUI::getSingleton()->keepAwake();
}

EMSCRIPTEN_KEEPALIVE void procsdf_set_playing(int p_isPlaying)
{
	Timeline::setPlaying(p_isPlaying);
	GUI::getSingleton()->keepAwake();
}

// For people who don't want things to move by themselves. They can still press play.
EMSCRIPTEN_KEEPALIVE void procsdf_set_animated(int p_isAnimated)
{
	theme::setAnimated(p_isAnimated);
	if (!p_isAnimated)
	{
		Timeline::setPlaying(false);
	}
	GUI::getSingleton()->keepAwake();
}

EMSCRIPTEN_KEEPALIVE void procsdf_move_camera(float p_orbitX, float p_orbitY, float p_panX, float p_panY, float p_zoom)
{
	Camera& l_camera = Scene::getSingleton()->m_camera;
	l_camera.orbit(p_orbitX, p_orbitY);
	l_camera.pan(p_panX, p_panY, Scene::getSingleton()->getSettingNumber("camera", "focal"));
	l_camera.zoom(p_zoom);
	GUI::getSingleton()->keepAwake();
}

// Something about the music didn't work.
EMSCRIPTEN_KEEPALIVE void procsdf_music_failed(const char* p_message)
{
	GUI::getSingleton()->notify(p_message, true);
	GUI::getSingleton()->keepAwake();
}

// For the tests. Formats and levels of detail are counted from 0, in the order of MeshSettings.
EMSCRIPTEN_KEEPALIVE void procsdf_export_mesh(int p_format, int p_detail, float p_size)
{
	MeshSettings l_settings;
	l_settings.m_format = (MeshSettings::Format)p_format;
	l_settings.m_detail = (MeshSettings::Detail)p_detail;
	l_settings.m_size = p_size;
	MeshExporter::getSingleton()->start(l_settings);
}

EMSCRIPTEN_KEEPALIVE void procsdf_cancel_mesh()
{
	MeshExporter::getSingleton()->cancel();
}

// What people wrote with more than one key for a letter, into the field that they are in.
EMSCRIPTEN_KEEPALIVE void procsdf_type(const char* p_text)
{
	ImGui::GetIO().AddInputCharactersUTF8(p_text);
	GUI::getSingleton()->keepAwake();
}

EMSCRIPTEN_KEEPALIVE void procsdf_wake_up()
{
	GUI::getSingleton()->keepAwake();
}

// Where something can be seen on the screen, for the tests. Needs a frame before the first answer.
EMSCRIPTEN_KEEPALIVE const char* procsdf_find(const char* p_label)
{
	GUI::getSingleton()->keepAwake();
	return toPage(ItemFinder::find(p_label));
}

EMSCRIPTEN_KEEPALIVE const char* procsdf_list_items()
{
	return toPage(ItemFinder::list());
}

// Real videos would take too long for the tests.
EMSCRIPTEN_KEEPALIVE void procsdf_make_tiny_videos()
{
	VideoDialog::makeTinyVideos();
}

EMSCRIPTEN_KEEPALIVE const char* procsdf_status()
{
	const Renderer* l_renderer = Renderer::getSingleton();
	const ShaderGenerator* l_generator = ShaderGenerator::getSingleton();
	const GUI* l_gui = GUI::getSingleton();
	Json::Value l_status;
	l_status["isBusy"] = l_renderer->isBusy();
	l_status["isCompiling"] = l_renderer->isCompiling();
	l_status["progress"] = l_renderer->getProgress();
	l_status["isMeshBusy"] = MeshExporter::getSingleton()->isBusy();
	l_status["meshProgress"] = MeshExporter::getSingleton()->getProgress();
	l_status["samples"] = l_renderer->getSampleCount();
	l_status["example"] = History::getSingleton()->getExample();
	l_status["moment"] =Timeline::getMoment();
	l_status["hasMotion"] = Scene::getSingleton()->hasMotion();
	l_status["isPlaying"] = Timeline::isPlaying();
	l_status["isMoving"] = Timeline::isPlaying() && Scene::getSingleton()->hasMotion();
	l_status["isMusicLive"] = Music::isLive();
	l_status["isMusicAudible"] = Music::isAudible();
	l_status["error"] = l_renderer->getShaderError();
	l_status["warning"] = l_generator->getWarning();
	l_status["notification"] = l_gui->getNotification();
	l_status["isNotificationError"] = l_gui->isNotificationError();
	// Clicks and keys that are still waiting for a frame.
	l_status["inputs"] = ImGui::GetCurrentContext()->InputEventsQueue.Size;
	return toPage(Json::writeString(Json::StreamWriterBuilder(), l_status));
}

}
#endif
