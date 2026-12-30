#include "Common/gl.h"
#include <algorithm>
#include <GLFW/glfw3.h>
#include "Common/History.h"
#include "Common/Music.h"
#include "Common/os.h"
#include "Common/ProjectSaver.h"
#include "Common/Timeline.h"
#include "GUI/GUI.h"
#include "GUI/MeshDialog.h"
#include "GUI/VideoDialog.h"
#include "Rendering/MeshExporter.h"
#include "Rendering/Renderer.h"
#include "Rendering/ShaderGenerator.h"
#include "Scene/Scene.h"
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

#ifdef _WIN32
// This is just a one-liner I found online that increases the code's affinity to Nvidia's GPU and so, 
// doesn't run on the integrated card by default.
extern "C" {
	__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
}
#endif

static void updateShader()
{
	if (Scene::getSingleton()->takeChange() || ShaderGenerator::getSingleton()->isOutdated())
	{
		ShaderGenerator::getSingleton()->generate();
		Renderer::getSingleton()->setShader(ShaderGenerator::getSingleton()->getShader());
	}
}

static void drawFrame()
{
	static double s_lastFrame = glfwGetTime();
	const double l_now = glfwGetTime();
	// Videos have no sound, and with the beat their loop is still perfect.
	Music::update(VideoDialog::isOpen());
	if (Scene::getSingleton()->hasMotion())
	{
		// After a pause it carries on where it was, instead of jumping ahead.
		Timeline::advance(std::min(l_now - s_lastFrame, 0.1));
	}
	s_lastFrame = l_now;

	GUI* l_gui = GUI::getSingleton();
	l_gui->setupFrame();
	History::getSingleton()->update();
	updateShader();
	MeshExporter::getSingleton()->update();
	int l_width = l_gui->getRenderWidth(), l_height = l_gui->getRenderHeight();
	VideoDialog::changePictureSize(l_width, l_height);
	if (!MeshDialog::isWorking())
	{
		Renderer::getSingleton()->draw(l_width, l_height);
	}
	l_gui->renderFrame();
}

int main(int, char**)
{
	//GUI needs to be created before renderer since it also sets up OpenGL
	GUI::getSingleton();
	Renderer::getSingleton();
	if (OS::isSceneComing())
	{
		ProjectSaver::newProject();
	}
	else
	{
		History::getSingleton()->openStartScene();
		// The driver can work on it while the first frame loads the fonts.
		updateShader();
	}

#ifdef __EMSCRIPTEN__
	// The browser calls this for every frame, after main is done. Leaving a frame out keeps the last one on the
	// screen, so a page that nothing happens on doesn't use up the battery.
	emscripten_set_main_loop([]() {
		if (GUI::getSingleton()->needsFrame())
		{
			drawFrame();
		}
	}, 0, false);
#else
	while (!glfwWindowShouldClose(GUI::getSingleton()->getWindow()))
	{
		glfwPollEvents();
		drawFrame();
	}
	History::getSingleton()->autosave();
	delete GUI::getSingleton();
#endif
	return 0;
}
