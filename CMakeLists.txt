# Builds the browser version with Emscripten:
#   emcmake cmake -B build-web -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-web
# That makes build-web/site, which is what gets deployed. "node web/serve.mjs build-web/site" shows it locally.
#
# Without emcmake it builds the desktop version. ProcSDF.sln does that too.
cmake_minimum_required(VERSION 3.20)
project(ProcSDF C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(ProcSDF
	ProcSDF/Main.cpp
	ProcSDF/Common/Clipboard.cpp
	ProcSDF/Common/custom.cpp
	ProcSDF/Common/DemoBeat.cpp
	ProcSDF/Common/Examples.cpp
	ProcSDF/Common/History.cpp
	ProcSDF/Common/MotionMaker.cpp
	ProcSDF/Common/Music.cpp
	ProcSDF/Common/OldProjects.cpp
	ProcSDF/Common/os.cpp
	ProcSDF/Common/parameter.cpp
	ProcSDF/Common/ProjectSaver.cpp
	ProcSDF/Common/ShareLink.cpp
	ProcSDF/Common/Timeline.cpp
	ProcSDF/Common/VideoFile.cpp
	ProcSDF/Common/WebInterface.cpp
	ProcSDF/Common/WindowsInterface.cpp
	ProcSDF/GUI/AddMenu.cpp
	ProcSDF/GUI/CodeEditor.cpp
	ProcSDF/GUI/CodeField.cpp
	ProcSDF/GUI/ColorPicker.cpp
	ProcSDF/GUI/Dialogs.cpp
	ProcSDF/GUI/Field.cpp
	ProcSDF/GUI/Fonts.cpp
	ProcSDF/GUI/GUI.cpp
	ProcSDF/GUI/Handles.cpp
	ProcSDF/GUI/Inspector.cpp
	ProcSDF/GUI/ItemFinder.cpp
	ProcSDF/GUI/MeshDialog.cpp
	ProcSDF/GUI/MotionCard.cpp
	ProcSDF/GUI/NodeActions.cpp
	ProcSDF/GUI/NodeEditor.cpp
	ProcSDF/GUI/NodePainter.cpp
	ProcSDF/GUI/ParameterEditor.cpp
	ProcSDF/GUI/PictureView.cpp
	ProcSDF/GUI/PlayBar.cpp
	ProcSDF/GUI/Theme.cpp
	ProcSDF/GUI/TopBar.cpp
	ProcSDF/GUI/Tour.cpp
	ProcSDF/GUI/VideoDialog.cpp
	ProcSDF/Rendering/Camera.cpp
	ProcSDF/Rendering/Lamp.cpp
	ProcSDF/Rendering/MeshExporter.cpp
	ProcSDF/Rendering/Renderer.cpp
	ProcSDF/Rendering/ShaderGenerator.cpp
	ProcSDF/Rendering/TextAtlas.cpp
	ProcSDF/Scene/Extent.cpp
	ProcSDF/Scene/Material.cpp
	ProcSDF/Scene/Node.cpp
	ProcSDF/Scene/NodeType.cpp
	ProcSDF/Scene/Placement.cpp
	ProcSDF/Scene/Scene.cpp
	ProcSDF/Scene/Settings.cpp
	ProcSDF/Scene/Surprise.cpp
	ProcSDF/Vendor/dist/jsoncpp.cpp
	ProcSDF/Vendor/Include/ImGUI/imgui.cpp
	ProcSDF/Vendor/Include/ImGUI/imgui_draw.cpp
	ProcSDF/Vendor/Include/ImGUI/imgui_impl_glfw.cpp
	ProcSDF/Vendor/Include/ImGUI/imgui_impl_opengl3.cpp
	ProcSDF/Vendor/Include/ImGUI/imgui_tables.cpp
	ProcSDF/Vendor/Include/ImGUI/imgui_widgets.cpp
	ProcSDF/Vendor/Include/LodePNG/lodepng.cpp
)
target_include_directories(ProcSDF PRIVATE ProcSDF)
target_include_directories(ProcSDF SYSTEM PRIVATE ProcSDF/Vendor/Include)
if(NOT MSVC)
	target_compile_options(ProcSDF PRIVATE -Wall -ffile-prefix-map=${PROJECT_SOURCE_DIR}/=)
	get_target_property(SOURCES ProcSDF SOURCES)
	list(FILTER SOURCES INCLUDE REGEX Vendor)
	set_source_files_properties(${SOURCES} PROPERTIES COMPILE_OPTIONS -w)
endif()

if(EMSCRIPTEN)
	set(WEB_FLAGS -fwasm-exceptions --use-port=contrib.glfw3:disableJoystick=true:disableMultiWindow=true:optimizationLevel=z)
	target_compile_options(ProcSDF PRIVATE ${WEB_FLAGS} $<$<CONFIG:Release>:-Oz>)
	target_compile_definitions(ProcSDF PRIVATE IMGUI_IMPL_OPENGL_ES3 GLFW_INCLUDE_NONE)
	target_link_options(ProcSDF PRIVATE ${WEB_FLAGS}
		-sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
		-sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB
		-sENVIRONMENT=web -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createProcSDF
		-sEXPORTED_FUNCTIONS=_main,_free -sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToNewUTF8
		$<$<CONFIG:Release>:-Oz> $<$<CONFIG:Release>:--closure=1> $<$<CONFIG:Debug>:-sASSERTIONS=1>
	)
	set_target_properties(ProcSDF PROPERTIES OUTPUT_NAME procsdf SUFFIX .js)

	find_program(NODE_EXECUTABLE node REQUIRED NO_CMAKE_FIND_ROOT_PATH)
	file(GLOB WEB_FILES LIST_DIRECTORIES false CONFIGURE_DEPENDS
		${PROJECT_SOURCE_DIR}/web/* ${PROJECT_SOURCE_DIR}/web/examples/* ${PROJECT_SOURCE_DIR}/web/fonts/*)
	add_custom_command(
		OUTPUT ${PROJECT_BINARY_DIR}/site/index.html
		COMMAND ${NODE_EXECUTABLE} ${PROJECT_SOURCE_DIR}/web/build-site.mjs $<TARGET_FILE_DIR:ProcSDF> ${PROJECT_BINARY_DIR}/site
		DEPENDS ProcSDF ${WEB_FILES} ${PROJECT_SOURCE_DIR}/wrangler.jsonc
	)
	add_custom_target(site ALL DEPENDS ${PROJECT_BINARY_DIR}/site/index.html)
else()
	target_sources(ProcSDF PRIVATE ProcSDF/glad.c)
	target_include_directories(ProcSDF PRIVATE ProcSDF/Vendor/Desktop)
	if(MSVC)
		target_link_libraries(ProcSDF PRIVATE ${PROJECT_SOURCE_DIR}/ProcSDF/Vendor/Libs/glfw3.lib opengl32 comdlg32 ole32 shell32)
		# The library was built with the release version of the C runtime.
		set_target_properties(ProcSDF PROPERTIES MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
	else()
		find_package(glfw3 3.3 REQUIRED)
		target_link_libraries(ProcSDF PRIVATE glfw)
		if(WIN32)
			target_link_libraries(ProcSDF PRIVATE opengl32 comdlg32 ole32 shell32 uuid)
		endif()
	endif()
endif()
