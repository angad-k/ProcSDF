#pragma once
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
#include "Common/gl.h"

// Something that gets drawn at a size of its own: a picture, or the frames of a video.
struct Export
{
	int m_width = 0;
	int m_height = 0;
	// For every frame. 0 is as many as the scene asks for.
	int m_samples = 0;
	// Which moments of the loop to draw, one for every frame.
	std::vector<float> m_moments;
	// Gets the pixels of a frame as red, green, blue and alpha, starting at the top left.
	std::function<void(int p_frame, const std::vector<unsigned char>& p_pixels)> m_onFrame;
	// Whether whoever gets the frames is ready for the next one. Empty when it always is.
	std::function<bool()> m_isReady;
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

	// The one that was asked for last, whether it compiled or not.
	std::string m_shader;

	// The shader that the driver is still working on.
	GLuint m_nextProgram = 0;
	int m_framesCompiling = 0;
	// Ones that it still works on although nobody needs them. Deleting them earlier would make us wait for it.
	std::vector<GLuint> m_abandonedPrograms;
	bool m_canPollCompilation = false;
	std::string m_shaderError;
	// Set while the picture belongs to a scene that is no longer open.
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
	Export m_export;
	size_t m_exportFrame = 0;
	// Changes have to wait until the next frame, or a frame would never be finished.
	bool m_mustUploadFrame = false;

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
	void resize(int p_width, int p_height);
	void drawSamples(int p_target);
	void updateDisplay();
	void reportReady();
	void clearDisplay();
	void finishExportFrame();
	int getTargetSamples() const;

	Renderer();
public:
	bool m_renderContinuously = true;

	static Renderer* getSingleton() {
		if (!s_renderer)
		{
			s_renderer = new Renderer();
		}
		return s_renderer;
	}

	// Compiles a fragment shader and then draws with it. Does nothing when it is the same one as before.
	void setShader(const std::string& p_shader);
	// Draws as much of the picture as fits in one frame.
	void draw(int p_width, int p_height);
	GLuint getRenderTexture() const
	{
		return m_display.m_texture;
	}

	// Stops showing the current picture, because it belongs to a scene that is no longer open.
	void startNewScene();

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

	// False when the GPU can't draw at this size. The picture on the screen shows what is being exported.
	bool startExport(const Export& p_export);
	// Saves a picture of this moment as a PNG.
	void exportPicture(int p_width, int p_height);
	void cancelExport();
	bool isExporting() const
	{
		return m_isExporting;
	}
	// How many of the frames are there, from 0 to 1.
	float getExportProgress() const;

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
