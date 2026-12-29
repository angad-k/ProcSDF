#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "Common/gl.h"
#include "Rendering/Camera.h"

// What a project remembers about how its scene is drawn.
struct RenderSettings
{
	Camera m_camera;
	float m_horizonTopColor[3] = { 1.0f, 1.0f, 1.0f };
	float m_horizonBottomColor[3] = { 0.5f, 0.7f, 1.0f };

	// In the order of VALUE_LABELS.
	enum { MAX_DEPTH, SAMPLES, STEPS, MAX_TRACE_DISTANCE, VALUE_COUNT };
	int m_values[VALUE_COUNT] = { 16, 200, 16, 1000 };
	static const char* const VALUE_LABELS[VALUE_COUNT];
	static const int VALUE_LIMITS[VALUE_COUNT];

	// In the order of DEBUG_LABELS. The first one switches the others on and doesn't have a color.
	enum { DEBUG_COUNT = 4 };
	bool m_debugValues[DEBUG_COUNT] = { false, false, false, false };
	float m_debugColors[DEBUG_COUNT - 1][3] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
	static const char* const DEBUG_LABELS[DEBUG_COUNT];
};

// Draws the scene one sample per pixel at a time and averages them, so that the picture appears at once and
// then gets smoother until it has all its samples.
class Renderer
{
private:
	static Renderer* s_renderer;

	// A texture that can be drawn to.
	struct Target
	{
		GLuint m_texture = 0;
		GLuint m_framebuffer = 0;
	};
	struct KnownUniform
	{
		GLint m_location = -1;
		float m_values[9] = {};
	};

	GLuint m_VAO = 0;
	GLuint m_program = 0;
	GLuint m_displayProgram = 0;
	std::unordered_map<std::string, KnownUniform> m_uniforms;

	// The shader that the driver is still working on.
	GLuint m_nextProgram = 0;
	int m_framesCompiling = 0;
	// Ones that it still works on although nobody needs them. Deleting them earlier would make us wait for it.
	std::vector<GLuint> m_abandonedPrograms;
	bool m_canPollCompilation = false;
	std::string m_shaderError;
	// Set while the picture belongs to a project that is no longer open.
	bool m_isOutdated = true;
	bool m_isReady = false;

	// Averages of the samples so far, in the most precise format that the GPU can blend, and what is shown of them.
	Target m_average;
	Target m_display;
	GLenum m_averageFormat = GL_RGBA8;
	GLenum m_averageType = GL_UNSIGNED_BYTE;
	int m_averageLimit = 8;
	int m_width = 0;
	int m_height = 0;

	// While something moves, only this part of the width and height is drawn if the GPU can't do more.
	float m_scale = 1.0f;
	int m_sample = 0;
	int m_row = 0;
	bool m_mustRestart = true;
	double m_lastChange = 0.0;

	// Pixels to draw per frame.
	double m_budget = 0.0;
	bool m_usedBudget = false;
	double m_lastFrame = 0.0;
	double m_idleFrameTime = 1.0 / 60.0;
	int m_framesToWait = 0;

	bool m_isExporting = false;
	int m_exportWidth = 0;
	int m_exportHeight = 0;

	static bool hasExtension(const std::string& p_name);
	static GLuint createProgram(const std::string& p_vertexSource, const std::string& p_fragmentSource);
	static std::string getProgramLog(GLuint p_program);
	static void deleteShaders(GLuint p_program);
	bool isCompiled(GLuint p_program) const;

	void updateBudget(double p_now);
	void startCompiling();
	void finishCompiling();
	void uploadUniforms();
	void setUniform(const std::string& p_name, const float* p_values, int p_size);
	void setUniformInt(const std::string& p_name, int p_value);
	void resize(int p_width, int p_height);
	void drawSamples(int p_target);
	void updateDisplay();
	void reportReady();
	void clearDisplay();
	void finishExport();
	int getTargetSamples() const;

	Renderer();
public:
	RenderSettings m_settings;
	bool m_renderContinuously = true;

	static Renderer* getSingleton() {
		if (!s_renderer)
		{
			s_renderer = new Renderer();
		}
		return s_renderer;
	}

	// Draws as much of the picture as fits in one frame.
	void draw(int p_width, int p_height);
	GLuint getRenderTexture() const
	{
		return m_display.m_texture;
	}

	// Stops showing the current picture, because it belongs to another project than the settings.
	void startNewScene(const RenderSettings& p_settings);

	bool isCompiling() const
	{
		return m_nextProgram != 0;
	}
	// Empty when the last shader compiled.
	const std::string& getShaderError() const
	{
		return m_shaderError;
	}
	// How much of the picture is there, from 0 to 1.
	float getProgress() const;
	int getSampleCount() const
	{
		return m_sample;
	}
	// Whether the picture changes when draw is called again.
	bool isBusy() const;

	void startExport(int p_width, int p_height);
	bool isExporting() const
	{
		return m_isExporting;
	}

	// The size of the picture that is being drawn.
	int getWidth() const
	{
		return m_width;
	}
	int getHeight() const
	{
		return m_height;
	}
};
