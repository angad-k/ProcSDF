#include "Common/gl.h"
#include <GLFW/glfw3.h>
#include "Common/ProjectSaver.h"
#include "GUI/GUI.h"
#include "GUI/Inspector.h"
#include "GUI/NodeEditor.h"
#include "GUI/NodeGraph.h"
#include "Rendering/Renderer.h"
#include "Rendering/ShaderGenerator.h"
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

Renderer* Renderer::s_renderer = 0;
GUI* GUI::s_gui = 0;
Inspector* Inspector::s_inspector = 0;
NodeEditor* NodeEditor::s_nodeEditor = 0;
ShaderGenerator* ShaderGenerator::s_shaderGenerator = 0;
NodeGraph* NodeGraph::s_nodeGraph = 0;

static void drawFrame()
{
	GUI* l_gui = GUI::getSingleton();
	l_gui->setupFrame();
	Renderer::getSingleton()->draw(l_gui->getRenderWidth(), l_gui->getRenderHeight());
	l_gui->renderFrame();
}

int main(int, char**)
{
	//GUI needs to be created before renderer since it also sets up OpenGL
	GUI::getSingleton();
	Renderer::getSingleton();
	ProjectSaver::newProject();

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
	delete GUI::getSingleton();
#endif
	return 0;
}
