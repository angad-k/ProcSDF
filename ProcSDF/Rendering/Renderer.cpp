#include "Rendering/Renderer.h"
#include <algorithm>
#include <cmath>
#include <GLFW/glfw3.h>
#include <LodePNG/lodepng.h>
#include "Common/constant.h"
#include "Common/logger.h"
#include "Common/os.h"
#include "GUI/GUI.h"
#include "GUI/NodeGraph.h"
#include "Rendering/Materials/Material.h"
#include "Rendering/ShaderGenerator.h"

#ifndef GL_COMPLETION_STATUS_KHR
#define GL_COMPLETION_STATUS_KHR 0x91B1
#endif

const char* const RenderSettings::VALUE_LABELS[VALUE_COUNT] = { "Max Depth", "Samples", "Number of steps", "Maximum Trace Distance" };
const int RenderSettings::VALUE_LIMITS[VALUE_COUNT] = { 100, 10000, 1000, 100000 };
const char* const RenderSettings::DEBUG_LABELS[DEBUG_COUNT] = { "DEBUG", "DEBUG_DEPTH", "DEBUG_MAX_TRACE", "DEBUG_STEPS_END" };

static const std::string VERTEX_SHADER = std::string(shader_generation::VERSION) +
#include "Rendering/Shaders/vertex.vs"
"";

static const std::string DISPLAY_SHADER = std::string(shader_generation::VERSION) +
#include "Rendering/Shaders/display.fs"
"";

// How long nothing has to change before the picture gets its full resolution.
static const double SETTLE_TIME = 0.15;
static const double MINIMUM_BUDGET = 10000.0;
static const double STARTING_BUDGET = 100000.0;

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

	for (Target* l_target : { &m_average, &m_display })
	{
		glGenTextures(1, &l_target->m_texture);
		glGenFramebuffers(1, &l_target->m_framebuffer);
	}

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

void Renderer::startCompiling()
{
	if (m_nextProgram != 0)
	{
		m_abandonedPrograms.push_back(m_nextProgram);
	}
	m_nextProgram = createProgram(VERTEX_SHADER, ShaderGenerator::getSingleton()->getShader());
	m_framesCompiling = 0;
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
		glDeleteProgram(m_program);
		m_program = m_nextProgram;
		m_uniforms.clear();
		m_budget = STARTING_BUDGET;
		m_isOutdated = false;
	}
	else
	{
		const std::string l_log = getProgramLog(m_nextProgram);
		m_shaderError = ShaderGenerator::getSingleton()->explainShaderLog(l_log);
		ERR(l_log);
		deleteShaders(m_nextProgram);
		glDeleteProgram(m_nextProgram);
		reportReady();
	}
	m_nextProgram = 0;
	m_mustRestart = true;
}

void Renderer::startNewScene(const RenderSettings& p_settings)
{
	m_settings = p_settings;
	m_isOutdated = true;
	m_isExporting = false;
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
	}
	else if (l_frameTime > 1.4 * m_idleFrameTime && l_frameTime > 1.0 / 55.0)
	{
		if (m_budget <= MINIMUM_BUDGET)
		{
			// Drawing less doesn't help, so something else makes the frames this slow.
			m_idleFrameTime = std::min(l_frameTime, 0.1);
		}
		m_budget *= 0.7;
		m_framesToWait = 6;
	}
	else if (m_framesToWait > 0)
	{
		m_framesToWait--;
	}
	else
	{
		m_budget *= 1.1;
	}
	m_budget = std::min(std::max(m_budget, MINIMUM_BUDGET), 16.0 * std::max(m_width * m_height, 1));
	m_usedBudget = false;
}

int Renderer::getTargetSamples() const
{
	return std::min(std::max(m_settings.m_values[RenderSettings::SAMPLES], 1), m_averageLimit);
}

float Renderer::getProgress() const
{
	const float l_samples = m_sample + (m_height > 0 ? (float)m_row / m_height : 0.0f);
	return std::min(l_samples / getTargetSamples(), 1.0f);
}

bool Renderer::isBusy() const
{
	if (isCompiling() || m_isOutdated || m_isExporting || ShaderGenerator::getSingleton()->isShaderModified())
	{
		// There is nothing to wait for when the new scene can't be drawn.
		return isCompiling() || m_isExporting || ShaderGenerator::getSingleton()->isShaderModified();
	}
	return m_program != 0 && m_renderContinuously && m_sample < getTargetSamples();
}

void Renderer::draw(int p_width, int p_height)
{
	const double l_now = glfwGetTime();
	updateBudget(l_now);

	if (ShaderGenerator::getSingleton()->isShaderModified())
	{
		startCompiling();
		ShaderGenerator::getSingleton()->setShaderModificationHandled();
	}
	finishCompiling();

	if (m_isOutdated && m_nextProgram == 0)
	{
		// No new shader is coming. That is fine if the new scene needs the same one as the last scene.
		if (m_program != 0 && m_shaderError.empty() && ShaderGenerator::getSingleton()->getError().empty())
		{
			m_isOutdated = false;
			m_mustRestart = true;
		}
		else if (m_width > 0)
		{
			clearDisplay();
		}
	}

	if (m_program == 0 || m_isOutdated || p_width < 1 || p_height < 1 || !(m_renderContinuously || m_isExporting))
	{
		return;
	}

	glUseProgram(m_program);
	glBindVertexArray(m_VAO);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);

	if (m_isExporting)
	{
		// Changes have to wait, or the export would never finish.
		resize(m_exportWidth, m_exportHeight);
	}
	else
	{
		uploadUniforms();
		resize(p_width, p_height);
	}

	const bool l_hasChanged = m_mustRestart;
	if (l_hasChanged)
	{
		m_lastChange = l_now;
	}
	const bool l_isMoving = !m_isExporting && l_now - m_lastChange < SETTLE_TIME;
	const float l_affordable = (float)std::sqrt(m_budget / (m_width * m_height));
	const float l_scale = l_isMoving ? std::min(std::max(std::floor(l_affordable * 8.0f) / 8.0f, 0.25f), 1.0f) : 1.0f;
	// Keep the resolution while the samples add up, except to go back to the full one.
	if (l_hasChanged || (!l_isMoving && m_scale != 1.0f))
	{
		m_scale = l_scale;
		m_sample = 0;
		m_row = 0;
		m_mustRestart = false;
	}

	const int l_target = getTargetSamples();
	if (m_sample < l_target)
	{
		drawSamples(l_target);
		if (m_sample > 0)
		{
			updateDisplay();
		}
	}
	if (m_isExporting && m_sample >= l_target)
	{
		finishExport();
	}

	glBindVertexArray(0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// Adds as many rows as the budget allows to the average. Every pass over all rows is one more sample.
void Renderer::drawSamples(int p_target)
{
	const int l_width = std::max((int)(m_width * m_scale), 1);
	const int l_height = std::max((int)(m_height * m_scale), 1);
	const GLint l_sampleLocation = glGetUniformLocation(m_program, "u_sample");
	const bool l_mustFinishPass = m_sample == 0 && m_scale < 1.0f;

	glBindFramebuffer(GL_FRAMEBUFFER, m_average.m_framebuffer);
	glViewport(0, 0, l_width, l_height);
	glUniform2f(glGetUniformLocation(m_program, "u_viewport_size"), (float)l_width, (float)l_height);
	glEnable(GL_SCISSOR_TEST);

	double l_budget = m_budget;
	while (m_sample < p_target && (l_budget > 0.0 || (l_mustFinishPass && m_sample == 0)))
	{
		int l_rows = l_height - m_row;
		if (!l_mustFinishPass)
		{
			l_rows = std::min(l_rows, std::max((int)(l_budget / l_width), 1));
		}

		// The first sample replaces what is there, the second one counts for a half, the third for a third.
		if (m_sample == 0)
		{
			glDisable(GL_BLEND);
		}
		else
		{
			glEnable(GL_BLEND);
			glBlendEquation(GL_FUNC_ADD);
			glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
			glBlendColor(0.0f, 0.0f, 0.0f, 1.0f / (m_sample + 1));
		}
		glUniform1i(l_sampleLocation, m_sample);
		glScissor(0, m_row, l_width, l_rows);
		glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);

		l_budget -= (double)l_rows * l_width;
		m_row += l_rows;
		if (m_row == l_height)
		{
			m_row = 0;
			m_sample++;
		}
	}
	m_usedBudget = true;

	glDisable(GL_BLEND);
	glDisable(GL_SCISSOR_TEST);
}

// Copies the average to the texture that goes on the screen.
void Renderer::updateDisplay()
{
	glUseProgram(m_displayProgram);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_average.m_texture);
	glUniform1i(glGetUniformLocation(m_displayProgram, "u_average"), 0);
	glUniform2f(glGetUniformLocation(m_displayProgram, "u_display_size"), (float)m_width, (float)m_height);
	glUniform2i(glGetUniformLocation(m_displayProgram, "u_average_size"),
		std::max((int)(m_width * m_scale), 1), std::max((int)(m_height * m_scale), 1));

	glBindFramebuffer(GL_FRAMEBUFFER, m_display.m_framebuffer);
	glViewport(0, 0, m_width, m_height);
	glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
	glBindTexture(GL_TEXTURE_2D, 0);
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

void Renderer::resize(int p_width, int p_height)
{
	if (p_width == m_width && p_height == m_height)
	{
		return;
	}
	m_width = p_width;
	m_height = p_height;
	m_mustRestart = true;

	const auto l_allocate = [&](const Target& p_target, GLenum p_internalFormat, GLenum p_type, GLint p_filter) {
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
	};
	l_allocate(m_average, m_averageFormat, m_averageType, GL_NEAREST);
	l_allocate(m_display, GL_RGBA8, GL_UNSIGNED_BYTE, GL_LINEAR);
	clearDisplay();
}

void Renderer::uploadUniforms()
{
	const NodeGraph* l_nodeGraph = NodeGraph::getSingleton();
	for (const Node* l_node : l_nodeGraph->m_nodes)
	{
		for (const Uniform& l_uniform : l_node->getUniforms())
		{
			setUniform(l_uniform.m_name, l_uniform.m_values, l_uniform.m_size);
		}
	}
	for (const Material* l_material : l_nodeGraph->getMaterials())
	{
		for (const Uniform& l_uniform : l_material->getUniforms())
		{
			setUniform(l_uniform.m_name, l_uniform.m_values, l_uniform.m_size);
		}
	}

	float l_rotation[9];
	m_settings.m_camera.getRotation(l_rotation);
	setUniform("u_camera_rotation", l_rotation, 9);
	setUniform("u_camera_origin", m_settings.m_camera.m_origin, 3);
	setUniform("u_focal_length", &m_settings.m_camera.m_focalLength, 1);
	setUniform("u_r_horizon_top_color", m_settings.m_horizonTopColor, 3);
	setUniform("u_r_horizon_bottom_color", m_settings.m_horizonBottomColor, 3);

	for (int i = 0; i < RenderSettings::VALUE_COUNT; i++)
	{
		setUniformInt(ShaderGenerator::toIdentifier(std::string("u_r_") + RenderSettings::VALUE_LABELS[i]), m_settings.m_values[i]);
	}
	for (int i = 0; i < RenderSettings::DEBUG_COUNT; i++)
	{
		setUniformInt(RenderSettings::DEBUG_LABELS[i], m_settings.m_debugValues[i]);
		if (i > 0)
		{
			setUniform(std::string(RenderSettings::DEBUG_LABELS[i]) + "_COL", m_settings.m_debugColors[i - 1], 3);
		}
	}
}

// Only passes on values that changed, because the average has to start again for those.
void Renderer::setUniform(const std::string& p_name, const float* p_values, int p_size)
{
	const auto l_entry = m_uniforms.emplace(p_name, KnownUniform());
	KnownUniform& l_known = l_entry.first->second;
	if (l_entry.second)
	{
		l_known.m_location = glGetUniformLocation(m_program, p_name.c_str());
	}
	else if (std::equal(p_values, p_values + p_size, l_known.m_values))
	{
		return;
	}
	std::copy(p_values, p_values + p_size, l_known.m_values);

	// The shader only has the uniforms that make a difference.
	if (l_known.m_location < 0)
	{
		return;
	}
	m_mustRestart = true;
	switch (p_size)
	{
	case 1: glUniform1fv(l_known.m_location, 1, p_values); break;
	case 2: glUniform2fv(l_known.m_location, 1, p_values); break;
	case 3: glUniform3fv(l_known.m_location, 1, p_values); break;
	case 9: glUniformMatrix3fv(l_known.m_location, 1, GL_FALSE, p_values); break;
	}
}

void Renderer::setUniformInt(const std::string& p_name, int p_value)
{
	const auto l_entry = m_uniforms.emplace(p_name, KnownUniform());
	KnownUniform& l_known = l_entry.first->second;
	if (l_entry.second)
	{
		l_known.m_location = glGetUniformLocation(m_program, p_name.c_str());
	}
	else if (l_known.m_values[0] == (float)p_value)
	{
		return;
	}
	l_known.m_values[0] = (float)p_value;
	if (l_known.m_location >= 0)
	{
		m_mustRestart = true;
		glUniform1i(l_known.m_location, p_value);
	}
}

void Renderer::startExport(int p_width, int p_height)
{
	GLint l_limit = 0;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &l_limit);
	l_limit = std::min(l_limit, 8192);
	if (p_width < 1 || p_height < 1 || p_width > l_limit || p_height > l_limit || (double)p_width * p_height > 4096.0 * 4096.0)
	{
		GUI::getSingleton()->notify("The picture can be up to " + std::to_string(std::min(l_limit, 4096)) + " by 4096 pixels.", true);
		return;
	}
	m_exportWidth = p_width;
	m_exportHeight = p_height;
	m_isExporting = true;
	m_mustRestart = true;
}

void Renderer::finishExport()
{
	m_isExporting = false;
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

	std::vector<unsigned char> l_png;
	const unsigned l_error = lodepng::encode(l_png, l_pixels, m_width, m_height);
	if (l_error)
	{
		GUI::getSingleton()->notify(std::string("The picture couldn't be saved: ") + lodepng_error_text(l_error), true);
		return;
	}
	OS::saveFile("render" + file_extension::PNG, file_extension::PNG, l_png);
}
