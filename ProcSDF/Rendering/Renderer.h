#pragma once
#include <functional>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>
#include "Common/gl.h"
#include "Rendering/ShaderGenerator.h"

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

// Draws the scene. While something moves that is a simpler picture without any noise. As soon as nothing does, it follows
// light through the scene, one sample per pixel at a time, and the average of those takes over bit by bit.
class Renderer
{
	// It compiles shaders of its own.
	friend class MeshExporter;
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
		int m_size = 0;
		float m_values[9] = {};
	};

	// A shader that is ready to draw with.
	struct Program
	{
		std::string m_shader;
		GLuint m_ID = 0;
		// Otherwise it can only draw the preview, and the complete one is on its way.
		bool m_isComplete = true;
		// What its uniforms are set to.
		std::unordered_map<std::string, KnownUniform> m_uniforms;
	};
	// How many pixels of something the GPU can draw per frame.
	struct Budget
	{
		double m_pixels = 100000.0;
	};

	GLuint m_VAO = 0;
	GLuint m_displayProgram = 0;
	// The one that draws, and then the ones before it. Whoever undoes a change needs one of those again.
	std::list<Program> m_programs;

	// The one that was asked for last, whether it compiled or not.
	std::string m_shader;

	// The shader that the driver is still working on.
	GLuint m_nextProgram = 0;
	bool m_isNextComplete = true;
	// Whether the program that draws is the preview of the next one.
	bool m_isCompleting = false;
	int m_framesCompiling = 0;
	// Ones that it still works on although nobody needs them. Deleting them earlier would make us wait for it.
	std::vector<GLuint> m_abandonedPrograms;
	bool m_canPollCompilation = false;
	std::string m_shaderError;
	ShaderProblem m_shaderProblem;
	// Set while the picture belongs to a scene that is no longer open.
	bool m_isOutdated = true;
	bool m_isReady = false;

	// The picture without noise, and another one to draw the next version of it.
	Target m_preview;
	Target m_nextPreview;
	// Averages of the samples so far, in the most precise format that the GPU can blend.
	Target m_average;
	// What goes on the screen.
	Target m_display;
	// A single pixel, for finding out what is somewhere.
	Target m_picked;
	GLenum m_averageFormat = GL_RGBA8;
	GLenum m_averageType = GL_UNSIGNED_BYTE;
	int m_averageLimit = 8;
	int m_width = 0;
	int m_height = 0;

	// The preview only has this part of the width and height if the GPU can't do more while something moves.
	float m_scale = 1.0f;
	int m_sample = 0;
	// How much of the next sample or of a sharper preview is there.
	int m_row = 0;
	bool m_mustRestart = true;
	double m_lastChange = 0.0;

	Budget m_previewBudget;
	Budget m_sampleBudget;
	// What the last frame had to do, if anything.
	Budget* m_usedBudget = nullptr;
	double m_lastFrame = 0.0;
	double m_idleFrameTime = 1.0 / 60.0;
	int m_framesToWait = 0;
	// How many frames in a row took several times too long.
	int m_slowFrames = 0;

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
	void startCompiling(bool p_isComplete);
	void finishCompiling();
	void addProgram();
	void uploadUniforms();
	void setUniform(const std::string& p_name, const float* p_values, int p_size);
	static void sendUniform(const KnownUniform& p_uniform);
	void allocate(const Target& p_target, int p_width, int p_height, GLenum p_internalFormat, GLenum p_type, GLint p_filter);
	void resize(int p_width, int p_height);
	void drawRows(const Target& p_target, float p_scale, int p_rows);
	void drawPreview();
	void sharpenPreview();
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

	// Whether there was a first picture already, or a message about why there is none.
	bool isReady() const
	{
		return m_isReady;
	}
	// Not while there is a preview of the scene already.
	bool isCompiling() const
	{
		return m_nextProgram != 0 && !m_isCompleting;
	}
	// Empty when the last shader compiled.
	const std::string& getShaderError() const
	{
		return m_shaderError;
	}
	// Says more about the error, while there is one.
	const ShaderProblem& getShaderProblem() const
	{
		return m_shaderProblem;
	}
	// How much of the picture is there, from 0 to 1.
	float getProgress() const;
	int getSampleCount() const
	{
		return m_sample;
	}
	// Whether the picture changes when draw is called again.
	bool isBusy() const;

	// The ID of the node whose object can be seen at a place in the picture, from 0 to 1 and from the top left corner.
	// -1 for the ground and the sky, and while the picture isn't of the current scene.
	int findObject(float p_x, float p_y);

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
