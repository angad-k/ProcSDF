#include "Rendering/Renderer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <GLFW/glfw3.h>
#include <LodePNG/lodepng.h>
#include "Common/logger.h"
#include "Common/os.h"
#include "Common/Timeline.h"
#include "GUI/GUI.h"
#include "Rendering/Lamp.h"
#include "Rendering/ShaderGenerator.h"
#include "Rendering/TextAtlas.h"
#include "Scene/Extent.h"
#include "Scene/Scene.h"

#ifndef GL_COMPLETION_STATUS_KHR
#define GL_COMPLETION_STATUS_KHR 0x91B1
#endif

static const std::string VERTEX_SHADER = GLSL_VERSION +
#include "Rendering/Shaders/vertex.vs"
"";

static const std::string DISPLAY_SHADER = GLSL_VERSION +
#include "Rendering/Shaders/colors.fs"
#include "Rendering/Shaders/display.fs"
"";

Renderer* Renderer::s_renderer = nullptr;

// How long nothing has to change before the picture gets its full resolution.
static const double SETTLE_TIME = 0.15;
// How long a frame may take. Below this scale a sharper picture is worth more than a smoother one.
static const double FRAME_TIME = 1.0 / 55.0;
static const double SLOW_FRAME_TIME = 1.0 / 32.0;
static const float COARSE_SCALE = 0.45f;
static const double MINIMUM_BUDGET = 1500.0;
static const double STARTING_BUDGET = 100000.0;
// How many shaders to keep.
static const size_t PROGRAM_LIMIT = 12;
// After this many samples nothing is left of the preview.
static const float FADE_SAMPLES = 64.0f;

Renderer::Renderer()
{
	const float l_vertices[] = {
	 1.5f,  1.5f, 1.0f,
	 1.5f, -1.5f, 1.0f,
	-1.5f, -1.5f, 1.0f,
	-1.5f,  1.5f, 1.0f
	};
	const unsigned int l_indices[] = {
		0, 1, 3,
		1, 2, 3
	};

	GLuint l_VBO, l_EBO;
	glGenBuffers(1, &l_VBO);
	glGenBuffers(1, &l_EBO);
	glGenVertexArrays(1, &m_VAO);

	glBindVertexArray(m_VAO);
	glBindBuffer(GL_ARRAY_BUFFER, l_VBO);
	glBufferData(GL_ARRAY_BUFFER, sizeof(l_vertices), l_vertices, GL_STATIC_DRAW);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, l_EBO);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(l_indices), l_indices, GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
	glEnableVertexAttribArray(0);
	glBindVertexArray(0);

	m_canPollCompilation = hasExtension("KHR_parallel_shader_compile") || hasExtension("ARB_parallel_shader_compile");

	// An average loses its small changes in the less precise formats, so they can't take as many samples.
#ifdef __EMSCRIPTEN__
	const bool l_canDrawFloats = hasExtension("EXT_color_buffer_float");
	const bool l_canBlendFloats = l_canDrawFloats && hasExtension("EXT_float_blend");
#else
	const bool l_canDrawFloats = true, l_canBlendFloats = true;
#endif
	if (l_canBlendFloats)
	{
		m_averageFormat = GL_RGBA32F;
		m_averageType = GL_FLOAT;
		m_averageLimit = 100000;
	}
	else if (l_canDrawFloats || hasExtension("EXT_color_buffer_half_float"))
	{
		m_averageFormat = GL_RGBA16F;
		m_averageType = GL_HALF_FLOAT;
		m_averageLimit = 200;
	}

	for (Target* l_target : { &m_preview, &m_nextPreview, &m_average, &m_display, &m_picked })
	{
		glGenTextures(1, &l_target->m_texture);
		glGenFramebuffers(1, &l_target->m_framebuffer);
	}
	allocate(m_picked, 1, 1, GL_RGBA8, GL_UNSIGNED_BYTE, GL_NEAREST);

	m_displayProgram = createProgram(VERTEX_SHADER, DISPLAY_SHADER);
}

bool Renderer::hasExtension(const std::string& p_name)
{
	GLint l_count = 0;
	glGetIntegerv(GL_NUM_EXTENSIONS, &l_count);
	for (GLint i = 0; i < l_count; i++)
	{
		// Browsers leave out the GL_ that drivers put in front.
		const std::string l_name = (const char*)glGetStringi(GL_EXTENSIONS, i);
		if (l_name == p_name || l_name == "GL_" + p_name)
		{
			return true;
		}
	}
	return false;
}

// Asking whether it worked makes the driver finish first, so that is left to the caller.
GLuint Renderer::createProgram(const std::string& p_vertexSource, const std::string& p_fragmentSource)
{
	const GLuint l_program = glCreateProgram();
	const std::pair<GLenum, const std::string*> l_sources[] = { { GL_VERTEX_SHADER, &p_vertexSource }, { GL_FRAGMENT_SHADER, &p_fragmentSource } };
	for (const auto& l_source : l_sources)
	{
		const GLuint l_shader = glCreateShader(l_source.first);
		const char* l_text = l_source.second->c_str();
		glShaderSource(l_shader, 1, &l_text, nullptr);
		glCompileShader(l_shader);
		glAttachShader(l_program, l_shader);
	}
	glLinkProgram(l_program);
	return l_program;
}

// What the driver has to say about the shaders in a program and then about the program itself.
std::string Renderer::getProgramLog(GLuint p_program)
{
	std::string l_log;
	GLuint l_shaders[2];
	GLsizei l_count = 0;
	glGetAttachedShaders(p_program, 2, &l_count, l_shaders);
	for (GLsizei i = 0; i < l_count; i++)
	{
		GLint l_length = 0;
		glGetShaderiv(l_shaders[i], GL_INFO_LOG_LENGTH, &l_length);
		std::vector<char> l_text(l_length + 1);
		glGetShaderInfoLog(l_shaders[i], (GLsizei)l_text.size(), nullptr, l_text.data());
		l_log += l_text.data();
		l_log += "\n";
	}
	GLint l_length = 0;
	glGetProgramiv(p_program, GL_INFO_LOG_LENGTH, &l_length);
	std::vector<char> l_text(l_length + 1);
	glGetProgramInfoLog(p_program, (GLsizei)l_text.size(), nullptr, l_text.data());
	return l_log + l_text.data();
}

// A program that is linked doesn't need its shaders anymore.
void Renderer::deleteShaders(GLuint p_program)
{
	GLuint l_shaders[2];
	GLsizei l_count = 0;
	glGetAttachedShaders(p_program, 2, &l_count, l_shaders);
	for (GLsizei i = 0; i < l_count; i++)
	{
		glDetachShader(p_program, l_shaders[i]);
		glDeleteShader(l_shaders[i]);
	}
}

bool Renderer::isCompiled(GLuint p_program) const
{
	GLint l_isDone = GL_TRUE;
	if (m_canPollCompilation)
	{
		glGetProgramiv(p_program, GL_COMPLETION_STATUS_KHR, &l_isDone);
	}
	return l_isDone == GL_TRUE;
}

void Renderer::setShader(const std::string& p_shader)
{
	if (p_shader != m_shader)
	{
		m_shader = p_shader;
		startCompiling();
	}
}

void Renderer::startCompiling()
{
	if (m_nextProgram != 0)
	{
		m_abandonedPrograms.push_back(m_nextProgram);
		m_nextProgram = 0;
	}
	m_isCompleting = false;
	const auto l_known = std::find_if(m_programs.begin(), m_programs.end(), [&](const Program& p_program) { return p_program.m_shader == m_shader; });
	if (l_known != m_programs.end())
	{
		m_programs.splice(m_programs.begin(), m_programs, l_known);
		m_shaderError.clear();
		m_isOutdated = false;
		m_mustRestart = true;
		return;
	}
	// Until there is a picture of a new scene, people only wait. The preview alone compiles a lot faster, so that comes
	// first. While they edit a scene, its last picture is still there.
	startCompiling(!m_isOutdated || !m_canPollCompilation);
}

void Renderer::startCompiling(bool p_isComplete)
{
	std::string l_shader = m_shader;
	if (!p_isComplete)
	{
		// The version has to stay in the first line.
		l_shader.insert(l_shader.find('\n') + 1, "#define ONLY_PREVIEW\n");
	}
	m_nextProgram = createProgram(VERTEX_SHADER, l_shader);
	m_isNextComplete = p_isComplete;
	m_framesCompiling = 0;
}

// Draws with the program that just compiled from now on.
void Renderer::addProgram()
{
	Program l_program;
	l_program.m_ID = m_nextProgram;
	l_program.m_isComplete = m_isNextComplete;
	// Undoing a change shouldn't find one that can't draw everything.
	l_program.m_shader = m_isNextComplete ? m_shader : "";
	if (m_isCompleting)
	{
		// The preview stays, so only what changes from now on may start the picture again.
		glUseProgram(l_program.m_ID);
		l_program.m_uniforms = m_programs.front().m_uniforms;
		for (auto& l_uniform : l_program.m_uniforms)
		{
			l_uniform.second.m_location = glGetUniformLocation(l_program.m_ID, l_uniform.first.c_str());
			sendUniform(l_uniform.second);
		}
	}
	m_programs.remove_if([](const Program& p_program) {
		if (!p_program.m_isComplete)
		{
			glDeleteProgram(p_program.m_ID);
		}
		return !p_program.m_isComplete;
	});
	m_programs.push_front(l_program);
	if (m_programs.size() > PROGRAM_LIMIT)
	{
		glDeleteProgram(m_programs.back().m_ID);
		m_programs.pop_back();
	}
}

// Compiling can take seconds. Browsers and many drivers do it in the background, so that the interface carries on
// for as long as nobody asks for the result.
void Renderer::finishCompiling()
{
	for (size_t i = m_abandonedPrograms.size(); i-- > 0;)
	{
		if (isCompiled(m_abandonedPrograms[i]))
		{
			deleteShaders(m_abandonedPrograms[i]);
			glDeleteProgram(m_abandonedPrograms[i]);
			m_abandonedPrograms.erase(m_abandonedPrograms.begin() + i);
		}
	}
	if (m_nextProgram == 0)
	{
		return;
	}
	// Without a way to check on it we have to wait for it, so let the message that says so appear first.
	m_framesCompiling++;
	if (!isCompiled(m_nextProgram) || (!m_canPollCompilation && m_framesCompiling < 3))
	{
		return;
	}

	GLint l_isLinked = GL_FALSE;
	glGetProgramiv(m_nextProgram, GL_LINK_STATUS, &l_isLinked);
	if (l_isLinked)
	{
		m_shaderError.clear();
		deleteShaders(m_nextProgram);
		addProgram();
		// It may be a lot more work than the last one.
		m_sampleBudget.m_pixels = std::min(m_sampleBudget.m_pixels, STARTING_BUDGET);
		m_isOutdated = false;
		if (m_isCompleting)
		{
			m_isCompleting = false;
			m_nextProgram = 0;
			return;
		}
		m_previewBudget.m_pixels = std::min(m_previewBudget.m_pixels, STARTING_BUDGET);
		if (!m_isNextComplete)
		{
			startCompiling(true);
			m_isCompleting = true;
			m_mustRestart = true;
			return;
		}
	}
	else
	{
		const std::string l_log = getProgramLog(m_nextProgram);
		m_shaderProblem = ShaderGenerator::getSingleton()->explainShaderLog(l_log);
		m_shaderError = m_shaderProblem.getText();
		ERR(l_log);
		deleteShaders(m_nextProgram);
		glDeleteProgram(m_nextProgram);
		reportReady();
	}
	m_isCompleting = false;
	m_nextProgram = 0;
	m_mustRestart = true;
}

void Renderer::startNewScene()
{
	m_isOutdated = true;
	m_mustRestart = true;
	m_sample = 0;
	cancelExport();
}

// Random numbers for one sample, the same for all pixels. Those of all samples together are spread evenly, which gets
// noise down much faster than plain random numbers (Sobol numbers, shuffled and scrambled as described by Brent Burley).
static std::array<float, 128> getRandomPairs(int p_sample)
{
	const auto l_reverse = [](uint32_t x) {
		x = (x << 16) | (x >> 16);
		x = ((x & 0x00FF00FFu) << 8) | ((x >> 8) & 0x00FF00FFu);
		x = ((x & 0x0F0F0F0Fu) << 4) | ((x >> 4) & 0x0F0F0F0Fu);
		x = ((x & 0x33333333u) << 2) | ((x >> 2) & 0x33333333u);
		return ((x & 0x55555555u) << 1) | ((x >> 1) & 0x55555555u);
	};
	// Every bit only depends on the ones above it, so numbers that are spread evenly stay like that.
	const auto l_scramble = [&](uint32_t x, uint32_t p_seed) {
		x = l_reverse(x) + p_seed;
		x ^= x * 0x6C50B47Cu;
		x ^= x * 0xB82F1E52u;
		x ^= x * 0xC7AFE638u;
		return l_reverse(x ^ (x * 0x8D22F6E6u));
	};
	const auto l_toFraction = [](uint32_t x) { return (float)(x >> 8) / 16777216.0f; };

	std::array<float, 128> l_pairs;
	std::minstd_rand l_seeds(1);
	for (size_t i = 0; i < l_pairs.size(); i += 2)
	{
		const uint32_t x = l_scramble((uint32_t)p_sample, (uint32_t)l_seeds());
		uint32_t y = x;
		y ^= (y >> 16) & 0x0000FFFFu;
		y ^= (y >> 8) & 0x00FF00FFu;
		y ^= (y >> 4) & 0x0F0F0F0Fu;
		y ^= (y >> 2) & 0x33333333u;
		y ^= (y >> 1) & 0x55555555u;
		l_pairs[i] = l_toFraction(l_scramble(l_reverse(x), (uint32_t)l_seeds()));
		l_pairs[i + 1] = l_toFraction(l_scramble(l_reverse(y), (uint32_t)l_seeds()));
	}
	return l_pairs;
}

// Finds out how much can be drawn per frame without the interface becoming sluggish. The time between frames is the
// only clock that every browser has: it stays the same until the GPU can't keep up.
void Renderer::updateBudget(double p_now)
{
	const double l_frameTime = p_now - m_lastFrame;
	m_lastFrame = p_now;
	if (!m_usedBudget)
	{
		// This is how fast frames come by themselves. Longer pauses mean that the window was hidden.
		if (l_frameTime < 0.1)
		{
			m_idleFrameTime += (l_frameTime - m_idleFrameTime) * 0.1;
		}
		return;
	}
	double& l_pixels = m_usedBudget->m_pixels;
	const bool l_isCoarse = m_usedBudget == &m_previewBudget && l_pixels < COARSE_SCALE * COARSE_SCALE * m_width * m_height;
	if (l_frameTime > 1.4 * m_idleFrameTime && l_frameTime > (l_isCoarse ? SLOW_FRAME_TIME : FRAME_TIME))
	{
		if (l_pixels <= MINIMUM_BUDGET)
		{
			// Drawing less doesn't help, so something else makes the frames this slow.
			m_idleFrameTime = std::min(l_frameTime, 0.1);
		}
		// Machines without a graphics card need to get to a fraction of the first guess before anything works well.
		m_slowFrames = l_frameTime > 5.0 * m_idleFrameTime ? m_slowFrames + 1 : 0;
		l_pixels *= m_slowFrames > 1 ? 0.3 : 0.7;
		m_framesToWait = 6;
	}
	else if (m_framesToWait > 0)
	{
		m_framesToWait--;
	}
	else
	{
		l_pixels *= 1.1;
	}
	l_pixels = std::min(std::max(l_pixels, MINIMUM_BUDGET), 16.0 * std::max(m_width * m_height, 1));
	m_usedBudget = nullptr;
}

int Renderer::getTargetSamples() const
{
	if (m_isExporting && m_export.m_samples > 0)
	{
		return std::min(m_export.m_samples, m_averageLimit);
	}
	return std::min(std::max((int)Scene::getSingleton()->getSettingNumber("quality", "samples"), 1), m_averageLimit);
}

float Renderer::getProgress() const
{
	const float l_samples = m_sample + (m_height > 0 && m_scale >= 1.0f ? (float)m_row / m_height : 0.0f);
	return std::min(l_samples / getTargetSamples(), 1.0f);
}

bool Renderer::isBusy() const
{
	if (isCompiling() || m_isOutdated || m_isExporting)
	{
		// There is nothing to wait for when the new scene can't be drawn.
		return isCompiling() || m_isExporting;
	}
	return !m_programs.empty() && m_renderContinuously && m_sample < getTargetSamples();
}

void Renderer::draw(int p_width, int p_height)
{
	const double l_now = glfwGetTime();
	updateBudget(l_now);

	finishCompiling();

	if (m_isOutdated && m_nextProgram == 0)
	{
		// No new shader is coming. That is fine if the new scene needs the same one as the last scene.
		if (!m_programs.empty() && m_shaderError.empty())
		{
			m_isOutdated = false;
			m_mustRestart = true;
		}
		else if (m_width > 0)
		{
			clearDisplay();
		}
	}

	if (m_programs.empty() || m_isOutdated || p_width < 1 || p_height < 1 || !(m_renderContinuously || m_isExporting))
	{
		return;
	}

	glUseProgram(m_programs.front().m_ID);
	TextAtlas::getSingleton()->bind(m_programs.front().m_ID);
	glBindVertexArray(m_VAO);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);

	if (m_isExporting)
	{
		if (!m_programs.front().m_isComplete || (m_export.m_isReady && !m_export.m_isReady()))
		{
			return;
		}
		if (m_mustUploadFrame)
		{
			const OtherMoment l_moment(m_export.m_moments[m_exportFrame]);
			uploadUniforms();
			m_mustUploadFrame = false;
			m_mustRestart = true;
		}
		resize(m_export.m_width, m_export.m_height);
	}
	else
	{
		uploadUniforms();
		resize(p_width, p_height);
	}

	const bool l_hasChanged = m_mustRestart;
	if (l_hasChanged)
	{
		m_mustRestart = false;
		m_lastChange = l_now;
		m_sample = 0;
		m_row = 0;
	}

	const int l_target = getTargetSamples();
	if (l_hasChanged && !m_isExporting)
	{
		drawPreview();
	}
	else if (m_scale < 1.0f && !m_isExporting)
	{
		if (l_now - m_lastChange > SETTLE_TIME)
		{
			sharpenPreview();
		}
	}
	else if (m_sample < l_target && m_programs.front().m_isComplete)
	{
		drawSamples(l_target);
	}
	if (m_isExporting && m_sample >= l_target)
	{
		finishExportFrame();
	}

	glBindVertexArray(0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// Carries on with a picture where m_row is, and leaves m_row where it stops.
void Renderer::drawRows(const Target& p_target, float p_scale, int p_rows)
{
	const int l_width = std::max((int)(m_width * p_scale), 1);
	const int l_height = std::max((int)(m_height * p_scale), 1);
	const GLuint l_program = m_programs.front().m_ID;
	const bool l_isPreview = &p_target != &m_average;
	glUniform1i(glGetUniformLocation(l_program, "u_is_preview"), l_isPreview);
	glUniform1i(glGetUniformLocation(l_program, "u_is_developed"), l_isPreview || m_averageType == GL_UNSIGNED_BYTE);
	glUniform1i(glGetUniformLocation(l_program, "u_sample"), l_isPreview ? 0 : m_sample);
	glUniform2f(glGetUniformLocation(l_program, "u_viewport_size"), (float)l_width, (float)l_height);
	glUniform2fv(glGetUniformLocation(l_program, "u_random_pairs"), 64, getRandomPairs(m_sample).data());

	const int l_rows = std::min(std::max(p_rows, 1), l_height - m_row);
	glBindFramebuffer(GL_FRAMEBUFFER, p_target.m_framebuffer);
	glViewport(0, 0, l_width, l_height);
	glEnable(GL_SCISSOR_TEST);
	glScissor(0, m_row, l_width, l_rows);
	glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
	glDisable(GL_SCISSOR_TEST);
	m_row += l_rows;
}

// Draws all of the preview at once, as big as the GPU can do that in one frame.
void Renderer::drawPreview()
{
	const float l_affordable = (float)std::sqrt(m_previewBudget.m_pixels / (m_width * m_height));
	m_scale = std::min(std::max(std::floor(l_affordable * 16.0f) / 16.0f, 0.0625f), 1.0f);
	drawRows(m_preview, m_scale, m_height);
	m_row = 0;
	m_usedBudget = &m_previewBudget;
	updateDisplay();
}

// Draws the preview again in its full size, a few rows per frame.
void Renderer::sharpenPreview()
{
	drawRows(m_nextPreview, 1.0f, (int)(m_previewBudget.m_pixels / m_width));
	m_usedBudget = &m_previewBudget;
	if (m_row == m_height)
	{
		std::swap(m_preview, m_nextPreview);
		m_scale = 1.0f;
		m_row = 0;
		updateDisplay();
	}
}

// Adds as many rows as the budget allows to the average. Every pass over all rows is one more sample.
void Renderer::drawSamples(int p_target)
{
	double l_budget = m_sampleBudget.m_pixels;
	while (m_sample < p_target && l_budget > 0.0)
	{
		// The first sample replaces what is there, the second one counts for a half, the third for a third.
		if (m_sample > 0)
		{
			glEnable(GL_BLEND);
			glBlendEquation(GL_FUNC_ADD);
			glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
			glBlendColor(0.0f, 0.0f, 0.0f, 1.0f / (m_sample + 1));
		}
		const int l_firstRow = m_row;
		drawRows(m_average, 1.0f, (int)(l_budget / m_width));
		glDisable(GL_BLEND);

		l_budget -= (double)(m_row - l_firstRow) * m_width;
		if (m_row == m_height)
		{
			m_row = 0;
			m_sample++;
		}
	}
	m_usedBudget = &m_sampleBudget;
	if (m_sample > 0)
	{
		updateDisplay();
	}
}

// Puts together what goes on the screen.
void Renderer::updateDisplay()
{
	glUseProgram(m_displayProgram);
	const auto l_getLocation = [&](const char* p_name) { return glGetUniformLocation(m_displayProgram, p_name); };
	glUniform1i(l_getLocation("u_preview"), 0);
	glUniform1i(l_getLocation("u_average"), 1);
	glUniform2f(l_getLocation("u_preview_size"), (float)std::max((int)(m_width * m_scale), 1), (float)std::max((int)(m_height * m_scale), 1));
	glUniform2f(l_getLocation("u_display_size"), (float)m_width, (float)m_height);
	glUniform1i(l_getLocation("u_is_average_developed"), m_averageType == GL_UNSIGNED_BYTE);
	glUniform1f(l_getLocation("u_exposure"), Scene::getSingleton()->getSettingNumber("camera", "exposure"));
	// Few samples are noisy. This lets in more of them just as fast as their noise goes down.
	glUniform1f(l_getLocation("u_average_share"), m_isExporting ? 1.0f : std::min(std::sqrt(m_sample / FADE_SAMPLES), 1.0f));

	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, m_average.m_texture);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_preview.m_texture);
	glBindFramebuffer(GL_FRAMEBUFFER, m_display.m_framebuffer);
	glViewport(0, 0, m_width, m_height);
	glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);
	reportReady();
}
// There is something to see now: the first picture, or a message about why there is none.
void Renderer::reportReady()
{
	if (!m_isReady)
	{
		m_isReady = true;
		OS::onReady();
	}
}

void Renderer::clearDisplay()
{
	glBindFramebuffer(GL_FRAMEBUFFER, m_display.m_framebuffer);
	glClearColor(0.05f, 0.07f, 0.12f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::allocate(const Target& p_target, int p_width, int p_height, GLenum p_internalFormat, GLenum p_type, GLint p_filter)
{
	glBindTexture(GL_TEXTURE_2D, p_target.m_texture);
	glTexImage2D(GL_TEXTURE_2D, 0, p_internalFormat, p_width, p_height, 0, GL_RGBA, p_type, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, p_filter);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, p_filter);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, p_target.m_framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, p_target.m_texture, 0);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
	{
		ERR("Framebuffer is not complete!");
	}
}

void Renderer::resize(int p_width, int p_height)
{
	if (p_width == m_width && p_height == m_height)
	{
		return;
	}
	m_width = p_width;
	m_height = p_height;
	m_mustRestart = true;

	allocate(m_preview, p_width, p_height, GL_RGBA8, GL_UNSIGNED_BYTE, GL_LINEAR);
	allocate(m_nextPreview, p_width, p_height, GL_RGBA8, GL_UNSIGNED_BYTE, GL_LINEAR);
	allocate(m_average, p_width, p_height, m_averageFormat, m_averageType, GL_NEAREST);
	allocate(m_display, p_width, p_height, GL_RGBA8, GL_UNSIGNED_BYTE, GL_LINEAR);
	clearDisplay();
}

int Renderer::findObject(float p_x, float p_y)
{
	// The generator only knows the numbers in its newest shader.
	if (m_programs.empty() || isCompiling() || !m_shaderError.empty() || m_isOutdated || m_isExporting || m_width < 1)
	{
		return -1;
	}
	const GLuint l_program = m_programs.front().m_ID;
	const auto l_getLocation = [&](const char* p_name) { return glGetUniformLocation(l_program, p_name); };
	glUseProgram(l_program);
	TextAtlas::getSingleton()->bind(l_program);
	glUniform1i(l_getLocation("u_is_preview"), 1);
	glUniform1i(l_getLocation("u_is_developed"), 0);
	glUniform1i(l_getLocation("u_sample"), 0);
	glUniform2f(l_getLocation("u_viewport_size"), (float)m_width, (float)m_height);
	glUniform3f(l_getLocation("u_picked_pixel"), p_x * m_width, (1.0f - p_y) * m_height, 1.0f);

	glBindVertexArray(m_VAO);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glBindFramebuffer(GL_FRAMEBUFFER, m_picked.m_framebuffer);
	glViewport(0, 0, 1, 1);
	glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
	unsigned char l_color[4] = {};
	glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, l_color);

	glUniform3f(l_getLocation("u_picked_pixel"), 0.0f, 0.0f, 0.0f);
	glBindVertexArray(0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	return ShaderGenerator::getSingleton()->getObjectNode(l_color[0] + 256 * l_color[1]);
}

void Renderer::uploadUniforms()
{
	m_mustRestart |= TextAtlas::getSingleton()->update();
	const Scene* l_scene = Scene::getSingleton();
	const auto l_upload = [&](const std::vector<Uniform>& p_uniforms) {
		for (const Uniform& l_uniform : p_uniforms)
		{
			setUniform(l_uniform.m_name, l_uniform.m_values, l_uniform.m_size);
		}
	};
	const ExtentMemory l_memory;
	for (const Node* l_node : l_scene->m_nodes)
	{
		l_upload(l_node->getUniforms());
		l_upload(ShaderGenerator::getBoxUniforms(l_node));
		if (l_node->is(NodeKind::OBJECT) && l_scene->getMaterial(l_node->m_materialID)->is(MaterialKind::LIGHT))
		{
			l_upload(getLampUniforms(l_node));
		}
	}
	for (const Material* l_material : l_scene->m_materials)
	{
		l_upload(l_material->getUniforms());
	}
	for (const SettingGroup& l_group : l_scene->m_settings)
	{
		l_upload(l_group.getUniforms());
	}

	Camera l_camera = l_scene->m_camera;
	l_camera.orbit(-l_scene->getSettingNumber("camera", "turn") / 180.0f, 0.0f);
	float l_rotation[9];
	l_camera.getRotation(l_rotation);
	setUniform("u_camera_rotation", l_rotation, 9);
	setUniform("u_camera_origin", l_camera.m_origin, 3);
}

// Only passes on values that changed, because the average has to start again for those.
void Renderer::setUniform(const std::string& p_name, const float* p_values, int p_size)
{
	Program& l_program = m_programs.front();
	const auto l_entry = l_program.m_uniforms.emplace(p_name, KnownUniform());
	KnownUniform& l_known = l_entry.first->second;
	if (l_entry.second)
	{
		l_known.m_location = glGetUniformLocation(l_program.m_ID, p_name.c_str());
	}
	else if (std::equal(p_values, p_values + p_size, l_known.m_values))
	{
		return;
	}
	std::copy(p_values, p_values + p_size, l_known.m_values);
	l_known.m_size = p_size;

	// The shader only has the uniforms that make a difference.
	if (l_known.m_location >= 0)
	{
		m_mustRestart = true;
		sendUniform(l_known);
	}
}

void Renderer::sendUniform(const KnownUniform& p_uniform)
{
	switch (p_uniform.m_size)
	{
	case 1: glUniform1fv(p_uniform.m_location, 1, p_uniform.m_values); break;
	case 2: glUniform2fv(p_uniform.m_location, 1, p_uniform.m_values); break;
	case 3: glUniform3fv(p_uniform.m_location, 1, p_uniform.m_values); break;
	case 9: glUniformMatrix3fv(p_uniform.m_location, 1, GL_FALSE, p_uniform.m_values); break;
	}
}

bool Renderer::startExport(const Export& p_export)
{
	GLint l_limit = 0;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &l_limit);
	l_limit = std::min(l_limit, 8192);
	const int l_width = p_export.m_width, l_height = p_export.m_height;
	if (l_width < 1 || l_height < 1 || l_width > l_limit || l_height > l_limit || (double)l_width * l_height > 4096.0 * 4096.0)
	{
		GUI::getSingleton()->notify("The picture can be up to " + std::to_string(std::min(l_limit, 4096)) + " by 4096 pixels.", true);
		return false;
	}
	m_export = p_export;
	m_exportFrame = 0;
	m_isExporting = !m_export.m_moments.empty();
	m_mustUploadFrame = true;
	return m_isExporting;
}

void Renderer::cancelExport()
{
	if (m_isExporting)
	{
		m_isExporting = false;
		m_mustRestart = true;
	}
	m_export = Export();
}

float Renderer::getExportProgress() const
{
	return m_isExporting ? (m_exportFrame + getProgress()) / m_export.m_moments.size() : 0.0f;
}

void Renderer::finishExportFrame()
{
	updateDisplay();

	std::vector<unsigned char> l_pixels((size_t)m_width * m_height * 4);
	glBindFramebuffer(GL_FRAMEBUFFER, m_display.m_framebuffer);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, m_width, m_height, GL_RGBA, GL_UNSIGNED_BYTE, l_pixels.data());

	// OpenGL starts at the bottom row, images at the top.
	const size_t l_rowSize = (size_t)m_width * 4;
	for (int i = 0; i < m_height / 2; i++)
	{
		std::swap_ranges(l_pixels.begin() + i * l_rowSize, l_pixels.begin() + (i + 1) * l_rowSize, l_pixels.begin() + (m_height - 1 - i) * l_rowSize);
	}

	const size_t l_frame = m_exportFrame++;
	const auto l_onFrame = m_export.m_onFrame;
	if (m_exportFrame < m_export.m_moments.size())
	{
		m_mustUploadFrame = true;
	}
	else
	{
		cancelExport();
	}
	l_onFrame((int)l_frame, l_pixels);
}

void Renderer::exportPicture(int p_width, int p_height)
{
	Export l_export;
	l_export.m_width = p_width;
	l_export.m_height = p_height;
	l_export.m_moments = { Timeline::getMoment() };
	l_export.m_onFrame = [p_width, p_height](int, const std::vector<unsigned char>& p_pixels) {
		std::vector<unsigned char> l_png;
		const unsigned l_error = lodepng::encode(l_png, p_pixels, p_width, p_height);
		if (l_error)
		{
			GUI::getSingleton()->notify(std::string("The picture couldn't be saved: ") + lodepng_error_text(l_error), true);
			return;
		}
		OS::saveFile("render" + file_extension::PNG, file_extension::PNG, l_png);
	};
	startExport(l_export);
}